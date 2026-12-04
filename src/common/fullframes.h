#pragma once
// Whole-frame painting for Qt Quick's software renderer on Wayland.
//
// The software renderer repaints only the parts of a window that changed and
// relies on the buffer it draws into still holding the previous frame. When
// the compositor has not yet released the buffers it holds, Qt Wayland 6.8
// draws into a fresh, empty buffer instead and copies nothing into it, so the
// unchanged parts come out transparent: panels appear in pieces, more often
// on slow machines. Marking the whole window dirty just before each frame
// makes every frame complete, whichever buffer it lands in.
//
// Only used with the software renderer (machines without a usable GPU); with
// a GPU, Qt renders every frame in full anyway.

#include <QGuiApplication>
#include <QQuickWindow>
#include <QtQuick/private/qquickwindow_p.h>
#include <QtQuick/private/qsgabstractsoftwarerenderer_p.h>

namespace ferrix {

inline void paintWholeFrames(QQuickWindow *window)
{
    if (!window || QQuickWindow::sceneGraphBackend() != QLatin1String("software"))
        return;
    // Once per window (the shell also asks for windows it makes later)
    if (window->property("ferrixWholeFrames").toBool()) return;
    window->setProperty("ferrixWholeFrames", true);
    QObject::connect(window, &QQuickWindow::beforeRendering, window, [window] {
        // The software render loop renders on the GUI thread, right after this signal.
        if (auto *renderer = dynamic_cast<QSGAbstractSoftwareRenderer *>(QQuickWindowPrivate::get(window)->renderer))
            renderer->markDirty();
    }, Qt::DirectConnection);
}

inline void paintWholeFramesForAllWindows()
{
    for (QWindow *w : QGuiApplication::topLevelWindows())
        if (auto *qw = qobject_cast<QQuickWindow *>(w))
            paintWholeFrames(qw);
}

} // namespace ferrix
