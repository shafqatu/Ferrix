#include "layer.h"
#include <LayerShellQt/Window>
#include <QRegion>
#include <QWindow>

using LW = LayerShellQt::Window;

void Layer::setup(QObject *window, int layer, int anchors, int exclusiveZone, int keyboard,
                  const QString &scope, int top, int right, int bottom, int left)
{
    auto *w = qobject_cast<QWindow *>(window);
    if (!w) return;
    LW *lw = LW::get(w);
    lw->setScope(scope);
    lw->setLayer(static_cast<LW::Layer>(layer));
    lw->setAnchors(LW::Anchors(static_cast<int>(anchors)));
    lw->setExclusiveZone(exclusiveZone);
    lw->setKeyboardInteractivity(static_cast<LW::KeyboardInteractivity>(keyboard));
    lw->setMargins(QMargins(left, top, right, bottom));
    lw->setScreenConfiguration(LW::ScreenFromQWindow);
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
