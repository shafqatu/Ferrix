#pragma once
// Whole-frame painting for Qt Quick's software renderer on Wayland, for the
// frames that need it.
//
// The software renderer repaints only the parts of a window that changed and
// relies on the buffer it draws into holding the previous frame. When the
// compositor still holds the last buffer, Qt Wayland 6.8 draws into another
// one: into one it has used before, it first copies what changed since
// (qwaylandshmbackingstore.cpp, recreateBackBufferIfNeeded), but a buffer it
// has just made starts empty and nothing is copied into it, so the unchanged
// parts come out transparent: panels appear in pieces, more often on slow
// machines. So a frame drawn into a buffer Qt has just made is painted whole.
//
// Every other frame is painted in part, and the compositor is told only that
// part changed. Until 9 Dec 2026 every frame was whole: a blinking text
// cursor, a hover highlight or Task Manager's tick redrew the whole window,
// and Wayfire, drawing in software on one core without a GPU, then redrew the
// whole window too (30-45 ms a frame; Wayfire at half a core with the pointer
// over Task Manager's list). Wayfire there keeps a window's last buffer until
// it has drawn it (some 30 ms), so a second frame soon after lands in the
// other buffer: that switch is copied by Qt, not painted whole.
//
// Only used with the software renderer (machines without a usable GPU); with
// a GPU, Qt renders every frame in full anyway.

#include <QBackingStore>
#include <QGuiApplication>
#include <QImage>
#include <QList>
#include <QQuickWindow>
#include <memory>
#include <QtQuick/private/qquickwindow_p.h>
#include <QtQuick/private/qsgabstractsoftwarerenderer_p.h>
#include <QtQuick/private/qsgsoftwarerenderloop_p.h>

namespace ferrix {

/** The buffer the window's next frame will be drawn into, as a number that is
    new for each buffer Qt makes; 0 if it can't be told (then paint it whole). */
inline quint64 nextFrameBuffer(QQuickWindow *window)
{
    // The software render loop (the only one used here: QSG_RENDER_LOOP isn't set)
    // keeps each window's backing store
    QSGRenderLoop *loop = QSGRenderLoop::instance();
    if (!loop || !loop->inherits("QSGSoftwareRenderLoop")) return 0;
    QBackingStore *store = static_cast<QSGSoftwareRenderLoop *>(loop)->m_backingStores.value(window);
    if (!store) return 0;
    // What the renderer itself does first: this picks the buffer, making a new
    // one if the compositor holds all the others
    store->beginPaint(QRegion());
    QPaintDevice *device = store->paintDevice();
    store->endPaint();
    if (!device || device->devType() != QInternal::Image) return 0;
    // The image's serial number: new for a new buffer even at a reused address
    // (the low half counts writes to the same image)
    return quint64(static_cast<QImage *>(device)->cacheKey()) >> 32;
}

inline void paintWholeFrames(QQuickWindow *window)
{
    if (!window || QQuickWindow::sceneGraphBackend() != QLatin1String("software"))
        return;
    // Once per window (the shell also asks for windows it makes later)
    if (window->property("ferrixWholeFrames").toBool()) return;
    window->setProperty("ferrixWholeFrames", true);
    // The buffers already drawn into (Qt keeps at most five a window)
    auto known = std::make_shared<QList<quint64>>();
    QObject::connect(window, &QQuickWindow::beforeRendering, window, [window, known] {
        // The software render loop renders on the GUI thread, right after this signal.
        auto *renderer = dynamic_cast<QSGAbstractSoftwareRenderer *>(QQuickWindowPrivate::get(window)->renderer);
        if (!renderer) return;
        const quint64 buffer = nextFrameBuffer(window);
        if (buffer != 0 && known->contains(buffer)) return;
        renderer->markDirty();
        if (buffer == 0) return;
        known->append(buffer);
        if (known->size() > 8) known->removeFirst();
    }, Qt::DirectConnection);
}

inline void paintWholeFramesForAllWindows()
{
    for (QWindow *w : QGuiApplication::topLevelWindows())
        if (auto *qw = qobject_cast<QQuickWindow *>(w))
            paintWholeFrames(qw);
}

} // namespace ferrix
