#include "bluez.h"
#include "ancs.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDateTime>
#include <QJsonObject>

using Interfaces = QMap<QString, QVariantMap>;
using Managed = QMap<QDBusObjectPath, Interfaces>;
Q_DECLARE_METATYPE(Interfaces)
Q_DECLARE_METATYPE(Managed)

namespace phone
{
namespace
{
const QString kBluez = QStringLiteral("org.bluez");
const QString kAdvertPath = QStringLiteral("/org/ferrix/phone/advert0");

QDBusConnection sys() { return QDBusConnection::systemBus(); }

bool apple(const QVariantMap &d)
{
    const QString modalias = d.value(QStringLiteral("Modalias")).toString().toLower();
    if (modalias.startsWith(QLatin1String("bluetooth:v004c")) || modalias.startsWith(QLatin1String("usb:v05ac"))) return true;
    return d.value(QStringLiteral("Icon")).toString() == QLatin1String("phone") && d.value(QStringLiteral("Name")).toString().contains(QLatin1String("iPhone"));
}
}

// The LE advertisement: "peripheral", asking for ANCS (so an iPhone offers it)
class Advert : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.bluez.LEAdvertisement1")
    Q_PROPERTY(QString Type READ type)
    Q_PROPERTY(QStringList SolicitUUIDs READ solicit)
    Q_PROPERTY(bool Discoverable READ discoverable)
  public:
    using QObject::QObject;
    QString type() const { return QStringLiteral("peripheral"); }
    QStringList solicit() const { return {QString::fromLatin1(ancs::kService)}; }
    bool discoverable() const { return true; }
  public slots:
    Q_SCRIPTABLE void Release() {}
};

Bluez::Bluez(QObject *parent) : QObject(parent)
{
    qDBusRegisterMetaType<Interfaces>();
    qDBusRegisterMetaType<Managed>();
    m_advert = new Advert(this);
    sys().connect(kBluez, QStringLiteral("/"), QStringLiteral("org.freedesktop.DBus.ObjectManager"), QStringLiteral("InterfacesAdded"), this, SLOT(added(QDBusMessage)));
    sys().connect(kBluez, QStringLiteral("/"), QStringLiteral("org.freedesktop.DBus.ObjectManager"), QStringLiteral("InterfacesRemoved"), this, SLOT(removed(QDBusMessage)));
    sys().connect(kBluez, QString(), QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("PropertiesChanged"), this,
                  SLOT(props(QString, QVariantMap, QStringList, QDBusMessage)));
    // A linked iPhone that isn't connected is asked now and then (it reconnects to us mostly by itself)
    m_retry.setInterval(60 * 1000);
    connect(&m_retry, &QTimer::timeout, this, [this] {
        for (auto it = m_devices.cbegin(); it != m_devices.cend(); ++it) {
            const QString addr = it->value(QStringLiteral("Address")).toString();
            if (!m_phones.contains(addr) || it->value(QStringLiteral("Connected")).toBool() || !it->value(QStringLiteral("Paired")).toBool()) continue;
            sys().asyncCall(QDBusMessage::createMethodCall(kBluez, it.key(), QStringLiteral("org.bluez.Device1"), QStringLiteral("Connect")));
        }
        check();
    });
    m_retry.start();
    load();
}

void Bluez::load()
{
    auto *w = new QDBusPendingCallWatcher(sys().asyncCall(QDBusMessage::createMethodCall(kBluez, QStringLiteral("/"), QStringLiteral("org.freedesktop.DBus.ObjectManager"),
                                                                                         QStringLiteral("GetManagedObjects"))), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusMessage r = w->reply();
        if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty()) return;
        const Managed all = qdbus_cast<Managed>(r.arguments().first());
        for (auto it = all.cbegin(); it != all.cend(); ++it) objectAdded(it.key().path(), it.value());
        check();
    });
}

void Bluez::objectAdded(const QString &path, const Interfaces &ifaces)
{
    if (ifaces.contains(QStringLiteral("org.bluez.Adapter1")) && m_adapter.isEmpty()) {
        m_adapter = path;
        m_adapterName = ifaces.value(QStringLiteral("org.bluez.Adapter1")).value(QStringLiteral("Alias")).toString();
    }
    if (ifaces.contains(QStringLiteral("org.bluez.Device1"))) m_devices.insert(path, ifaces.value(QStringLiteral("org.bluez.Device1")));
    if (ifaces.contains(QStringLiteral("org.bluez.GattService1")))
        m_services.insert(path, ifaces.value(QStringLiteral("org.bluez.GattService1")).value(QStringLiteral("UUID")).toString().toLower());
    if (ifaces.contains(QStringLiteral("org.bluez.GattCharacteristic1")))
        m_chars.insert(path, ifaces.value(QStringLiteral("org.bluez.GattCharacteristic1")).value(QStringLiteral("UUID")).toString().toLower());
}

void Bluez::added(const QDBusMessage &m)
{
    if (m.arguments().size() < 2) return;
    objectAdded(m.arguments().at(0).value<QDBusObjectPath>().path(), qdbus_cast<Interfaces>(m.arguments().at(1)));
    check();
}

void Bluez::removed(const QDBusMessage &m)
{
    if (m.arguments().isEmpty()) return;
    const QString path = m.arguments().at(0).value<QDBusObjectPath>().path();
    const QStringList ifaces = m.arguments().value(1).toStringList();
    if (ifaces.contains(QStringLiteral("org.bluez.Device1"))) m_devices.remove(path);
    if (ifaces.contains(QStringLiteral("org.bluez.GattService1"))) m_services.remove(path);
    if (ifaces.contains(QStringLiteral("org.bluez.GattCharacteristic1"))) { m_chars.remove(path); m_notifyOn.remove(path); }
    if (path == m_adapter) m_adapter.clear();
    check();
}

void Bluez::props(const QString &iface, const QVariantMap &changed, const QStringList &, const QDBusMessage &m)
{
    const QString path = m.path();
    if (iface == QLatin1String("org.bluez.GattCharacteristic1") && changed.contains(QStringLiteral("Value"))) {
        const QString addr = m_notifyOn.value(path);
        if (addr.isEmpty()) return;
        const QString uuid = m_chars.value(path);
        const QByteArray bytes = changed.value(QStringLiteral("Value")).toByteArray();
        if (uuid == QLatin1String(ancs::kNotificationSource)) emit gatt(addr, QStringLiteral("ns"), bytes);
        else if (uuid == QLatin1String(ancs::kDataSource)) emit gatt(addr, QStringLiteral("ds"), bytes);
        return;
    }
    if (iface == QLatin1String("org.bluez.Adapter1") && path == m_adapter && changed.contains(QStringLiteral("Alias"))) {
        m_adapterName = changed.value(QStringLiteral("Alias")).toString();
        emit devicesChanged(devices());
        return;
    }
    if (iface == QLatin1String("org.bluez.Device1") && m_devices.contains(path)) {
        QVariantMap &d = m_devices[path];
        for (auto it = changed.cbegin(); it != changed.cend(); ++it) d.insert(it.key(), it.value());
        check();
    }
}

QString Bluez::deviceOf(const QString &address) const
{
    for (auto it = m_devices.cbegin(); it != m_devices.cend(); ++it)
        if (it->value(QStringLiteral("Address")).toString().compare(address, Qt::CaseInsensitive) == 0) return it.key();
    return {};
}

QJsonArray Bluez::devices() const
{
    QJsonArray out;
    for (auto it = m_devices.cbegin(); it != m_devices.cend(); ++it) {
        if (!it->value(QStringLiteral("Paired")).toBool() && !apple(*it)) continue;
        out.append(QJsonObject{{"address", it->value(QStringLiteral("Address")).toString()},
                               {"name", it->value(QStringLiteral("Alias"), it->value(QStringLiteral("Name"))).toString()},
                               {"paired", it->value(QStringLiteral("Paired")).toBool()}, {"connected", it->value(QStringLiteral("Connected")).toBool()},
                               {"apple", apple(*it)}});
    }
    return out;
}

// After any change: ANCS for each linked, connected iPhone whose services are known
void Bluez::check()
{
    static QJsonArray last;
    const QJsonArray now = devices();
    if (now != last) { last = now; emit devicesChanged(now); }
    for (auto it = m_devices.cbegin(); it != m_devices.cend(); ++it) {
        const QString addr = it->value(QStringLiteral("Address")).toString().toUpper();
        if (!m_phones.contains(addr)) continue;
        const bool connected = it->value(QStringLiteral("Connected")).toBool();
        if (connected != m_reach.contains(addr)) {
            if (connected) m_reach.insert(addr); else m_reach.remove(addr);
            emit reach(addr, connected);
        }
        if (!connected || !it->value(QStringLiteral("ServicesResolved")).toBool()) {
            if (m_ancsReady.remove(addr)) emit ancs(addr, false);
            continue;
        }
        if (m_ancsReady.contains(addr)) continue;
        // The ANCS service under this device, and its three characteristics
        QString ns, ds, cp;
        for (auto s = m_services.cbegin(); s != m_services.cend(); ++s) {
            if (!s.key().startsWith(it.key() + u'/') || s.value() != QLatin1String(ancs::kService)) continue;
            for (auto c = m_chars.cbegin(); c != m_chars.cend(); ++c) {
                if (!c.key().startsWith(s.key() + u'/')) continue;
                if (c.value() == QLatin1String(ancs::kNotificationSource)) ns = c.key();
                else if (c.value() == QLatin1String(ancs::kDataSource)) ds = c.key();
                else if (c.value() == QLatin1String(ancs::kControlPoint)) cp = c.key();
            }
        }
        if (ns.isEmpty() || ds.isEmpty() || cp.isEmpty()) continue;   // "Share System Notifications" is off on the iPhone
        m_ancsReady.insert(addr);
        // The Data Source first, then the Notification Source (Apple's order)
        for (const QString &c : {ds, ns}) {
            m_notifyOn.insert(c, addr);
            sys().asyncCall(QDBusMessage::createMethodCall(kBluez, c, QStringLiteral("org.bluez.GattCharacteristic1"), QStringLiteral("StartNotify")));
        }
        emit ancs(addr, true);
    }
}

void Bluez::setPhones(const QJsonArray &list)
{
    QSet<QString> now;
    bool wantAncs = false;
    for (const QJsonValue &v : list) {
        now.insert(v.toObject().value(QLatin1String("address")).toString().toUpper());
        wantAncs = wantAncs || v.toObject().value(QLatin1String("notifications")).toBool();
    }
    for (const QString &gone : m_phones - now) { m_ancsReady.remove(gone); m_reach.remove(gone); }
    m_phones = now;
    advertise(wantAncs || QDateTime::currentMSecsSinceEpoch() < m_visibleUntil);
    check();
}

void Bluez::setVisible(int seconds)
{
    if (m_adapter.isEmpty()) return;
    seconds = qBound(30, seconds, 300);
    m_visibleUntil = QDateTime::currentMSecsSinceEpoch() + seconds * 1000LL;
    auto set = [this](const QString &prop, const QVariant &v) {
        QDBusMessage m = QDBusMessage::createMethodCall(kBluez, m_adapter, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Set"));
        m.setArguments({QStringLiteral("org.bluez.Adapter1"), prop, QVariant::fromValue(QDBusVariant(v))});
        sys().asyncCall(m);
    };
    set(QStringLiteral("Powered"), true);
    set(QStringLiteral("DiscoverableTimeout"), uint(seconds));
    set(QStringLiteral("Discoverable"), true);
    advertise(true);
    QTimer::singleShot(seconds * 1000 + 500, this, [this] { advertise(!m_phones.isEmpty()); });
}

void Bluez::advertise(bool on)
{
    if (m_adapter.isEmpty() || on == m_advertised) return;
    m_advertised = on;
    if (on) {
        sys().registerObject(kAdvertPath, m_advert, QDBusConnection::ExportAllProperties | QDBusConnection::ExportScriptableSlots);
        QDBusMessage m = QDBusMessage::createMethodCall(kBluez, m_adapter, QStringLiteral("org.bluez.LEAdvertisingManager1"), QStringLiteral("RegisterAdvertisement"));
        m.setArguments({QVariant::fromValue(QDBusObjectPath(kAdvertPath)), QVariantMap()});
        sys().asyncCall(m);
    } else {
        QDBusMessage m = QDBusMessage::createMethodCall(kBluez, m_adapter, QStringLiteral("org.bluez.LEAdvertisingManager1"), QStringLiteral("UnregisterAdvertisement"));
        m.setArguments({QVariant::fromValue(QDBusObjectPath(kAdvertPath))});
        sys().asyncCall(m);
        sys().unregisterObject(kAdvertPath);
    }
}

void Bluez::forget(const QString &address)
{
    const QString dev = deviceOf(address);
    if (dev.isEmpty() || m_adapter.isEmpty()) return;
    QDBusMessage m = QDBusMessage::createMethodCall(kBluez, m_adapter, QStringLiteral("org.bluez.Adapter1"), QStringLiteral("RemoveDevice"));
    m.setArguments({QVariant::fromValue(QDBusObjectPath(dev))});
    sys().asyncCall(m);
}

void Bluez::write(const QString &address, const QByteArray &bytes)
{
    if (!m_phones.contains(address.toUpper()) || !m_ancsReady.contains(address.toUpper()) || bytes.isEmpty() || bytes.size() > 512) return;
    const QString dev = deviceOf(address);
    for (auto c = m_chars.cbegin(); c != m_chars.cend(); ++c) {
        if (!c.key().startsWith(dev + u'/') || c.value() != QLatin1String(ancs::kControlPoint)) continue;
        QDBusMessage m = QDBusMessage::createMethodCall(kBluez, c.key(), QStringLiteral("org.bluez.GattCharacteristic1"), QStringLiteral("WriteValue"));
        m.setArguments({bytes, QVariantMap{{QStringLiteral("type"), QStringLiteral("request")}}});
        sys().asyncCall(m);
        return;
    }
}
}

#include "bluez.moc"
