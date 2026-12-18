// Ferrix's desktop plugin for Wayfire: zoom and inverted colours (Control
// Panel › Accessibility) and hot corners (› Desktop & Dock), each switched on
// and off by the shell over IPC (wayfire/set-config-options, ferrix-desktop/…).
//
// Zoom: hold the modifier (Super) and turn the mouse wheel, anywhere; the
// screen magnifies around the pointer. Inverted colours: the whole screen,
// light becomes dark. Both are Wayfire's own zoom and invert plugins (MIT, see
// LICENSE.wayfire) with an on/off switch, since Wayfire's own invert can only
// be toggled by a key and its zoom can't be turned off at all.
//
// Hot corners: Wayfire's own hotspots follow only relative pointer motion, so
// a pointer that reports where it is instead (a virtual machine's, a tablet, a
// touchpad in absolute mode) never reaches them. These follow both, and run
// "ferrix-shell --corner tl|bl|br" once each time the pointer rests in a
// corner; the shell does what that corner was set to.
//
// Apps that stop answering turn grey, and the shell hears of it: frozen.hpp.
//
// A window opened just this once can't put anything on the clipboard
// (copyout.hpp), and the shell hears of a click on its chip.
#include "copyout.hpp"
#include "frozen.hpp"

#include <wayfire/per-output-plugin.hpp>
#include <wayfire/output.hpp>
#include <wayfire/opengl.hpp>
#include <wayfire/render-manager.hpp>
#include <wayfire/option-wrapper.hpp>
#include <wayfire/util/duration.hpp>
#include <wayfire/core.hpp>
#include <wayfire/output-layout.hpp>
#include <wayfire/signal-definitions.hpp>
#include <wayfire/util.hpp>
#include <wayfire/nonstd/wlroots-full.hpp>
extern "C" {
#include <wlr/interfaces/wlr_output.h>
}
#include <drm_fourcc.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

static const char *vertex_shader = R"(
#version 100
attribute mediump vec2 position;
attribute highp vec2 uvPosition;
varying highp vec2 uvpos;
void main() {
    gl_Position = vec4(position.xy, 0.0, 1.0);
    uvpos = uvPosition;
}
)";

static const char *fragment_shader = R"(
#version 100
varying highp vec2 uvpos;
uniform sampler2D smp;
void main()
{
    mediump vec4 tex = texture2D(smp, uvpos);
    gl_FragColor = vec4(1.0 - tex.r, 1.0 - tex.g, 1.0 - tex.b, 1.0);
}
)";

// The graphics' own pointer (a cursor plane) when Wayfire draws in software.
//
// Without a usable GPU (a virtual machine's virtio-gpu, a card Mesa can't
// drive) Wayfire renders with llvmpipe, and every buffer it gets is a plain
// "dumb" one, laid out line by line. wlroots 0.18 asks for such a (linear)
// buffer for the pointer, but Mesa then reports its layout as the driver's
// implicit one (DRM_FORMAT_MOD_INVALID), and wlroots takes only linear buffers
// on a cursor plane ("cannot be scanned out"). So it drew the pointer into the
// screen itself, and every movement redrew that part of the screen in
// software: ~90 frames a second while the mouse moves, a fifth of a core in
// QEMU (9 Dec 2026). A dumb buffer's implicit layout is linear, so with
// software rendering the cursor plane is told it takes those too, as wlroots
// already tells every other plane. Not where the pointer plane is known to go
// missing: ferrix-session sets WLR_NO_HARDWARE_CURSORS there, and wlroots then
// never offers it a buffer.
static bool rendering_in_software()
{
    OpenGL::render_begin();
    const char *renderer = (const char*)glGetString(GL_RENDERER);
    const bool software  = renderer &&
        (std::strstr(renderer, "llvmpipe") || std::strstr(renderer, "softpipe"));
    OpenGL::render_end();
    return software;
}

static void accept_implicit_pointer_buffers(wlr_output *handle)
{
    if (!wlr_output_is_drm(handle) || !handle->impl->get_cursor_formats)
    {
        return;
    }

    // The cursor plane's own list, the one wlroots checks a pointer buffer against
    auto *formats = const_cast<wlr_drm_format_set*>(
        handle->impl->get_cursor_formats(handle, WLR_BUFFER_CAP_DMABUF));
    if (!formats)
    {
        return;
    }

    std::vector<uint32_t> linear_only;
    for (size_t i = 0; i < formats->len; i++)
    {
        const uint32_t f = formats->formats[i].format;
        if (wlr_drm_format_set_has(formats, f, DRM_FORMAT_MOD_LINEAR) &&
            !wlr_drm_format_set_has(formats, f, DRM_FORMAT_MOD_INVALID))
        {
            linear_only.push_back(f);
        }
    }

    // (Adding can move the list, so after looking through it)
    for (uint32_t f : linear_only)
    {
        wlr_drm_format_set_add(formats, f, DRM_FORMAT_MOD_INVALID);
    }

    if (!linear_only.empty())
    {
        LOGI("ferrix-desktop: the pointer on ", handle->name,
            " can use the cursor plane (software rendering)");
    }
}

// A pointer drawn larger than the cursor plane, at any display size (12 Dec 2026).
//
// wlroots 0.18 picks the plane's size by the pointer picture's own pixels, then
// draws the picture into it at its size on the screen (render_cursor_buffer). A
// picture with fewer pixels than it is shown with fits the first test and not
// the second, and only its top-left part shows: an X app's 48-pixel pointer
// (Xcursor sizes it from Xft.dpi, 216 at 2.25) is drawn 108 pixels wide into
// QEMU's 64 × 64 plane. Any app whose pointer picture is made for a smaller
// scale than the screen's can do it, at any fractional or whole scale: X apps
// (Xwayland's pointers are always at scale 1), Wine's, Ferrix's larger pointer
// sizes. True when the plane wlroots would pick can't hold the drawn pointer.
static bool pointer_cut_off(wlr_output *handle, const wlr_output_cursor *cursor)
{
    if (!cursor->enabled || !cursor->texture)
    {
        return false;
    }

    size_t count = 0;
    const wlr_output_cursor_size *sizes = handle->impl->get_cursor_sizes(handle, &count);
    // As drawn into the plane's buffer (turned with a turned screen)
    int width  = cursor->width;
    int height = cursor->height;
    if (handle->transform & WL_OUTPUT_TRANSFORM_90)
    {
        std::swap(width, height);
    }

    for (size_t i = 0; i < count; i++)
    {
        // wlroots' own choice: the first size the picture's pixels fit
        if (((int)cursor->texture->width <= sizes[i].width) &&
            ((int)cursor->texture->height <= sizes[i].height))
        {
            return width > sizes[i].width || height > sizes[i].height;
        }
    }

    // Too large for every size: wlroots draws it with the screen itself
    return false;
}

class ferrix_desktop_screen : public wf::per_output_plugin_instance_t
{
    // Such a pointer is drawn with the screen instead (software), that picture only:
    // locking and unlocking at once takes it off the plane, and wlroots tries the
    // plane again with the next picture (a lock held until a fitting one came
    // would leave even that one off the plane, which costs CPU in a VM). Checked
    // before each frame is drawn, so the pointer is drawn into that frame and the
    // cut-off one isn't shown; and at the frame wlroots asks for when it puts a
    // picture on the plane, in case Wayfire commits that one without drawing.
    wf::effect_hook_t pointer_check = [this] { take_cut_off_pointer_off_plane(); };
    wf::wl_listener_wrapper on_frame;
    bool watching_pointer = false;

    void take_cut_off_pointer_off_plane()
    {
        wlr_output *handle = output->handle;
        if (handle->hardware_cursor && pointer_cut_off(handle, handle->hardware_cursor))
        {
            wlr_output_lock_software_cursors(handle, true);
            wlr_output_lock_software_cursors(handle, false);
        }
    }

    void watch_pointer_size()
    {
        wlr_output *handle = output->handle;
        if (!wlr_output_is_drm(handle) || !handle->impl->get_cursor_sizes)
        {
            return;
        }

        watching_pointer = true;
        output->render->add_effect(&pointer_check, wf::OUTPUT_EFFECT_PRE);
        on_frame.set_callback([this] (void*) { take_cut_off_pointer_off_plane(); });
        on_frame.connect(&handle->events.frame);
    }

    // ---- the strip past the last whole point ------------------------------
    //
    // wlroots 0.18 makes a screen's size in points by dropping the fraction
    // (wlr_output_effective_resolution: 2146 pixels at 2.25 are 953 points, not
    // 953.78), and Wayfire draws nothing past the last whole point: a row or two
    // at the bottom, or columns at the right, stay black at a fractional scale
    // (2146 rows at 2.25, 1504 at 1.5). Each frame the last drawn row and column
    // are stretched over that strip, and when they changed the strip is marked
    // changed with them, so the screen (or a VM's window) is sent it too (12 Dec
    // 2026). The hooks are there only while a screen has such a strip: an
    // overlay hook keeps Wayfire from scanning a full-screen app out directly.
    wf::effect_hook_t edge_damage = [this] { damage_edge_strip(); };
    wf::effect_hook_t edge_fill   = [this] { fill_edge_strip(); };
    bool edge_hooks_set = false;

    struct edge_t
    {
        wlr_box points;   // the screen in points
        int width, height, drawn_width, drawn_height;   // the buffer, and what Wayfire draws of it
    };

    bool edge_strip(edge_t& e) const
    {
        wlr_output *handle = output->handle;
        if (handle->transform != WL_OUTPUT_TRANSFORM_NORMAL)
        {
            return false;
        }

        e.points = output->get_relative_geometry();
        e.width  = handle->width;
        e.height = handle->height;
        e.drawn_width  = std::min(e.width, (int)std::floor(e.points.width * handle->scale));
        e.drawn_height = std::min(e.height, (int)std::floor(e.points.height * handle->scale));
        return e.drawn_width > 0 && e.drawn_height > 0 &&
               (e.drawn_width < e.width || e.drawn_height < e.height);
    }

    void update_edge_hooks()
    {
        edge_t e;
        const bool want = edge_strip(e);
        if (want == edge_hooks_set)
        {
            return;
        }

        if (want)
        {
            output->render->add_effect(&edge_damage, wf::OUTPUT_EFFECT_DAMAGE);
            output->render->add_effect(&edge_fill, wf::OUTPUT_EFFECT_OVERLAY);
            LOGI("ferrix-desktop: ", output->handle->name, " draws ", e.drawn_width, "x", e.drawn_height,
                " of ", e.width, "x", e.height, "; the rest is filled from the edge");
        } else
        {
            output->render->rem_effect(&edge_damage);
            output->render->rem_effect(&edge_fill);
        }

        edge_hooks_set = want;
        output->render->damage_whole();
    }

    // Before the frame: the last row or column of points is to be redrawn,
    // so the strip beyond it is sent with it
    void damage_edge_strip()
    {
        edge_t e;
        if (!edge_strip(e))
        {
            return;
        }

        const wf::region_t scheduled = output->render->get_scheduled_damage();
        const int pw = e.points.width, ph = e.points.height;
        if ((e.drawn_height < e.height) && !(scheduled & wlr_box{0, ph - 1, pw, 1}).empty())
        {
            output->render->damage(wlr_box{0, ph, pw + 1, 1}, false);
        }

        if ((e.drawn_width < e.width) && !(scheduled & wlr_box{pw - 1, 0, 1, ph}).empty())
        {
            output->render->damage(wlr_box{pw, 0, 1, ph + 1}, false);
        }
    }

    // After the scene is drawn: the strip copies the pixels next to it. GLES
    // can't copy within one buffer, so the edge goes out to a buffer of its
    // own and comes back stretched.
    wf::framebuffer_t edge_column, edge_row;

    void copy_out_and_back(const wf::framebuffer_t& fb, wf::framebuffer_t& edge,
        wlr_box from, wlr_box to)
    {
        edge.allocate(from.width, from.height);
        GL_CALL(glBindFramebuffer(GL_READ_FRAMEBUFFER, fb.fb));
        GL_CALL(glBindFramebuffer(GL_DRAW_FRAMEBUFFER, edge.fb));
        GL_CALL(glBlitFramebuffer(from.x, from.y, from.x + from.width, from.y + from.height,
            0, 0, from.width, from.height, GL_COLOR_BUFFER_BIT, GL_NEAREST));
        GL_CALL(glBindFramebuffer(GL_READ_FRAMEBUFFER, edge.fb));
        GL_CALL(glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb.fb));
        GL_CALL(glBlitFramebuffer(0, 0, from.width, from.height,
            to.x, to.y, to.x + to.width, to.y + to.height, GL_COLOR_BUFFER_BIT, GL_NEAREST));
    }

    void fill_edge_strip()
    {
        edge_t e;
        if (!edge_strip(e))
        {
            return;
        }

        const wf::render_target_t fb = output->render->get_target_framebuffer();
        // (Wayfire's buffers hold the screen top row first: GL's row 0 is the
        // screen's top, as read back from them)
        OpenGL::render_begin(fb);
        GL_CALL(glDisable(GL_SCISSOR_TEST));
        if (e.drawn_width < e.width)
        {
            copy_out_and_back(fb, edge_column, {e.drawn_width - 1, 0, 1, e.drawn_height},
                {e.drawn_width, 0, e.width - e.drawn_width, e.drawn_height});
        }

        if (e.drawn_height < e.height)
        {
            copy_out_and_back(fb, edge_row, {0, e.drawn_height - 1, e.width, 1},
                {0, e.drawn_height, e.width, e.height - e.drawn_height});
        }

        OpenGL::render_end();
    }

    wf::signal::connection_t<wf::output_configuration_changed_signal> on_config_changed =
        [this] (wf::output_configuration_changed_signal*) { update_edge_hooks(); };

    wf::option_wrapper_t<bool> zoom_on{"ferrix-desktop/zoom"};
    wf::option_wrapper_t<wf::keybinding_t> modifier{"ferrix-desktop/zoom_modifier"};
    wf::option_wrapper_t<double> speed{"ferrix-desktop/zoom_speed"};
    wf::option_wrapper_t<wf::animation_description_t> smoothing_duration{"ferrix-desktop/zoom_smoothing"};
    wf::option_wrapper_t<bool> invert_on{"ferrix-desktop/invert"};
    wf::animation::simple_animation_t progression{smoothing_duration};
    bool zoom_hook_set = false;
    bool invert_hook_set = false;
    OpenGL::program_t program;

    wf::plugin_activation_data_t grab_interface = {
        .name = "ferrix-desktop",
        .capabilities = 0,
    };

  public:
    void init() override
    {
        progression.set(1, 1);
        output->add_axis(modifier, &axis);

        // Before the first pointer image is set on this screen (plugins load first;
        // a screen plugged in later gets this as it appears)
        static const bool software = rendering_in_software();
        if (software)
        {
            accept_implicit_pointer_buffers(output->handle);
        }

        watch_pointer_size();
        output->connect(&on_config_changed);
        update_edge_hooks();

        OpenGL::render_begin();
        program.set_simple(OpenGL::compile_program(vertex_shader, fragment_shader));
        OpenGL::render_end();

        zoom_on.set_callback([this] { if (!zoom_on) reset_zoom(); });
        invert_on.set_callback([this] { update_invert(); });
        update_invert();
    }

    // ---- zoom -------------------------------------------------------------

    void update_zoom_target(float delta)
    {
        float target = progression.end;
        target -= target * delta * speed;
        target  = wf::clamp(target, 1.0f, 50.0f);
        if (target == progression.end) return;
        progression.animate(target);
        if (!zoom_hook_set)
        {
            zoom_hook_set = true;
            output->render->add_post(&zoom_hook);
            output->render->set_redraw_always();
        }
    }

    void reset_zoom()
    {
        progression.set(1, 1);
        if (zoom_hook_set) unset_zoom_hook();
        output->render->damage_whole();
    }

    wf::axis_callback axis = [=] (wlr_pointer_axis_event *ev)
    {
        // Off: the wheel scrolls as usual, even with Super held
        if (!zoom_on) return false;
        if (!output->can_activate_plugin(&grab_interface)) return false;
        if (ev->orientation != WL_POINTER_AXIS_VERTICAL_SCROLL) return false;
        update_zoom_target(ev->delta);
        return true;
    };

    wf::post_hook_t zoom_hook = [=] (const wf::framebuffer_t& source, const wf::framebuffer_t& destination)
    {
        auto w = destination.viewport_width;
        auto h = destination.viewport_height;
        auto oc = output->get_cursor_position();
        double x, y;
        wlr_box b = output->get_relative_geometry();
        wlr_box_closest_point(&b, oc.x, oc.y, &x, &y);

        wlr_box box = {int(x), int(y), 1, 1};
        box = output->render->get_target_framebuffer().framebuffer_box_from_geometry_box(box);
        x = box.x;
        y = h - box.y;

        const float scale = (progression - 1) / progression;
        const GLint tw = w / progression, th = h / progression;
        const float x1 = x * scale;
        const float y1 = y * scale;

        OpenGL::render_begin(source);
        GL_CALL(glBindFramebuffer(GL_READ_FRAMEBUFFER, source.fb));
        GL_CALL(glBindFramebuffer(GL_DRAW_FRAMEBUFFER, destination.fb));
        GL_CALL(glBlitFramebuffer(x1, y1, x1 + tw, y1 + th, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_LINEAR));
        OpenGL::render_end();

        if (!progression.running() && (progression - 1 <= 0.01)) unset_zoom_hook();
    };

    void unset_zoom_hook()
    {
        output->render->set_redraw_always(false);
        output->render->rem_post(&zoom_hook);
        zoom_hook_set = false;
    }

    // ---- inverted colours -------------------------------------------------

    void update_invert()
    {
        const bool want = invert_on;
        if (want == invert_hook_set) return;
        if (want) output->render->add_post(&invert_hook);
        else output->render->rem_post(&invert_hook);
        invert_hook_set = want;
        output->render->damage_whole();
    }

    wf::post_hook_t invert_hook = [=] (const wf::framebuffer_t& source, const wf::framebuffer_t& destination)
    {
        static const float vertexData[] = {-1.0f, -1.0f, 1.0f, -1.0f, 1.0f, 1.0f, -1.0f, 1.0f};
        static const float coordData[] = {0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f};

        OpenGL::render_begin(destination);
        program.use(wf::TEXTURE_TYPE_RGBA);
        GL_CALL(glBindTexture(GL_TEXTURE_2D, source.tex));
        GL_CALL(glActiveTexture(GL_TEXTURE0));
        program.attrib_pointer("position", 2, 0, vertexData);
        program.attrib_pointer("uvPosition", 2, 0, coordData);
        GL_CALL(glDisable(GL_BLEND));
        GL_CALL(glDrawArrays(GL_TRIANGLE_FAN, 0, 4));
        GL_CALL(glEnable(GL_BLEND));
        GL_CALL(glBindTexture(GL_TEXTURE_2D, 0));
        program.deactivate();
        OpenGL::render_end();
    };

    void fini() override
    {
        if (watching_pointer)
        {
            output->render->rem_effect(&pointer_check);
            on_frame.disconnect();
        }

        if (edge_hooks_set)
        {
            output->render->rem_effect(&edge_damage);
            output->render->rem_effect(&edge_fill);
        }

        if (zoom_hook_set) unset_zoom_hook();
        if (invert_hook_set) output->render->rem_post(&invert_hook);
        output->rem_binding(&axis);
        OpenGL::render_begin();
        program.free_resources();
        edge_column.release();
        edge_row.release();
        OpenGL::render_end();
    }
};

// ---- hot corners --------------------------------------------------------------

class ferrix_corners
{
    wf::option_wrapper_t<bool> tl{"ferrix-desktop/corner_tl"};
    wf::option_wrapper_t<bool> bl{"ferrix-desktop/corner_bl"};
    wf::option_wrapper_t<bool> br{"ferrix-desktop/corner_br"};
    wf::option_wrapper_t<int> delay{"ferrix-desktop/corner_delay"};
    wf::option_wrapper_t<int> size{"ferrix-desktop/corner_size"};
    wf::wl_timer<false> timer;
    std::string current;     // the corner the pointer is in now: tl, bl, br or ""
    bool armed = true;       // fires once per visit: again only after leaving

    void check()
    {
        const wf::pointf_t p = wf::get_core().get_cursor_position();
        wf::output_t *out = wf::get_core().output_layout->get_output_at(p.x, p.y);
        std::string corner;
        if (out)
        {
            const wf::geometry_t g = out->get_layout_geometry();
            const double s = std::max(1, (int)size);
            const bool left = p.x < g.x + s, right = p.x >= g.x + g.width - s;
            const bool top = p.y < g.y + s, bottom = p.y >= g.y + g.height - s;
            if (top && left && tl) corner = "tl";
            else if (bottom && left && bl) corner = "bl";
            else if (bottom && right && br) corner = "br";
        }

        if (corner == current) return;
        current = corner;
        timer.disconnect();
        if (corner.empty())
        {
            armed = true;
            return;
        }

        if (!armed) return;
        // A short rest in the corner, so passing through doesn't set it off
        timer.set_timeout(std::max(0, (int)delay), [this, corner] ()
        {
            if (current != corner) return;
            armed = false;
            wf::get_core().run("ferrix-shell --corner " + corner);
        });
    }

    wf::signal::connection_t<wf::post_input_event_signal<wlr_pointer_motion_event>> on_motion =
        [=] (wf::post_input_event_signal<wlr_pointer_motion_event>*) { check(); };
    wf::signal::connection_t<wf::post_input_event_signal<wlr_pointer_motion_absolute_event>> on_motion_absolute =
        [=] (wf::post_input_event_signal<wlr_pointer_motion_absolute_event>*) { check(); };

  public:
    void init()
    {
        wf::get_core().connect(&on_motion);
        wf::get_core().connect(&on_motion_absolute);
    }

    void fini()
    {
        on_motion.disconnect();
        on_motion_absolute.disconnect();
        timer.disconnect();
    }
};

// Zoom and inverted colours on each screen; one set of hot corners, one watch
// for apps that stop answering, and one for the once-lockers' windows, for
// them all
class ferrix_desktop_plugin : public wf::per_output_plugin_t<ferrix_desktop_screen>
{
    ferrix_corners corners;
    ferrix_frozen frozen;
    ferrix_copyout copyout;
    wf::shared_data::ref_ptr_t<ferrix_once::clients_t> once_clients;
    wf::option_wrapper_t<bool> once_copy_out{"ferrix-desktop/once_copy_out"};
    // From the window's frame (src/decoration)
    wf::signal::connection_t<ferrix_once::chip_signal> on_once_chip = [this] (ferrix_once::chip_signal *ev)
    {
        frozen.tell_watchers({
            {"event", "ferrix-once"}, {"kind", "chip"}, {"once", ev->once}, {"output", ev->output},
            {"x", ev->box.x}, {"y", ev->box.y}, {"width", ev->box.width}, {"height", ev->box.height},
        });
    };

  public:
    void init() override
    {
        wf::per_output_plugin_t<ferrix_desktop_screen>::init();
        corners.init();
        frozen.init();
        copyout.init(wf::get_core().get_current_seat(), once_clients.get(), [this] { return (bool)once_copy_out; });
        wf::get_core().connect(&on_once_chip);
    }

    void fini() override
    {
        on_once_chip.disconnect();
        copyout.fini();
        frozen.fini();
        corners.fini();
        wf::per_output_plugin_t<ferrix_desktop_screen>::fini();
    }
};

DECLARE_WAYFIRE_PLUGIN(ferrix_desktop_plugin);
