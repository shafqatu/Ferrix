#pragma once
// Control Panel › Updates & Recovery: this version of Ferrix, whether the disk
// is encrypted (so whether there's a recovery key), and starting in recovery
// mode once (ferrix-settings-helper recovery, after an administrator's
// password, then a restart). Updates themselves come with Ferrix's update
// system (two copies of Ferrix, so an update can be undone), in a coming
// version; the page says so.
#include <QObject>
#include <QQmlEngine>

class UpdatesInfo : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(UpdatesInfo)
    QML_SINGLETON
    Q_PROPERTY(QString built READ built CONSTANT)          // "2 December 2026"
    Q_PROPERTY(bool encrypted READ encrypted CONSTANT)     // the system disk is (LUKS)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    explicit UpdatesInfo(QObject *parent = nullptr);
    QString built() const;
    bool encrypted() const;
    bool busy() const { return m_busy; }
    QString error() const { return m_error; }

    /** Set up recovery mode for the next start (asks for a password); recoveryReady() then */
    Q_INVOKABLE void prepareRecovery();
    Q_INVOKABLE void restart();

signals:
    void changed();
    void recoveryReady();

private:
    bool m_busy = false;
    QString m_error;
};
