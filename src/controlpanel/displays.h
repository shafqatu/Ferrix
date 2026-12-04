#pragma once
// Control Panel › Displays: the screens Wayfire drives, read and changed with
// wlr-randr (the wlr-output-management protocol). What is chosen is kept in
// ~/.config/ferrix/displays.json (see common/screens.h), which the shell
// applies at login and when a screen is plugged in. Sizes are kept at once;
// a new resolution, refresh rate or rotation is tried first and kept only
// after "Keep" (it goes back by itself otherwise, see DisplaysPage.qml).
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>
#include <QVariantMap>

class DisplayConfig : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Displays)
    QML_SINGLETON
    Q_PROPERTY(QVariantList outputs READ outputs NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    // The screen with the top bar and the dock (its port name)
    Q_PROPERTY(QString mainScreen READ mainScreen NOTIFY changed)
    // The other screens show the main screen's picture
    Q_PROPERTY(bool mirror READ mirror NOTIFY changed)
    // A change waiting for Keep: {name, what: "resolution"|"refresh"|"rotation", from, to, label}, or {}
    Q_PROPERTY(QVariantMap pending READ pending NOTIFY pendingChanged)
    // Night light: {on, mode: "sun"|"hours", from, to, temperature, known, city, rise, set}
    Q_PROPERTY(QVariantMap night READ night NOTIFY nightChanged)

  public:
    explicit DisplayConfig(QObject *parent = nullptr);
    ~DisplayConfig() override;
    QVariantList outputs() const { return m_outputs; }
    bool available() const { return m_available; }
    QString error() const { return m_error; }
    QString mainScreen() const { return m_main; }
    bool mirror() const { return m_mirror; }
    QVariantMap pending() const { return m_pending; }
    QVariantMap night() const { return m_night; }

    Q_INVOKABLE void refresh();
    /** How big things look (1 = 100%); kept at once. "" or why not. */
    Q_INVOKABLE QString setScale(const QString &name, double scale);
    /** Try a resolution or refresh rate ("WIDTHxHEIGHT@HZ"); Keep or Go back follows. */
    Q_INVOKABLE QString tryMode(const QString &name, const QString &mode);
    /** Try a rotation: normal, 90, 180 or 270. */
    Q_INVOKABLE QString tryTransform(const QString &name, const QString &transform);
    Q_INVOKABLE void keep();
    Q_INVOKABLE void revert();
    /** A screen dragged to (x, y) in the layout's points: put beside the others, snapped. */
    Q_INVOKABLE QString place(const QString &name, int x, int y);
    Q_INVOKABLE void setMain(const QString &name);
    Q_INVOKABLE void setMirror(bool on);
    Q_INVOKABLE void reloadNight();
    Q_INVOKABLE void setNight(const QString &mode, const QString &from, const QString &to, int temperature);

  signals:
    void changed();
    void pendingChanged();
    void nightChanged();

  private:
    QVariantMap find(const QString &name) const;
    QString run(const QStringList &args);
    /** Positions after one screen's size changed: neighbours keep touching it. */
    QStringList neighbours(const QString &name, int newW, int newH) const;
    void savePlaces();
    void shell(const QString &method, const QVariantList &args = {});
    QVariantList m_outputs;
    bool m_available = false, m_mirror = false;
    QString m_error, m_main;
    QVariantMap m_pending, m_night;
};
