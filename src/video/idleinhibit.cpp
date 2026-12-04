#include "idleinhibit.h"

#include "idle-inhibit-unstable-v1-client-protocol.h"

#include <QGuiApplication>
#include <QWindow>
#include <qpa/qplatformwindow_p.h>
#include <wayland-client.h>

namespace Video
{
static const wl_registry_listener registryListener = {&IdleInhibitor::global, &IdleInhibitor::globalRemove};

IdleInhibitor::IdleInhibitor(QObject *parent) : QObject(parent)
{
    auto *app = qGuiApp ? qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>() : nullptr;
    m_display = app ? app->display() : nullptr;
    if (!m_display) return;
    // Our own queue: our requests never run Qt's event handlers, nor Qt ours
    m_queue = wl_display_create_queue(m_display);
    m_wrapper = static_cast<wl_display *>(wl_proxy_create_wrapper(m_display));
    wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(m_wrapper), m_queue);
    m_registry = wl_display_get_registry(m_wrapper);
    wl_registry_add_listener(m_registry, &registryListener, this);
    wl_display_roundtrip_queue(m_display, m_queue);
}

IdleInhibitor::~IdleInhibitor()
{
    release();
    if (m_manager) zwp_idle_inhibit_manager_v1_destroy(m_manager);
    if (m_registry) wl_registry_destroy(m_registry);
    if (m_wrapper) wl_proxy_wrapper_destroy(m_wrapper);
    if (m_queue) wl_event_queue_destroy(m_queue);
}

void IdleInhibitor::global(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t)
{
    auto *self = static_cast<IdleInhibitor *>(data);
    if (qstrcmp(interface, zwp_idle_inhibit_manager_v1_interface.name) == 0 && !self->m_manager)
        self->m_manager = static_cast<zwp_idle_inhibit_manager_v1 *>(wl_registry_bind(registry, name, &zwp_idle_inhibit_manager_v1_interface, 1));
}

void IdleInhibitor::globalRemove(void *, wl_registry *, uint32_t) {}

void IdleInhibitor::release()
{
    if (m_inhibitor) {
        zwp_idle_inhibitor_v1_destroy(m_inhibitor);
        m_inhibitor = nullptr;
        if (m_display) wl_display_flush(m_display);
    }
}

void IdleInhibitor::hold(QWindow *window)
{
    if (window == m_window && (m_inhibitor || !window)) return;
    release();
    m_window = window;
    if (!window || !m_manager) return;
    auto *wl = window->nativeInterface<QNativeInterface::Private::QWaylandWindow>();
    wl_surface *surface = wl ? wl->surface() : nullptr;
    if (!surface) {
        // Not shown yet: try again once it has a surface
        m_window = nullptr;
        return;
    }
    m_inhibitor = zwp_idle_inhibit_manager_v1_create_inhibitor(m_manager, surface);
    wl_display_flush(m_display);
}
}
