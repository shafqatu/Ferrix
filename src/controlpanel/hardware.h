#pragma once
// Control Panel › Hardware and › Drivers: every part of this computer from
// /sys and /proc, named with the pci.ids and usb.ids lists, with the driver
// each one uses and whether that driver is free. Read on a worker thread.
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

class HardwareInfo : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Hardware)
    QML_SINGLETON
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    Q_PROPERTY(QVariantList summary READ summary NOTIFY changed)       // [{ label, value, sub }]
    Q_PROPERTY(QVariantList groups READ groups NOTIFY changed)         // [{ label, key, rows: [{ name, detail, driver, kind, action }] }]
    // The numbers behind the summary, for the page's picture:
    // { machine, cpuModel, cores, threads, arch, memTotal, memUsed, storageTotal, gpus, encrypted, secureBoot, tpm, efi }
    Q_PROPERTY(QVariantMap facts READ facts NOTIFY changed)
    Q_PROPERTY(QVariantList recommended READ recommended NOTIFY changed)
    Q_PROPERTY(QVariantList driversInUse READ driversInUse NOTIFY changed)  // [{ module, device, licence, free }]
    Q_PROPERTY(QString report READ report NOTIFY changed)

  public:
    explicit HardwareInfo(QObject *parent = nullptr);
    bool ready() const { return m_ready; }
    QVariantList summary() const { return m_data.value("summary").toList(); }
    QVariantList groups() const { return m_data.value("groups").toList(); }
    QVariantMap facts() const { return m_data.value("facts").toMap(); }
    QVariantList recommended() const { return m_data.value("recommended").toList(); }
    QVariantList driversInUse() const { return m_data.value("drivers").toList(); }
    QString report() const { return m_data.value("report").toString(); }
    Q_INVOKABLE void refresh();

    static QVariantMap collect();   // the worker's job

  signals:
    void changed();

  private:
    QVariantMap m_data;
    bool m_ready = false;
    bool m_running = false;
};
