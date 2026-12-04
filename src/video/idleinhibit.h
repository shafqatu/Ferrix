#pragma once
// Keeps the screen on (no dimming, no screen saver, no sleep) while a video
// plays, the Wayland way: an idle inhibitor on the window showing the video
// (zwp_idle_inhibit_manager_v1, which Wayfire honours). It only holds while
// that window is visible, so a video playing in a hidden window doesn't keep
// the screen awake. Does nothing off Wayland (tests, offscreen).
#include <QObject>
#include <QPointer>
#include <cstdint>

class QWindow;
struct wl_display;
struct wl_event_queue;
struct wl_registry;
struct zwp_idle_inhibit_manager_v1;
struct zwp_idle_inhibitor_v1;

namespace Video
{
class IdleInhibitor : public QObject
{
    Q_OBJECT
  public:
    explicit IdleInhibitor(QObject *parent = nullptr);
    ~IdleInhibitor() override;

    bool available() const { return m_manager != nullptr; }
    // Hold the screen awake through this window, or let go (nullptr)
    void hold(QWindow *window);
    bool holding() const { return m_inhibitor != nullptr; }

    // The registry's listener
    static void global(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t version);
    static void globalRemove(void *data, wl_registry *registry, uint32_t name);

  private:
    void release();
    wl_display *m_display = nullptr;
    wl_display *m_wrapper = nullptr;
    wl_event_queue *m_queue = nullptr;
    wl_registry *m_registry = nullptr;
    zwp_idle_inhibit_manager_v1 *m_manager = nullptr;
    zwp_idle_inhibitor_v1 *m_inhibitor = nullptr;
    QPointer<QWindow> m_window;
};
}
