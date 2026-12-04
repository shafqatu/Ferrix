#include "layer.h"
#include <LayerShellQt/Window>
#include <QGuiApplication>
#include <QHash>
#include <QPointer>
#include <QRegion>
#include <QScreen>
#include <QWindow>

using LW = LayerShellQt::Window;

// A layer-shell window goes on the screen it was made for: its host's (the
// screen's wallpaper window, its transient parent), else its own. LayerShellQt
// reads QWindow::screen() when the window is shown, but Qt picks a window's
// screen again from its position whenever its size changes, and a layer
// window's position means nothing (its anchors place it). So the screen is
// put back each time Qt moves it.
static QHash<QWindow *, QPointer<QScreen>> s_pinned;

static void pinToScreen(QWindow *w)
{
    QScreen *want = w->transientParent() ? w->transientParent()->screen() : w->screen();
    if (!want) return;
    const bool known = s_pinned.contains(w);
    s_pinned.insert(w, want);
    if (w->screen() != want) w->setScreen(want);
    if (known) return;
    QObject::connect(w, &QObject::destroyed, [w] { s_pinned.remove(w); });
    QObject::connect(w, &QWindow::screenChanged, w, [w](QScreen *now) {
        QScreen *want = s_pinned.value(w);
        if (want && now != want && QGuiApplication::screens().contains(want)) w->setScreen(want);
    });
}

void Layer::setup(QObject *window, int layer, int anchors, int exclusiveZone, int keyboard,
                  const QString &scope, int top, int right, int bottom, int left)
{
    auto *w = qobject_cast<QWindow *>(window);
    if (!w) return;
    pinToScreen(w);
    LW *lw = LW::get(w);
    lw->setScope(scope);
    lw->setLayer(static_cast<LW::Layer>(layer));
    lw->setAnchors(LW::Anchors(static_cast<int>(anchors)));
    lw->setExclusiveZone(exclusiveZone);
    lw->setKeyboardInteractivity(static_cast<LW::KeyboardInteractivity>(keyboard));
    lw->setMargins(QMargins(left, top, right, bottom));
    lw->setScreenConfiguration(LW::ScreenFromQWindow);
    pinToScreen(w);   // making the window (LW::get) may have moved it
}

void Layer::setMargins(QObject *window, int top, int right, int bottom, int left)
{
    if (auto *w = qobject_cast<QWindow *>(window)) LW::get(w)->setMargins(QMargins(left, top, right, bottom));
}

void Layer::setExclusiveZone(QObject *window, int zone)
{
    if (auto *w = qobject_cast<QWindow *>(window)) LW::get(w)->setExclusiveZone(zone);
}

void Layer::setKeyboard(QObject *window, int keyboard)
{
    if (auto *w = qobject_cast<QWindow *>(window))
        LW::get(w)->setKeyboardInteractivity(static_cast<LW::KeyboardInteractivity>(keyboard));
}

void Layer::setInputRect(QObject *window, int x, int y, int w, int h)
{
    if (auto *win = qobject_cast<QWindow *>(window)) win->setMask(QRegion(x, y, w, h));
}
