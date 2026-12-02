#pragma once
// Layer-shell setup for the recorder's own surfaces (the recording bar, the
// area's frame, drawing on the screen, the camera bubble), after the
// shell's Layer (src/shell/layer.cpp). Every surface here is placed in a
// screen's own logical coordinates by its top-left margins and doesn't
// make room for the top bar (exclusive zone -1), so it lands exactly on
// the recorded area.
#include <QObject>
#include <QRect>
#include <QtQml/qqmlregistration.h>

class QWindow;

class RecorderLayer : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    enum LayerKind { Top = 2, Overlay = 3 };
    Q_ENUM(LayerKind)
    enum Keyboard { KeyboardNone = 0, KeyboardExclusive = 1, KeyboardOnDemand = 2 };
    Q_ENUM(Keyboard)

    // Call before the window shows: a layer surface on the screen named
    // `screen`, top-left at `x, y` in that screen's coordinates. Drawing on
    // the screen goes on the Top layer (above windows), the bar and the
    // camera bubble on Overlay, so they stay clickable above the drawing.
    Q_INVOKABLE void setup(QObject *window, const QString &scope, const QString &screen, int x, int y,
                           int layer = Overlay, int keyboard = KeyboardNone);
    Q_INVOKABLE void moveTo(QObject *window, int x, int y);
    // Every frame painted whole with the software renderer (see common/fullframes.h);
    // setup() does it for the surfaces.
    Q_INVOKABLE void paintWhole(QObject *window);
    Q_INVOKABLE void setKeyboard(QObject *window, int keyboard);
    // Only this rectangle takes the pointer; elsewhere clicks go through.
    Q_INVOKABLE void setInputRect(QObject *window, int x, int y, int w, int h);

    // Screens, in global logical coordinates
    Q_INVOKABLE QString screenAt(int x, int y) const;   // the screen name under a point
    Q_INVOKABLE QRect screenRect(const QString &name) const;
};
