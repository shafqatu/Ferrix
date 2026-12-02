#pragma once
// Control Panel › Displays: the screens Wayfire drives, read and changed
// with wlr-randr (the wlr-output-management protocol). What is chosen is
// kept in ~/.config/ferrix/displays.json, which the shell applies at login.
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

class DisplayConfig : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Displays)
    QML_SINGLETON
    Q_PROPERTY(QVariantList outputs READ outputs NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

  public:
    explicit DisplayConfig(QObject *parent = nullptr);
    QVariantList outputs() const { return m_outputs; }
    bool available() const { return m_available; }
    QString error() const { return m_error; }

    Q_INVOKABLE void refresh();
    /** Change one screen; "" or why not. mode: "WIDTHxHEIGHT@HZ", or "" to keep it. */
    Q_INVOKABLE QString apply(const QString &name, const QString &mode, double scale, int x, int y);

  signals:
    void changed();

  private:
    void remember(const QString &name, const QVariantMap &settings);
    QVariantList m_outputs;
    bool m_available = false;
    QString m_error;
};
