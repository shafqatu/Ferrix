#include "wifiagent.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QQmlEngine>
#include <QTimer>

namespace {
WifiAgent *s_instance = nullptr;
const QString kIwd = QStringLiteral("net.connman.iwd");
const QString kPath = QStringLiteral("/org/ferrix/Shell/WifiAgent");
}

WifiAgent::WifiAgent(QObject *parent) : QObject(parent)
{
    s_instance = this;
    QDBusConnection bus = QDBusConnection::systemBus();
    bus.registerObject(kPath, this, QDBusConnection::ExportAllSlots);
    // iwd may start after the shell, or restart: register again each time
    auto *watcher = new QDBusServiceWatcher(kIwd, bus, QDBusServiceWatcher::WatchForRegistration, this);
    connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, &WifiAgent::iwdAppeared);
    if (bus.interface()->isServiceRegistered(kIwd).value()) iwdAppeared();
}

WifiAgent *WifiAgent::instance() { return s_instance; }

WifiAgent *WifiAgent::create(QQmlEngine *, QJSEngine *)
{
    if (!s_instance) new WifiAgent;
    QQmlEngine::setObjectOwnership(s_instance, QQmlEngine::CppOwnership);
    return s_instance;
}

void WifiAgent::iwdAppeared()
{
    QDBusMessage m = QDBusMessage::createMethodCall(kIwd, QStringLiteral("/net/connman/iwd"), QStringLiteral("net.connman.iwd.AgentManager"), QStringLiteral("RegisterAgent"));
    m << QVariant::fromValue(QDBusObjectPath(kPath));
    QDBusConnection::systemBus().asyncCall(m);
}

void WifiAgent::ask(const QDBusObjectPath &network, const QString &kind, const QString &user)
{
    // One question at a time: a second one while the first is open is refused
    if (m_waiting) {
        sendErrorReply(QStringLiteral("net.connman.iwd.Agent.Error.Canceled"), QStringLiteral("Another question is open"));
        return;
    }
    QDBusInterface net(kIwd, network.path(), QStringLiteral("net.connman.iwd.Network"), QDBusConnection::systemBus());
    const QString name = net.property("Name").toString();
    const QString type = net.property("Type").toString();
    setDelayedReply(true);
    m_pending = message();
    m_waiting = true;
    m_request = {{"kind", kind}, {"name", name}, {"type", type}, {"user", user}, {"path", network.path()}};
    emit requestChanged();
}

QString WifiAgent::RequestPassphrase(const QDBusObjectPath &network) { ask(network, QStringLiteral("passphrase")); return {}; }
QString WifiAgent::RequestPrivateKeyPassphrase(const QDBusObjectPath &network) { ask(network, QStringLiteral("keypass")); return {}; }
QString WifiAgent::RequestUserNameAndPassword(const QDBusObjectPath &network) { ask(network, QStringLiteral("userpass")); return {}; }
QString WifiAgent::RequestUserPassword(const QDBusObjectPath &network, const QString &user) { ask(network, QStringLiteral("password"), user); return {}; }

void WifiAgent::finishWith(const QDBusMessage &reply)
{
    QDBusConnection::systemBus().send(reply);
    m_waiting = false;
    m_pending = {};
    m_request.clear();
    emit requestChanged();
}

void WifiAgent::answer(const QString &secret, const QString &user, bool autoJoin)
{
    if (!m_waiting) return;
    const QString kind = m_request.value(QStringLiteral("kind")).toString();
    const QString name = m_request.value(QStringLiteral("name")).toString();
    QDBusMessage reply = m_pending.createReply();
    if (kind == QLatin1String("userpass")) reply << user << secret;
    else reply << secret;
    finishWith(reply);
    // "Join by itself next time" off: once iwd has saved the network, tell it
    if (!autoJoin) {
        QTimer::singleShot(8000, this, [name] {
            // Known networks live at /net/connman/iwd/<hex of the name>_<type>
            QString hex;
            for (char c : name.toUtf8()) hex += QStringLiteral("%1").arg(uchar(c), 2, 16, QLatin1Char('0'));
            for (const char *type : {"psk", "open", "8021x"}) {
                QDBusMessage m = QDBusMessage::createMethodCall(kIwd, QStringLiteral("/net/connman/iwd/%1_%2").arg(hex, QLatin1String(type)),
                                                                QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Set"));
                m << QStringLiteral("net.connman.iwd.KnownNetwork") << QStringLiteral("AutoConnect") << QVariant::fromValue(QDBusVariant(false));
                QDBusConnection::systemBus().asyncCall(m);
            }
        });
    }
}

void WifiAgent::cancel()
{
    if (!m_waiting) return;
    finishWith(m_pending.createErrorReply(QStringLiteral("net.connman.iwd.Agent.Error.Canceled"), QStringLiteral("Cancelled by the person")));
}

void WifiAgent::Cancel(const QString &)
{
    // iwd gave up (timed out, or the join was stopped)
    m_waiting = false;
    m_pending = {};
    m_request.clear();
    emit requestChanged();
}

void WifiAgent::Release()
{
    Cancel({});
}
