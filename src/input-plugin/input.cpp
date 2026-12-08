// Ferrix's input plugin for Wayfire ("ferrix-input"): Mac keyboards and
// touchpad gestures (Control Panel › Keyboard & Mouse). The shell switches
// each part on and off over IPC (wayfire/set-config-options, [ferrix-input])
// and is the only program that can call the methods below
// (src/capture/ipc-server.cpp gives other programs none of them).
//
// MAC KEYBOARDS
//   Apple's keyboards are found by their maker's id (0x05ac over USB and on
//   older Bluetooth ones, 0x004c on newer Bluetooth ones); keyboards named in
//   mac_keyboards count too. Only those keyboards change: a PC keyboard
//   plugged in beside one keeps working as ever.
//
//   The top row (Apple keyboards only). Linux's hid-apple driver gives the
//   special features first (F1 is brightness down …) and F1–F12 with fn, or
//   the other way round (its fnmode). This turns its choice into the
//   person's (fkeys_first). Keyboards hid-apple doesn't know yet (Linux 6.12:
//   the 2024 USB-C keyboards with Touch ID, 0x0321 and 0x0322) send F1–F12
//   and their fn key can't be seen at all: their F-keys become the special
//   features unless fkeys_first. The moon key (Do Not Disturb on a Mac) comes
//   from hid-apple as KEY_SLEEP: it asks the shell for Do Not Disturb, and
//   Ferrix's /etc/udev/rules.d/70-power-switch.rules keeps logind from
//   putting the computer to sleep on it. KEY_POWER from an Apple keyboard
//   (its lock key) locks the screen, as on a Mac.
//
//   Command (mac_keys). Command's own presses never reach xkb or apps.
//   What stands in for it is chosen at the next key (so Command alone does
//   nothing, as on a Mac) and held down for as long as Command is:
//     Ctrl, for nearly everything: ⌘C copies (the app's Ctrl+C), ⌘-click is
//       Ctrl+click. In a terminal (app ids in "terminals") ⌘ plus a letter is
//       Ctrl+Shift plus it, the terminal's own keys (⌘C, ⌘V copy and paste;
//       Control+C still stops a program).
//     Alt, for ⌘Tab and ⌘` (the window switchers, which end when that Alt is
//       let go with Command).
//     Super, for Control+Command plus a key: every Ferrix shortcut ("Super+T")
//       is there on a Mac keyboard as ⌃⌘ plus the same key.
//   Some keys do what they do on a Mac instead (the action goes to the shell,
//   or happens here for windows): ⌘Space Search, ⌘Q close the window, ⌘H and
//   ⌘M minimize, ⇧⌘3 / ⇧⌘4 / ⇧⌘5 screenshot of the screen / an area / the
//   bar (⌃ with them: copied), ⌥⌘Esc Task Manager, ⌃⌘Q lock, ⌃⌘F full
//   screen, ⌃⌘Space emoji, ⌃↑ all desktops, ⌃↓ all windows, ⌃← ⌃→ the
//   desktops (here, with vswitch's animation), ⌘←/→ Home/End, ⌘↑/↓ Ctrl+Home/End, ⌘[ ⌘] back and forward
//   (Alt+←/→), ⌥←/→/↑/↓/⌫/⌦ the Ctrl versions (whole words), ⌥⌘I/J/C/K
//   Ctrl+Shift (developer tools), ⌥⌘←/→ the next tab (Ctrl+PgUp/PgDn),
//   fn+⌃+arrows (fn+arrows are Home/End/PgUp/PgDn from hid-apple) and
//   fn+⌃+F / R tile the window, fn+E emoji. Control+click is a right click.
//
//   How keys change. wlroots keeps the keys down in keyboard->keycodes and
//   drops a press of a key already in it and a release of one not in it, so:
//   a key that becomes another is changed in place on its way down (xkb and
//   apps get the new one) and, on its way up, its release is dropped and the
//   new key's release sent instead, followed by putting back whatever was
//   changed for it. Keys standing in for others (Command's stand-in, Ctrl
//   for Option+←) are sent with wlr_keyboard_notify_key on the same keyboard,
//   always on keycodes nobody holds. A modifier let go for a moment (Option
//   while Option+← is Ctrl+←) is released for xkb and put back in
//   keyboard->keycodes, so its real release still comes; it is pressed again
//   for xkb if still held. Repeats are the apps' own (Wayland).
//
// TOUCHPAD GESTURES (gestures, three_finger_drag; any touchpad)
//   Three fingers (four with three-finger drag) up or down, and the thumb
//   and three fingers pinched or spread, are the desktop's: apps don't get
//   them, and the shell does what Control Panel set for each (gesture.up,
//   gesture.down, gesture.pinch, gesture.spread in shell.json). Left and right
//   are Wayfire's vswipe plugin's (desktops follow the fingers); its
//   "fingers" is set to match by the shell. Three-finger drag is libinput's
//   own (1.27+), set here on every touchpad that has it.
//
// IPC
//   ferrix-input/watch     events on this client: {"event":"ferrix-input",
//                          "kind":"gesture","what":"up"|"down"|"pinch"|"spread",
//                          "open":"expo"|"scale"|""} (an overview open then),
//                          {"kind":"action","what":name} (the keys above:
//                          search, emoji, lock, taskmanager, dnd, desktops,
//                          windows, screenshot-screen, screenshot-area, screenshot-bar,
//                          screenshot-screen-copy, screenshot-area-copy) and
//                          {"kind":"devices", "keyboards":[…]} when Mac
//                          keyboards come and go. Replies with the devices now.
//   ferrix-input/devices   {"keyboards":[{"name","apple","mac","fn_key","product"}],
//                          "touchpads":[{"name","apple","three_finger_drag"}]}
//   With nobody watching, an action runs "ferrix-shell --input-action NAME".
#include <wayfire/core.hpp>
#include <wayfire/input-device.hpp>
#include <wayfire/output.hpp>
#include <wayfire/output-layout.hpp>
#include <wayfire/plugin.hpp>
#include <wayfire/seat.hpp>
#include <wayfire/option-wrapper.hpp>
#include <wayfire/signal-definitions.hpp>
#include <wayfire/toplevel-view.hpp>
#include <wayfire/view.hpp>
#include <wayfire/window-manager.hpp>
#include <wayfire/workspace-set.hpp>
#include <wayfire/util.hpp>
#include <wayfire/util/log.hpp>
#include <wayfire/nonstd/wlroots-full.hpp>
#include <wayfire/plugins/common/shared-core-data.hpp>
#include <wayfire/plugins/ipc/ipc-method-repository.hpp>

#include <libinput.h>
#include <linux/input-event-codes.h>
#include <xkbcommon/xkbcommon.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace ferrix_input
{
namespace
{
constexpr uint32_t VENDOR_APPLE_USB = 0x05ac;
constexpr uint32_t VENDOR_APPLE_BT  = 0x004c;

uint32_t now_ms()
{
    return static_cast<uint32_t>(wf::get_current_time());
}

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [] (unsigned char c) { return std::tolower(c); });
    return s;
}

std::vector<std::string> split(const std::string& s, const std::string& seps)
{
    std::vector<std::string> out;
    std::string cur;
    for (char c : s)
    {
        if (seps.find(c) != std::string::npos)
        {
            if (!cur.empty())
            {
                out.push_back(cur);
            }

            cur.clear();
        } else
        {
            cur += c;
        }
    }

    if (!cur.empty())
    {
        out.push_back(cur);
    }

    for (auto& w : out)
    {
        while (!w.empty() && std::isspace((unsigned char)w.front()))
        {
            w.erase(w.begin());
        }

        while (!w.empty() && std::isspace((unsigned char)w.back()))
        {
            w.pop_back();
        }
    }

    out.erase(std::remove(out.begin(), out.end(), std::string()), out.end());
    return out;
}

// ---- wlroots' list of keys down ---------------------------------------------

bool in_set(wlr_keyboard *kbd, uint32_t code)
{
    return std::find(kbd->keycodes, kbd->keycodes + kbd->num_keycodes, code) != kbd->keycodes + kbd->num_keycodes;
}

void remove_keycode(wlr_keyboard *kbd, uint32_t code)
{
    for (size_t i = 0; i < kbd->num_keycodes; i++)
    {
        if (kbd->keycodes[i] == code)
        {
            kbd->keycodes[i] = kbd->keycodes[kbd->num_keycodes - 1];
            kbd->num_keycodes--;
            return;
        }
    }
}

void add_keycode(wlr_keyboard *kbd, uint32_t code)
{
    if (!in_set(kbd, code) && (kbd->num_keycodes < WLR_KEYBOARD_KEYS_CAP))
    {
        kbd->keycodes[kbd->num_keycodes++] = code;
    }
}

// The modifier a key is for xkb (as Wayfire's keyboard_t::mod_from_key), or 0
uint32_t modifier_of(wlr_keyboard *kbd, uint32_t keycode)
{
    if (!kbd->xkb_state)
    {
        return 0;
    }

    const xkb_keysym_t *syms;
    const int n = xkb_state_key_get_syms(kbd->xkb_state, keycode + 8, &syms);
    for (int i = 0; i < n; i++)
    {
        switch (syms[i])
        {
          case XKB_KEY_Shift_L:
          case XKB_KEY_Shift_R:
            return WLR_MODIFIER_SHIFT;
          case XKB_KEY_Control_L:
          case XKB_KEY_Control_R:
            return WLR_MODIFIER_CTRL;
          case XKB_KEY_Alt_L:
          case XKB_KEY_Alt_R:
          case XKB_KEY_Meta_L:
          case XKB_KEY_Meta_R:
            return WLR_MODIFIER_ALT;
          case XKB_KEY_Super_L:
          case XKB_KEY_Super_R:
            return WLR_MODIFIER_LOGO;
          case XKB_KEY_ISO_Level3_Shift:
            return WLR_MODIFIER_MOD5;
          default:
            break;
        }
    }

    return 0;
}

bool is_command(uint32_t code)
{
    return code == KEY_LEFTMETA || code == KEY_RIGHTMETA;
}

bool is_modifier_key(uint32_t code)
{
    switch (code)
    {
      case KEY_LEFTCTRL:
      case KEY_RIGHTCTRL:
      case KEY_LEFTSHIFT:
      case KEY_RIGHTSHIFT:
      case KEY_LEFTALT:
      case KEY_RIGHTALT:
      case KEY_LEFTMETA:
      case KEY_RIGHTMETA:
        return true;
      default:
        return false;
    }
}

bool is_letter(uint32_t code)
{
    switch (code)
    {
      case KEY_A: case KEY_B: case KEY_C: case KEY_D: case KEY_E: case KEY_F: case KEY_G:
      case KEY_H: case KEY_I: case KEY_J: case KEY_K: case KEY_L: case KEY_M: case KEY_N:
      case KEY_O: case KEY_P: case KEY_Q: case KEY_R: case KEY_S: case KEY_T: case KEY_U:
      case KEY_V: case KEY_W: case KEY_X: case KEY_Y: case KEY_Z:
        return true;
      default:
        return false;
    }
}

// ---- the top row -------------------------------------------------------------

// Which of hid-apple's top-row tables a keyboard has (drivers/hid/hid-apple.c)
enum family_t
{
    FAMILY_OLDER, // aluminium keyboards: apple_fn_keys
    FAMILY_2015,  // Magic Keyboard (2015): magic_keyboard_2015_fn_keys
    FAMILY_2021,  // Magic Keyboard 2021 and later: apple2021_fn_keys
};

family_t family_of(uint32_t product)
{
    switch (product)
    {
      case 0x0267:
      case 0x026c:
        return FAMILY_2015;
      case 0x029a:
      case 0x029c:
      case 0x029f:
      case 0x0320:
      case 0x0321:
      case 0x0322:
        return FAMILY_2021;
      default:
        return FAMILY_OLDER;
    }
}

// The special feature printed on a top-row key, as hid-apple sends it
uint32_t special_of(family_t f, uint32_t fkey)
{
    switch (fkey)
    {
      case KEY_F1:
        return KEY_BRIGHTNESSDOWN;
      case KEY_F2:
        return KEY_BRIGHTNESSUP;
      case KEY_F3:
        return KEY_SCALE;
      case KEY_F4:
        return f == FAMILY_2021 ? KEY_SEARCH : KEY_DASHBOARD;
      case KEY_F5:
        return f == FAMILY_2021 ? KEY_MICMUTE : f == FAMILY_OLDER ? KEY_KBDILLUMDOWN : 0;
      case KEY_F6:
        return f == FAMILY_2021 ? KEY_SLEEP : f == FAMILY_OLDER ? KEY_KBDILLUMUP : 0;
      case KEY_F7:
        return KEY_PREVIOUSSONG;
      case KEY_F8:
        return KEY_PLAYPAUSE;
      case KEY_F9:
        return KEY_NEXTSONG;
      case KEY_F10:
        return KEY_MUTE;
      case KEY_F11:
        return KEY_VOLUMEDOWN;
      case KEY_F12:
        return KEY_VOLUMEUP;
      default:
        return 0;
    }
}

uint32_t fkey_of(family_t f, uint32_t special)
{
    static const uint32_t fkeys[] = {KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6, KEY_F7, KEY_F8, KEY_F9,
        KEY_F10, KEY_F11, KEY_F12};
    for (uint32_t k : fkeys)
    {
        if (special && (special_of(f, k) == special))
        {
            return k;
        }
    }

    return 0;
}

// hid-apple's fnmode: true when it gives the special features first
bool driver_special_first()
{
    std::ifstream f("/sys/module/hid_apple/parameters/fnmode");
    int mode = 3;
    if (f)
    {
        f >> mode;
    }

    // 3 is "auto": the special features first on Apple's own keyboards
    return (mode == 1) || (mode == 3);
}

enum window_op_t
{
    WIN_NONE,
    WIN_CLOSE,
    WIN_MINIMIZE,
    WIN_FULLSCREEN,
    DESKTOP_LEFT,   // the desktop beside this one (vswitch animates it)
    DESKTOP_RIGHT,
};

// What a key does on a Mac keyboard
struct plan_t
{
    std::string action;             // asked of the shell
    window_op_t window = WIN_NONE;  // done here
    int persona = -1;               // Command's stand-in from now: a WLR_MODIFIER_*, 0 none, -1 as it is
    bool switching = false;         // that stand-in stays until Command is let go
    uint32_t key = 0;               // the key that goes down instead (0: this one)
    std::vector<uint32_t> hide;     // modifier keys let go meanwhile
    std::vector<uint32_t> add;      // WLR_MODIFIER_* held down meanwhile
};
}

class plugin_t : public wf::plugin_interface_t
{
    wf::option_wrapper_t<bool> mac_keys{"ferrix-input/mac_keys"};
    wf::option_wrapper_t<bool> fkeys_first{"ferrix-input/fkeys_first"};
    wf::option_wrapper_t<std::string> mac_keyboards{"ferrix-input/mac_keyboards"};
    wf::option_wrapper_t<std::string> terminals{"ferrix-input/terminals"};
    wf::option_wrapper_t<bool> gestures{"ferrix-input/gestures"};
    wf::option_wrapper_t<bool> three_finger_drag{"ferrix-input/three_finger_drag"};
    wf::option_wrapper_t<double> swipe_threshold{"ferrix-input/swipe_threshold"};

    wf::shared_data::ref_ptr_t<wf::ipc::method_repository_t> ipc;
    std::set<wf::ipc::client_interface_t*> watchers;

    // ---- Mac keyboards
    struct held_t
    {
        uint32_t out = 0;               // what went down for it
        bool consumed = false;          // nothing did (an action)
        std::vector<uint32_t> added;    // keys held down for it
        std::vector<uint32_t> hidden;   // modifier keys let go for it
    };

    static held_t consumed_key()
    {
        held_t h;
        h.consumed = true;
        return h;
    }

    struct keyboard_t
    {
        wlr_keyboard *kbd = nullptr;
        std::string name;
        uint32_t product = 0;
        bool apple  = false;       // made by Apple
        bool mac    = false;       // Apple's, or named in mac_keyboards
        bool fn_key = false;       // its fn key reaches us (hid-apple drives it)
        family_t family = FAMILY_OLDER;

        bool fn = false;                  // fn down
        std::set<uint32_t> command;       // Command keys down
        std::set<uint32_t> mods;          // other modifier keys down
        uint32_t persona     = 0;         // the key standing in for Command
        uint32_t persona_mod = 0;         // and what it is (WLR_MODIFIER_*)
        bool switching = false;           // Alt for a window switcher: kept until Command is let go
        std::map<uint32_t, int> hidden;   // modifier keys let go for xkb, how many keys need that
        std::map<uint32_t, int> added;    // keys we hold down, how many need each
        std::map<uint32_t, held_t> held;  // keys changed on their way down
        std::map<uint32_t, std::vector<uint32_t>> clicks;   // buttons that became right clicks, and the Controls let go for them
        std::set<uint32_t> repressed;     // Alt keys pressed again for xkb, no key since
    };
    std::map<wlr_input_device*, keyboard_t> keyboards;
    int injecting = 0;

    // ---- gestures
    struct
    {
        bool on = false;
        double dx = 0, dy = 0;
    } swipe;
    struct
    {
        bool on = false;
        double scale = 1;
    } pinch;

  public:
    void init() override
    {
        for (auto& dev : wf::get_core().get_input_devices())
        {
            added(dev->get_wlr_handle());
        }

        wf::get_core().connect(&on_device_added);
        wf::get_core().connect(&on_device_removed);
        wf::get_core().connect(&on_key);
        wf::get_core().connect(&on_button);
        wf::get_core().connect(&on_swipe_begin);
        wf::get_core().connect(&on_swipe_update);
        wf::get_core().connect(&on_swipe_end);
        wf::get_core().connect(&on_pinch_begin);
        wf::get_core().connect(&on_pinch_update);
        wf::get_core().connect(&on_pinch_end);
        ipc->register_method("ferrix-input/watch", ipc_watch);
        ipc->register_method("ferrix-input/devices", ipc_devices);
        ipc->connect(&on_client_disconnected);
        mac_keyboards.set_callback([this] { rescan(); });
        mac_keys.set_callback([this] { if (!mac_keys) { for (auto& [dev, kb] : keyboards) { reset(kb); } } });
        three_finger_drag.set_callback([this] { apply_touchpads(); });
        apply_touchpads();
    }

    void fini() override
    {
        ipc->unregister_method("ferrix-input/watch");
        ipc->unregister_method("ferrix-input/devices");
        for (auto& [dev, kb] : keyboards)
        {
            reset(kb);
        }

        keyboards.clear();
    }

  private:
    // ---- devices -------------------------------------------------------------

    static libinput_device *libinput_of(wlr_input_device *dev)
    {
        return (dev && wlr_input_device_is_libinput(dev)) ? wlr_libinput_get_device_handle(dev) : nullptr;
    }

    static bool apple_vendor(libinput_device *ld)
    {
        const uint32_t v = libinput_device_get_id_vendor(ld);
        return v == VENDOR_APPLE_USB || v == VENDOR_APPLE_BT;
    }

    void added(wlr_input_device *dev)
    {
        if (!dev || (dev->type != WLR_INPUT_DEVICE_KEYBOARD) || wlr_input_device_get_virtual_keyboard(dev))
        {
            return;
        }

        libinput_device *ld = libinput_of(dev);
        if (!ld)
        {
            return;
        }

        keyboard_t kb;
        kb.kbd     = wlr_keyboard_from_input_device(dev);
        kb.name    = dev->name ? dev->name : "";
        kb.product = libinput_device_get_id_product(ld);
        kb.apple   = apple_vendor(ld);
        kb.fn_key  = libinput_device_keyboard_has_key(ld, KEY_FN) == 1;
        kb.family  = family_of(kb.product);
        kb.mac     = kb.apple || named_mac(kb.name);
        if (!kb.mac)
        {
            return;
        }

        char product[8];
        snprintf(product, sizeof(product), "%04x", kb.product);
        LOGI("ferrix-input: Mac keyboard \"", kb.name, "\" (", kb.apple ? "Apple" : "named", ", product ",
            product, kb.fn_key ? ", fn key seen" : ", no fn key", ")");
        keyboards[dev] = std::move(kb);
        tell({{"kind", "devices"}, {"keyboards", keyboards_json()}});
    }

    bool named_mac(const std::string& name) const
    {
        const std::string n = lower(name);
        for (const auto& w : split(mac_keyboards, ","))
        {
            if (lower(w) == n)
            {
                return true;
            }
        }

        return false;
    }

    void rescan()
    {
        for (auto& [dev, kb] : keyboards)
        {
            reset(kb);
        }

        keyboards.clear();
        for (auto& dev : wf::get_core().get_input_devices())
        {
            added(dev->get_wlr_handle());
        }

        tell({{"kind", "devices"}, {"keyboards", keyboards_json()}});
    }

    wf::signal::connection_t<wf::input_device_added_signal> on_device_added =
        [this] (wf::input_device_added_signal *sig)
    {
        auto dev = sig->device->get_wlr_handle();
        added(dev);
        if (dev->type == WLR_INPUT_DEVICE_POINTER)
        {
            apply_touchpads();
        }
    };

    wf::signal::connection_t<wf::input_device_removed_signal> on_device_removed =
        [this] (wf::input_device_removed_signal *sig)
    {
        if (keyboards.erase(sig->device->get_wlr_handle()))
        {
            tell({{"kind", "devices"}, {"keyboards", keyboards_json()}});
        }
    };

    nlohmann::json keyboards_json() const
    {
        auto out = nlohmann::json::array();
        for (const auto& [dev, kb] : keyboards)
        {
            out.push_back({{"name", kb.name}, {"apple", kb.apple}, {"mac", kb.mac}, {"fn_key", kb.fn_key},
                {"product", kb.product}});
        }

        return out;
    }

    nlohmann::json touchpads_json() const
    {
        auto out = nlohmann::json::array();
        for (auto& dev : wf::get_core().get_input_devices())
        {
            auto h = dev->get_wlr_handle();
            libinput_device *ld = libinput_of(h);
            if (!ld || (h->type != WLR_INPUT_DEVICE_POINTER) || !libinput_device_config_tap_get_finger_count(ld))
            {
                continue;
            }

            out.push_back({{"name", h->name ? h->name : ""}, {"apple", apple_vendor(ld)},
                {"three_finger_drag", libinput_device_config_3fg_drag_get_finger_count(ld) >= 3}});
        }

        return out;
    }

    // ---- three-finger drag ---------------------------------------------------

    void apply_touchpads()
    {
        for (auto& dev : wf::get_core().get_input_devices())
        {
            libinput_device *ld = libinput_of(dev->get_wlr_handle());
            if (!ld || (libinput_device_config_3fg_drag_get_finger_count(ld) < 3))
            {
                continue;
            }

            libinput_device_config_3fg_drag_set_enabled(ld, three_finger_drag ?
                LIBINPUT_CONFIG_3FG_DRAG_ENABLED_3FG : LIBINPUT_CONFIG_3FG_DRAG_DISABLED);
        }
    }

    // ---- sending keys --------------------------------------------------------

    // A key down or up on this keyboard, for xkb, Wayfire and apps alike
    void send(keyboard_t& kb, uint32_t code, bool press)
    {
        if (press)
        {
            remove_keycode(kb.kbd, code);
        } else
        {
            add_keycode(kb.kbd, code);
        }

        wlr_keyboard_key_event ev{};
        ev.time_msec    = now_ms();
        ev.keycode      = code;
        ev.update_state = true;
        ev.state = press ? WL_KEYBOARD_KEY_STATE_PRESSED : WL_KEYBOARD_KEY_STATE_RELEASED;
        injecting++;
        wlr_keyboard_notify_key(kb.kbd, &ev);
        injecting--;
    }

    // A modifier key is held now (and not let go for a moment)
    bool holds(const keyboard_t& kb, uint32_t mod) const
    {
        for (uint32_t code : kb.mods)
        {
            if (!kb.hidden.count(code) && (modifier_of(kb.kbd, code) == mod))
            {
                return true;
            }
        }

        return false;
    }

    std::vector<uint32_t> held_keys(const keyboard_t& kb, uint32_t mod) const
    {
        std::vector<uint32_t> out;
        for (uint32_t code : kb.mods)
        {
            if (modifier_of(kb.kbd, code) == mod)
            {
                out.push_back(code);
            }
        }

        return out;
    }

    // Holds a key down for a modifier; returns it (0: none free)
    uint32_t hold(keyboard_t& kb, uint32_t mod)
    {
        std::vector<uint32_t> candidates;
        switch (mod)
        {
          case WLR_MODIFIER_CTRL:
            candidates = {KEY_RIGHTCTRL, KEY_LEFTCTRL};
            break;
          case WLR_MODIFIER_SHIFT:
            candidates = {KEY_RIGHTSHIFT, KEY_LEFTSHIFT};
            break;
          case WLR_MODIFIER_ALT:
            candidates = {KEY_LEFTALT, KEY_RIGHTALT};
            break;
          case WLR_MODIFIER_LOGO:
            candidates = {KEY_RIGHTMETA, KEY_LEFTMETA};
            break;
          default:
            return 0;
        }

        // One already held for another key does for this one too
        for (uint32_t code : candidates)
        {
            if (kb.added.count(code) && (modifier_of(kb.kbd, code) == mod))
            {
                kb.added[code]++;
                return code;
            }
        }

        for (uint32_t code : candidates)
        {
            if (!in_set(kb.kbd, code) && !kb.mods.count(code) && !kb.command.count(code) &&
                (modifier_of(kb.kbd, code) == mod))
            {
                kb.added[code] = 1;
                send(kb, code, true);
                return code;
            }
        }

        return 0;
    }

    void unhold(keyboard_t& kb, uint32_t code)
    {
        auto it = kb.added.find(code);
        if ((it == kb.added.end()) || (--it->second > 0))
        {
            return;
        }

        kb.added.erase(it);
        send(kb, code, false);
    }

    // A key with no meaning (KEY_UNKNOWN: no symbol in any layout) pressed and
    // let go: an Alt pressed and let go with no key between opens the menu
    // bar in Firefox and others, which an Alt let go for a moment isn't
    void spacer(keyboard_t& kb)
    {
        send(kb, KEY_UNKNOWN, true);
        send(kb, KEY_UNKNOWN, false);
    }

    // A modifier key held but let go for xkb while a key needs that
    void hide(keyboard_t& kb, uint32_t code)
    {
        if (kb.hidden[code]++ > 0)
        {
            return;
        }

        if (modifier_of(kb.kbd, code) == WLR_MODIFIER_ALT)
        {
            spacer(kb);
        }

        kb.repressed.erase(code);
        send(kb, code, false);
        // Still down: its own release must still come to us
        add_keycode(kb.kbd, code);
    }

    void unhide(keyboard_t& kb, uint32_t code)
    {
        auto it = kb.hidden.find(code);
        if ((it == kb.hidden.end()) || (--it->second > 0))
        {
            return;
        }

        kb.hidden.erase(it);
        if (kb.mods.count(code))
        {
            send(kb, code, true);
            if (modifier_of(kb.kbd, code) == WLR_MODIFIER_ALT)
            {
                kb.repressed.insert(code);
            }
        }
    }

    // What stands in for Command from now
    void set_persona(keyboard_t& kb, uint32_t mod)
    {
        if (kb.persona_mod == mod)
        {
            return;
        }

        if (kb.persona)
        {
            uint32_t old = kb.persona;
            kb.persona = 0;
            unhold(kb, old);
        }

        kb.persona_mod = mod;
        if (mod && !holds(kb, mod))
        {
            kb.persona = hold(kb, mod);
        }
    }

    // Everything let go (Mac keys turned off, the plugin unloaded)
    void reset(keyboard_t& kb)
    {
        set_persona(kb, 0);
        kb.switching = false;
        for (auto [code, n] : std::map<uint32_t, int>(kb.added))
        {
            kb.added.erase(code);
            send(kb, code, false);
        }

        for (auto [code, n] : std::map<uint32_t, int>(kb.hidden))
        {
            kb.hidden.erase(code);
            if (kb.mods.count(code))
            {
                send(kb, code, true);
            }
        }

        kb.held.clear();
        kb.command.clear();
    }

    // ---- what a key does on a Mac keyboard -------------------------------------

    bool terminal_in_front() const
    {
        auto view = wf::get_core().seat->get_active_view();
        if (!view)
        {
            return false;
        }

        const std::string id = lower(view->get_app_id());
        for (const auto& w : split(terminals, " ,"))
        {
            if (id.find(lower(w)) != std::string::npos)
            {
                return true;
            }
        }

        return false;
    }

    plan_t plan_for(keyboard_t& kb, uint32_t key) const
    {
        const bool M = !kb.command.empty();
        const bool C = holds(kb, WLR_MODIFIER_CTRL);
        const bool O = holds(kb, WLR_MODIFIER_ALT);
        const bool S = holds(kb, WLR_MODIFIER_SHIFT);
        const bool F = kb.fn;
        const auto ctrl_keys = held_keys(kb, WLR_MODIFIER_CTRL);
        const auto alt_keys  = held_keys(kb, WLR_MODIFIER_ALT);
        plan_t p;

        // fn+⌃ with the arrows (Home, End, PgUp, PgDn from hid-apple), F and R: the window's tiles
        if (F && C && !M && !O)
        {
            uint32_t to = 0;
            switch (key)
            {
              case KEY_HOME:
                to = KEY_LEFT;
                break;
              case KEY_END:
                to = KEY_RIGHT;
                break;
              case KEY_PAGEUP:
              case KEY_F:
                to = KEY_UP;
                break;
              case KEY_PAGEDOWN:
              case KEY_R:
                to = KEY_DOWN;
                break;
              default:
                break;
            }

            if (to)
            {
                p.key  = to;
                p.hide = ctrl_keys;
                p.add  = {WLR_MODIFIER_LOGO};
                return p;
            }
        }

        if (!M)
        {
            if (F && !C && !O && (key == KEY_E))
            {
                p.action = "emoji";
            } else if (C && !O && !S && !F)
            {
                switch (key)
                {
                  case KEY_UP:
                    p.action = "desktops";
                    break;
                  case KEY_DOWN:
                    p.action = "windows";
                    break;
                  case KEY_LEFT:
                    p.window = DESKTOP_LEFT;
                    break;
                  case KEY_RIGHT:
                    p.window = DESKTOP_RIGHT;
                    break;
                  default:
                    break;
                }
            } else if (O && !C)
            {
                switch (key)
                {
                  case KEY_LEFT:
                  case KEY_RIGHT:
                  case KEY_UP:
                  case KEY_DOWN:
                  case KEY_BACKSPACE:
                  case KEY_DELETE:
                    p.hide = alt_keys;
                    p.add  = {WLR_MODIFIER_CTRL};
                    break;
                  default:
                    break;
                }
            }

            return p;
        }

        // Command is down. While a window switcher runs, everything is Alt+key.
        if (kb.switching)
        {
            p.persona = WLR_MODIFIER_ALT;
            return p;
        }

        if (C && !O)
        {
            if (!S && (key == KEY_Q))
            {
                p.action = "lock";
            } else if (!S && (key == KEY_F))
            {
                p.window = WIN_FULLSCREEN;
            } else if (!S && (key == KEY_SPACE))
            {
                p.action = "emoji";
            } else if (S && (key == KEY_3))
            {
                p.action = "screenshot-screen-copy";
            } else if (S && (key == KEY_4))
            {
                p.action = "screenshot-area-copy";
            } else
            {
                // Ferrix's Super shortcut for the key
                p.persona = WLR_MODIFIER_LOGO;
                p.hide    = ctrl_keys;
            }

            return p;
        }

        if (O && !C)
        {
            p.persona = WLR_MODIFIER_CTRL;
            if (key == KEY_ESC)
            {
                p = plan_t{};
                p.action = "taskmanager";
            } else if (!S && ((key == KEY_I) || (key == KEY_J) || (key == KEY_C) || (key == KEY_K)))
            {
                p.hide = alt_keys;
                p.add  = {WLR_MODIFIER_SHIFT};
            } else if ((key == KEY_LEFT) || (key == KEY_RIGHT))
            {
                p.hide = alt_keys;
                p.key  = key == KEY_LEFT ? KEY_PAGEUP : KEY_PAGEDOWN;
            }

            return p;
        }

        if (C && O)
        {
            p.persona = WLR_MODIFIER_CTRL;
            return p;
        }

        // ⌘ on its own (or with Shift)
        switch (key)
        {
          case KEY_SPACE:
            if (!S)
            {
                p.action = "search";
                return p;
            }

            break;
          case KEY_TAB:
          case KEY_GRAVE:
            p.persona   = WLR_MODIFIER_ALT;
            p.switching = true;
            return p;
          case KEY_3:
          case KEY_4:
          case KEY_5:
            if (S)
            {
                p.action = key == KEY_3 ? "screenshot-screen" : key == KEY_4 ? "screenshot-area" : "screenshot-bar";
                return p;
            }

            break;
          case KEY_Q:
            if (!S)
            {
                p.window = WIN_CLOSE;
                return p;
            }

            break;
          case KEY_H:
          case KEY_M:
            if (!S)
            {
                p.window = WIN_MINIMIZE;
                return p;
            }

            break;
          case KEY_LEFT:
          case KEY_RIGHT:
            p.persona = 0;
            p.key     = key == KEY_LEFT ? KEY_HOME : KEY_END;
            return p;
          case KEY_UP:
          case KEY_DOWN:
            p.persona = WLR_MODIFIER_CTRL;
            p.key     = key == KEY_UP ? KEY_HOME : KEY_END;
            return p;
          case KEY_LEFTBRACE:
          case KEY_RIGHTBRACE:
            if (!S)
            {
                p.persona = 0;
                p.add     = {WLR_MODIFIER_ALT};
                p.key     = key == KEY_LEFTBRACE ? KEY_LEFT : KEY_RIGHT;
                return p;
            }

            break;
          default:
            break;
        }

        p.persona = WLR_MODIFIER_CTRL;
        if (!S && is_letter(key) && terminal_in_front())
        {
            p.add = {WLR_MODIFIER_SHIFT};
        }

        return p;
    }

    // The top row's key as the person wants it (Apple keyboards)
    uint32_t top_row(const keyboard_t& kb, uint32_t code) const
    {
        if (!kb.apple)
        {
            return code;
        }

        const bool want_special = !fkeys_first;
        if (!kb.fn_key)
        {
            // The driver doesn't know this keyboard: F1–F12 always, fn unseen
            const uint32_t s = special_of(FAMILY_2021, code);
            return (want_special && s) ? s : code;
        }

        if (want_special == driver_special_first())
        {
            return code;
        }

        const uint32_t f = fkey_of(kb.family, code);
        if (f)
        {
            return f;
        }

        const uint32_t s = special_of(kb.family, code);
        return s ? s : code;
    }

    // ---- actions ---------------------------------------------------------------

    void action(const std::string& what)
    {
        if (watchers.empty())
        {
            wf::get_core().run("ferrix-shell --input-action " + what);
            return;
        }

        tell({{"kind", "action"}, {"what", what}});
    }

    void window_op(window_op_t what)
    {
        if ((what == DESKTOP_LEFT) || (what == DESKTOP_RIGHT))
        {
            auto *output = wf::get_core().seat->get_active_output();
            if (!output)
            {
                return;
            }

            auto ws   = output->wset()->get_current_workspace();
            auto grid = output->wset()->get_workspace_grid_size();
            ws.x += what == DESKTOP_LEFT ? -1 : 1;
            if ((ws.x >= 0) && (ws.x < grid.width))
            {
                output->wset()->request_workspace(ws);
            }

            return;
        }

        auto view = wf::toplevel_cast(wf::get_core().seat->get_active_view());
        if (!view || !view->is_mapped())
        {
            return;
        }

        switch (what)
        {
          case WIN_CLOSE:
            view->close();
            break;
          case WIN_MINIMIZE:
            wf::get_core().default_wm->minimize_request(view, true);
            break;
          case WIN_FULLSCREEN:
            wf::get_core().default_wm->fullscreen_request(view, view->get_output(), !view->pending_fullscreen());
            break;
          default:
            break;
        }
    }

    // ---- every key ---------------------------------------------------------------

    wf::signal::connection_t<wf::input_event_signal<wlr_keyboard_key_event>> on_key =
        [this] (wf::input_event_signal<wlr_keyboard_key_event> *sig)
    {
        if (injecting || !sig->device || (sig->mode == wf::input_event_processing_mode_t::IGNORE))
        {
            return;
        }

        auto it = keyboards.find(sig->device);
        if (it == keyboards.end())
        {
            return;
        }

        keyboard_t& kb = it->second;
        auto ev = sig->event;
        const uint32_t code = ev->keycode;
        const bool press    = ev->state == WL_KEYBOARD_KEY_STATE_PRESSED;
        auto consume = [&] ()
        {
            sig->mode = wf::input_event_processing_mode_t::IGNORE;
            ev->update_state = false;
        };

        // A key changed on its way down goes up the same way
        if (!press)
        {
            auto h = kb.held.find(code);
            if (h != kb.held.end())
            {
                held_t done = h->second;
                kb.held.erase(h);
                consume();
                if (!done.consumed)
                {
                    send(kb, done.out, false);
                }

                for (uint32_t c : done.added)
                {
                    unhold(kb, c);
                }

                for (uint32_t c : done.hidden)
                {
                    unhide(kb, c);
                }

                return;
            }
        }

        if (code == KEY_FN)
        {
            kb.fn = press;
            return;
        }

        const bool mac = mac_keys && kb.mac;
        if (mac && is_command(code))
        {
            consume();
            if (press)
            {
                kb.command.insert(code);
            } else
            {
                kb.command.erase(code);
                if (kb.command.empty())
                {
                    kb.switching = false;
                    set_persona(kb, 0);
                }
            }

            return;
        }

        if (is_modifier_key(code))
        {
            if (press)
            {
                kb.mods.insert(code);
                if (kb.hidden.count(code))
                {
                    // Pressed again while a key still needs it let go: it goes
                    // down for xkb when that key is let go (unhide)
                    consume();
                }
            } else
            {
                kb.mods.erase(code);
                if (kb.hidden.count(code))
                {
                    // Let go for xkb already
                    consume();
                } else if (kb.repressed.erase(code))
                {
                    // Pressed again for xkb after its key: not an Alt tapped on its own
                    spacer(kb);
                }
            }

            return;
        }

        if (!press)
        {
            return;
        }

        kb.repressed.clear();

        uint32_t key = top_row(kb, code);
        if (((key == KEY_SLEEP) || (key == KEY_POWER)) && kb.apple)
        {
            // The moon key: Do Not Disturb, never sleep. The lock key (Touch
            // ID's): lock the screen. (Ferrix's 70-power-switch.rules keeps
            // logind from acting on them.)
            consume();
            kb.held[code] = consumed_key();
            action(key == KEY_SLEEP ? "dnd" : "lock");
            return;
        }

        plan_t p;
        if (mac)
        {
            p = plan_for(kb, key);
        }

        if (!p.action.empty() || (p.window != WIN_NONE))
        {
            consume();
            kb.held[code] = consumed_key();
            if (!p.action.empty())
            {
                action(p.action);
            } else
            {
                window_op(p.window);
            }

            return;
        }

        if (!kb.command.empty() && mac)
        {
            const uint32_t keep = kb.persona_mod ? kb.persona_mod : (uint32_t)WLR_MODIFIER_CTRL;
            set_persona(kb, p.persona >= 0 ? (uint32_t)p.persona : keep);
            kb.switching |= p.switching;
        }

        held_t h;
        h.out = p.key ? p.key : key;
        for (uint32_t c : p.hide)
        {
            hide(kb, c);
            h.hidden.push_back(c);
        }

        for (uint32_t mod : p.add)
        {
            if (holds(kb, mod))
            {
                continue;
            }

            if (uint32_t c = hold(kb, mod))
            {
                h.added.push_back(c);
            }
        }

        if (h.out != code)
        {
            ev->keycode = h.out;
        }

        if ((h.out != code) || !h.hidden.empty() || !h.added.empty())
        {
            kb.held[code] = h;
        }
    };

    // ⌘-click is Ctrl+click (Command's stand-in goes down first); Control+click
    // is a right click
    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_button_event>> on_button =
        [this] (wf::input_event_signal<wlr_pointer_button_event> *sig)
    {
        if (!mac_keys)
        {
            return;
        }

        auto ev = sig->event;
        for (auto& [dev, kb] : keyboards)
        {
            if (!kb.mac)
            {
                continue;
            }

            if (ev->state == WL_POINTER_BUTTON_STATE_RELEASED)
            {
                auto click = kb.clicks.find(ev->button);
                if (click != kb.clicks.end())
                {
                    const auto hidden = click->second;
                    kb.clicks.erase(click);
                    ev->button = BTN_RIGHT;
                    for (uint32_t c : hidden)
                    {
                        unhide(kb, c);
                    }
                }

                continue;
            }

            if (!kb.command.empty() && !kb.persona_mod)
            {
                set_persona(kb, WLR_MODIFIER_CTRL);
            } else if (kb.command.empty() && (ev->button == BTN_LEFT) && holds(kb, WLR_MODIFIER_CTRL) &&
                       !holds(kb, WLR_MODIFIER_ALT) && !holds(kb, WLR_MODIFIER_SHIFT))
            {
                const auto ctrl = held_keys(kb, WLR_MODIFIER_CTRL);
                for (uint32_t c : ctrl)
                {
                    hide(kb, c);
                }

                kb.clicks[ev->button] = ctrl;
                ev->button = BTN_RIGHT;
            }
        }
    };

    // ---- gestures ----------------------------------------------------------------

    uint32_t swipe_fingers() const
    {
        return three_finger_drag ? 4 : 3;
    }

    static bool desktop_swipe_running()
    {
        for (auto *output : wf::get_core().output_layout->get_outputs())
        {
            if (output->is_plugin_active("vswipe"))
            {
                return true;
            }
        }

        return false;
    }

    // The overview open now, if any: "expo" (all desktops) or "scale" (all windows)
    static std::string open_overview()
    {
        for (auto *output : wf::get_core().output_layout->get_outputs())
        {
            for (const char *name : {"expo", "scale"})
            {
                if (output->is_plugin_active(name))
                {
                    return name;
                }
            }
        }

        return "";
    }

    void gesture(const std::string& what)
    {
        const std::string open = open_overview();
        if (watchers.empty())
        {
            wf::get_core().run("ferrix-shell --input-action gesture-" + what + (open.empty() ? "" : "-" + open));
            return;
        }

        tell({{"kind", "gesture"}, {"what", what}, {"open", open}});
    }

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_swipe_begin_event>> on_swipe_begin =
        [this] (wf::input_event_signal<wlr_pointer_swipe_begin_event> *sig)
    {
        swipe.on = gestures && (sig->event->fingers == swipe_fingers());
        swipe.dx = swipe.dy = 0;
        if (swipe.on)
        {
            sig->mode = wf::input_event_processing_mode_t::IGNORE;
        }
    };

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_swipe_update_event>> on_swipe_update =
        [this] (wf::input_event_signal<wlr_pointer_swipe_update_event> *sig)
    {
        if (!swipe.on)
        {
            return;
        }

        swipe.dx += sig->event->dx;
        swipe.dy += sig->event->dy;
        sig->mode = wf::input_event_processing_mode_t::IGNORE;
    };

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_swipe_end_event>> on_swipe_end =
        [this] (wf::input_event_signal<wlr_pointer_swipe_end_event> *sig)
    {
        if (!swipe.on)
        {
            return;
        }

        swipe.on  = false;
        sig->mode = wf::input_event_processing_mode_t::IGNORE;
        if (sig->event->cancelled || desktop_swipe_running())
        {
            return;
        }

        const double ax = std::abs(swipe.dx), ay = std::abs(swipe.dy);
        if ((ay >= (double)swipe_threshold) && (ay > 1.3 * ax))
        {
            gesture(swipe.dy < 0 ? "up" : "down");
        }
    };

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_pinch_begin_event>> on_pinch_begin =
        [this] (wf::input_event_signal<wlr_pointer_pinch_begin_event> *sig)
    {
        pinch.on    = gestures && (sig->event->fingers >= 3);
        pinch.scale = 1;
        if (pinch.on)
        {
            sig->mode = wf::input_event_processing_mode_t::IGNORE;
        }
    };

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_pinch_update_event>> on_pinch_update =
        [this] (wf::input_event_signal<wlr_pointer_pinch_update_event> *sig)
    {
        if (!pinch.on)
        {
            return;
        }

        pinch.scale = sig->event->scale;
        sig->mode   = wf::input_event_processing_mode_t::IGNORE;
    };

    wf::signal::connection_t<wf::input_event_signal<wlr_pointer_pinch_end_event>> on_pinch_end =
        [this] (wf::input_event_signal<wlr_pointer_pinch_end_event> *sig)
    {
        if (!pinch.on)
        {
            return;
        }

        pinch.on  = false;
        sig->mode = wf::input_event_processing_mode_t::IGNORE;
        if (sig->event->cancelled)
        {
            return;
        }

        if (pinch.scale < 0.7)
        {
            gesture("pinch");
        } else if (pinch.scale > 1.4)
        {
            gesture("spread");
        }
    };

    // ---- IPC ---------------------------------------------------------------------

    void tell(nlohmann::json ev)
    {
        ev["event"] = "ferrix-input";
        for (auto client : watchers)
        {
            client->send_json(ev);
        }
    }

    nlohmann::json devices_json() const
    {
        return {{"result", "ok"}, {"keyboards", keyboards_json()}, {"touchpads", touchpads_json()}};
    }

    wf::ipc::method_callback_full ipc_watch =
        [this] (nlohmann::json, wf::ipc::client_interface_t *client) -> nlohmann::json
    {
        if (client)
        {
            watchers.insert(client);
        }

        return devices_json();
    };

    wf::ipc::method_callback ipc_devices = [this] (nlohmann::json) -> nlohmann::json
    {
        return devices_json();
    };

    wf::signal::connection_t<wf::ipc::client_disconnected_signal> on_client_disconnected =
        [this] (wf::ipc::client_disconnected_signal *ev)
    {
        watchers.erase(ev->client);
    };
};
}

DECLARE_WAYFIRE_PLUGIN(ferrix_input::plugin_t);
