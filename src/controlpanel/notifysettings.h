#pragma once
// Control Panel › Notifications: what the desktop's notification server (the
// shell) holds — Do Not Disturb, its schedule, and each app's notifications —
// asked over the shell's D-Bus face, so the shell stays their one owner.
#include <QFileSystemWatcher>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class NotifySettings : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(NotifySettings)
    QML_SINGLETON
    Q_PROPERTY(bool available READ available NOTIFY changed)          // the shell is running
    Q_PROPERTY(bool doNotDisturb READ doNotDisturb NOTIFY changed)
    Q_PROPERTY(QString quietReason READ quietReason NOTIFY changed)    // "", hand, schedule, sharing, fullscreen
    // {schedule, from, to, whileSharing, whileFullscreen, keepDays}
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY changed)
    // [{key, name, appId, icon, mode, week: [7], total, last}]
    Q_PROPERTY(QVariantList apps READ apps NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    explicit NotifySettings(QObject *parent = nullptr);
    bool available() const { return m_available; }
    bool doNotDisturb() const { return m_dnd; }
    QString quietReason() const { return m_quietReason; }
    QVariantMap settings() const { return m_settings; }
    QVariantList apps() const { return m_apps; }
    QString error() const { return m_error; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void set(const QString &key, const QVariant &value);
    Q_INVOKABLE void setAppMode(const QString &appKey, const QString &mode);
    Q_INVOKABLE void clearList();

signals:
    void changed();

private:
    QString call(const QString &method, const QVariantList &args);
    bool m_available = false, m_dnd = false;
    QString m_quietReason, m_error;
    QVariantMap m_settings;
    QVariantList m_apps;
    QFileSystemWatcher m_watcher;
    QTimer m_soon;
};
