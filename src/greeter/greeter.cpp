#include "greeter.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QRegularExpression>
#include <QUrl>
#include <QProcess>
#include <QDebug>
#include <pwd.h>

static QString clockFormat(const QLocale &loc)
{
    // The locale's short time, without seconds and without a leading zero on the hour.
    QString f = loc.timeFormat(QLocale::ShortFormat);
    f.remove(QRegularExpression(":?s+"));
    f.replace("HH", "H").replace("hh", "h");
    return f.trimmed();
}

static QString readFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    return QString::fromUtf8(f.readAll()).trimmed();
}

Greeter::Greeter(QObject *parent) : QObject(parent)
{
    loadUsers();
    connect(&m_socket, &QLocalSocket::readyRead, this, &Greeter::readIncoming);
    connect(&m_socket, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError) {
        setState("error", "Can't reach the login service (" + m_socket.errorString() + ")");
    });
    const QString sock = qEnvironmentVariable("GREETD_SOCK");
    if (sock.isEmpty()) setState("error", "GREETD_SOCK is not set: this program is started by greetd");
    else m_socket.connectToServer(sock);

    tick();
    m_clock.setInterval(1000);
    connect(&m_clock, &QTimer::timeout, this, &Greeter::tick);
    m_clock.start();
    refreshFacts();
    m_facts.setInterval(5000);
    connect(&m_facts, &QTimer::timeout, this, &Greeter::refreshFacts);
    m_facts.start();
}

void Greeter::loadUsers()
{
    // People with a home folder and a real shell. Never root.
    setpwent();
    while (const passwd *pw = getpwent()) {
        if (pw->pw_uid < 1000 || pw->pw_uid >= 60000) continue;
        const QString shell = QString::fromLocal8Bit(pw->pw_shell);
        if (shell.endsWith("nologin") || shell.endsWith("/false")) continue;
        const QString dir = QString::fromLocal8Bit(pw->pw_dir);
        if (!dir.startsWith("/home/") && dir != "/root") continue;
        const QString name = QString::fromLocal8Bit(pw->pw_name);
        QString full = QString::fromLocal8Bit(pw->pw_gecos).section(',', 0, 0).trimmed();
        if (full.isEmpty()) full = name;
        // Their picture (Control Panel › Users), round already
        const QString picture = QStringLiteral("/var/lib/ferrix/users/%1.png").arg(name);
        m_users << QVariantMap{{"name", name}, {"fullName", full},
                               {"picture", QFileInfo::exists(picture) ? QUrl::fromLocalFile(picture).toString() : QString()}};
    }
    endpwent();
}

// greetd framing: a native-endian 32-bit length, then JSON.
void Greeter::send(const QJsonObject &msg)
{
    const QByteArray body = QJsonDocument(msg).toJson(QJsonDocument::Compact);
    const quint32 len = quint32(body.size());
    QByteArray frame(reinterpret_cast<const char *>(&len), 4);
    frame += body;
    m_socket.write(frame);
    m_socket.flush();
}

void Greeter::readIncoming()
{
    m_buffer += m_socket.readAll();
    while (m_buffer.size() >= 4) {
        quint32 len;
        memcpy(&len, m_buffer.constData(), 4);
        if (quint64(m_buffer.size()) < 4 + quint64(len)) return;
        const QJsonObject reply = QJsonDocument::fromJson(m_buffer.mid(4, int(len))).object();
        m_buffer.remove(0, 4 + int(len));
        handle(reply);
    }
}

void Greeter::setState(const QString &s, const QString &m, const QString &p)
{
    m_state = s; m_message = m; m_prompt = p;
    emit stateChanged();
}

void Greeter::login(const QString &user, const QString &secret)
{
    if (m_state == "busy") return;
    m_user = user; m_secret = secret;
    setState("busy");
    m_sessionCreated = true;
    send({{"type", "create_session"}, {"username", user}});
}

void Greeter::answer(const QString &response)
{
    setState("busy");
    send({{"type", "post_auth_message_response"}, {"response", response}});
}

void Greeter::cancel()
{
    if (m_sessionCreated) send({{"type", "cancel_session"}});
    m_sessionCreated = false;
    m_secret.clear();
    setState("idle");
}

void Greeter::handle(const QJsonObject &r)
{
    const QString type = r.value("type").toString();
    if (type == "auth_message") {
        const QString kind = r.value("auth_message_type").toString();
        const QString text = r.value("auth_message").toString();
        if (kind == "secret") {
            // The password prompt. Answer with what the person typed, once.
            if (!m_secret.isEmpty()) { const QString s = m_secret; m_secret.clear(); answer(s); }
            else setState("prompt", {}, text);
        } else if (kind == "visible") {
            setState("prompt", {}, text);
        } else if (kind == "info") {
            setState("busy", text);
            send({{"type", "post_auth_message_response"}});
        } else {   // error from PAM, e.g. "Password expired"
            setState("busy", text);
            send({{"type", "post_auth_message_response"}});
        }
    } else if (type == "success") {
        if (m_state == "starting") {
            emit sessionStarted();
            QCoreApplication::exit(0);   // greetd starts the session once the greeter quits
            return;
        }
        // Authenticated: start the Ferrix session.
        setState("starting", "Welcome, " + m_user);
        send({{"type", "start_session"}, {"cmd", QJsonArray{"ferrix-session"}},
              {"env", QJsonArray{"XDG_SESSION_TYPE=wayland", "XDG_CURRENT_DESKTOP=Ferrix", "XDG_SESSION_DESKTOP=ferrix"}}});
    } else if (type == "error") {
        const QString kind = r.value("error_type").toString();
        const QString desc = r.value("description").toString();
        m_secret.clear();
        if (m_sessionCreated) { send({{"type", "cancel_session"}}); m_sessionCreated = false; }
        setState("error", kind == "auth_error" ? "That password isn't right. Try again." : desc);
    }
}

void Greeter::restart() { QProcess::startDetached("systemctl", {"reboot"}); }
void Greeter::shutDown() { QProcess::startDetached("systemctl", {"poweroff"}); }

void Greeter::tick()
{
    const QDateTime now = QDateTime::currentDateTime();
    const QLocale loc = QLocale::system();
    const QString t = loc.toString(now.time(), clockFormat(loc));
    const QString d = loc.toString(now.date(), "dddd, d MMMM");
    if (t != m_timeText || d != m_dateText) { m_timeText = t; m_dateText = d; emit clockChanged(); }
}

void Greeter::refreshFacts()
{
    QVariantMap net{{"up", false}, {"type", "none"}};
    const QDir ifs("/sys/class/net");
    for (const QString &name : ifs.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (name == "lo") continue;
        if (readFile(ifs.filePath(name + "/operstate")) == "up") {
            net["up"] = true; net["type"] = QFileInfo::exists(ifs.filePath(name + "/wireless")) ? "wifi" : "wired"; break;
        }
    }
    QVariantMap bat{{"present", false}};
    const QDir ps("/sys/class/power_supply");
    for (const QString &name : ps.entryList({"BAT*"}, QDir::Dirs | QDir::NoDotAndDotDot)) {
        bat["present"] = true; bat["percent"] = readFile(ps.filePath(name + "/capacity")).toInt();
        const QString st = readFile(ps.filePath(name + "/status")); bat["charging"] = (st == "Charging" || st == "Full"); break;
    }
    if (net != m_network || bat != m_battery) { m_network = net; m_battery = bat; emit factsChanged(); }
}

QString Greeter::keyboardLayout() const
{
    for (const QString &line : readFile("/etc/ferrix/wayfire.ini").split('\n'))
        if (line.trimmed().startsWith("xkb_layout")) return line.section('=', 1).trimmed().section(',', 0, 0).toUpper();
    return "US";
}
QString Greeter::version() const
{
    for (const QString &line : readFile("/usr/lib/os-release").split('\n'))
        if (line.startsWith("PRETTY_NAME=")) return line.mid(12).remove('"');
    return "Ferrix";
}
bool Greeter::developmentBuild() const { return QFileInfo::exists("/home/dev"); }
