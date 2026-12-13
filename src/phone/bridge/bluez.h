#pragma once
// The bridge's Bluetooth side (BlueZ 5.82 on the system bus) for iPhones:
//   - the list of paired devices (Apple's marked) for the engine;
//   - "visible for two minutes" while an iPhone is being linked, and an LE
//     advertisement asking for Apple's notification service (ANCS's
//     solicitation UUID), so the iPhone offers "Share System Notifications";
//   - ANCS over BlueZ's GATT client API: notifications on the Notification
//     Source and Data Source go to the engine as bytes, the engine's
//     questions go to the Control Point. Nothing here reads them;
//   - the adapter itself: is there one, is it on, can others see it now.
// Pairing itself is the shell's Bluetooth card (src/shell/btagent.cpp).
#include <QByteArray>
#include <QDBusMessage>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantMap>

namespace phone
{
class Advert;

class Bluez : public QObject
{
    Q_OBJECT
  public:
    explicit Bluez(QObject *parent = nullptr);
    /** The linked iPhones: [{address, texts, notifications, names}] */
    void setPhones(const QJsonArray &list);
    void setVisible(int seconds);
    void forget(const QString &address);
    /** To ANCS's Control Point; only for a linked iPhone */
    void write(const QString &address, const QByteArray &bytes);
    QJsonArray devices() const;
    bool linked(const QString &address) const { return m_phones.contains(address); }
    /**
     * This computer's Bluetooth adapter: {} until BlueZ has been asked, then
     * {present:false}, or {present:true, name (what others see it as), on,
     * visible (others can find it now), notes (false: it can't have Secure
     * Connections, so no notifications from an iPhone)}. BlueZ doesn't say
     * whether an adapter has Secure Connections; notes is only false where its
     * age or its missing Bluetooth LE rules them out.
     */
    QJsonObject adapter() const;

  signals:
    /** devices() or adapter() changed */
    void changed();
    void gatt(const QString &address, const QString &ch, const QByteArray &bytes);
    void ancs(const QString &address, bool ready);
    /** A linked iPhone connected (or not) over Bluetooth: MAP can start */
    void reach(const QString &address, bool connected);

  private slots:
    void added(const QDBusMessage &m);
    void removed(const QDBusMessage &m);
    void props(const QString &iface, const QVariantMap &changed, const QStringList &invalidated, const QDBusMessage &m);

  private:
    void load();
    void lost();
    void objectAdded(const QString &path, const QMap<QString, QVariantMap> &ifaces);
    void check();
    void advertise(bool on);
    QString deviceOf(const QString &address) const;

    QString m_adapter;                       // the one used: the first
    QMap<QString, QVariantMap> m_adapters;   // path → Adapter1 properties
    bool m_known = false;                    // BlueZ answered, or isn't running
    QJsonArray m_told;                       // devices and adapter as last told (changed)
    QHash<QString, QVariantMap> m_devices;   // path → Device1 properties
    QHash<QString, QString> m_chars;         // characteristic path → UUID
    QHash<QString, QString> m_services;      // service path → UUID
    QSet<QString> m_phones;                  // linked iPhones' addresses
    QSet<QString> m_ancsReady;               // addresses
    QHash<QString, QString> m_notifyOn;      // characteristic path → address (notifications started)
    QSet<QString> m_reach;
    Advert *m_advert = nullptr;
    bool m_advertised = false;
    qint64 m_visibleUntil = 0;
    QTimer m_retry;
};
}
