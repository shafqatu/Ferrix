#pragma once
// Control Panel › Power & Battery. The battery's facts come from the battery
// itself (/sys/class/power_supply); power modes, the 80% charge limit, the lid
// and the power button go through ferrix-power-helper (root, through pkexec;
// no password for the person at the computer); when the screen goes off and
// the computer sleeps is each person's own, kept by the shell (session.json).
// FERRIX_POWER_TEST_ROOT, in development only, reads /sys from another folder
// so the laptop parts can be seen in a virtual machine.
#include <QFileSystemWatcher>
#include <QJsonObject>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantMap>

class PowerSettings : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Power)
    QML_SINGLETON
    // {present, percent, state (charging|discharging|full|not-charging), time, health, cycles, limitSupported, limitOn}
    Q_PROPERTY(QVariantMap battery READ battery NOTIFY changed)
    // Modes this computer offers ([] if none): power-saver, balanced, performance
    Q_PROPERTY(QStringList modes READ modes NOTIFY changed)
    Q_PROPERTY(QString mode READ mode NOTIFY changed)
    Q_PROPERTY(bool hasLid READ hasLid CONSTANT)
    Q_PROPERTY(QString lid READ lid NOTIFY changed)                   // sleep | lock | nothing
    Q_PROPERTY(QString powerButton READ powerButton NOTIFY changed)   // menu | sleep | shutdown
    // Seconds (0 = never): screenOffBattery, screenOffAC, sleepBattery, sleepAC
    Q_PROPERTY(QVariantMap idle READ idle NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // The page is open: the battery is read again every 10 s
    Q_PROPERTY(bool watching READ watching WRITE setWatching NOTIFY watchingChanged)

public:
    explicit PowerSettings(QObject *parent = nullptr);

    QVariantMap battery() const { return m_battery; }
    QStringList modes() const { return m_modes; }
    QString mode() const { return m_mode; }
    bool hasLid() const { return m_hasLid; }
    QString lid() const { return m_lid; }
    QString powerButton() const { return m_powerButton; }
    QVariantMap idle() const;
    QString error() const { return m_error; }
    bool busy() const { return m_busy; }
    bool watching() const { return m_tick.isActive(); }
    void setWatching(bool on);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setMode(const QString &mode);
    Q_INVOKABLE void setChargeLimit(bool on);
    Q_INVOKABLE void setLid(const QString &what);
    Q_INVOKABLE void setPowerButton(const QString &what);
    Q_INVOKABLE void setIdle(const QString &key, int seconds);

signals:
    void changed();
    void watchingChanged();

private:
    QString sys(const QString &path) const;
    void readBattery();
    void batteryTick();
    void readModes();
    void readButtons();
    void helper(const QStringList &args);

    QVariantMap m_battery;
    QStringList m_modes;
    QString m_mode, m_lid = QStringLiteral("sleep"), m_powerButton = QStringLiteral("menu"), m_error;
    QJsonObject m_idle;
    bool m_hasLid = false, m_busy = false;
    QTimer m_tick;
};
