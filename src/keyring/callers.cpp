#include "callers.h"

#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

#include <cerrno>
#include <csignal>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <unistd.h>

#ifndef SO_PEERPIDFD
#define SO_PEERPIDFD 77   // Linux 6.5; older C headers lack the name
#endif

namespace keyring
{
namespace
{
// The first word of an Exec= line, without quotes or "env VAR=value".
QString programOf(const QString &exec)
{
    QStringList words;
    QString w;
    bool quoted = false;
    for (QChar c : exec) {
        if (c == '"') { quoted = !quoted; continue; }
        if (c.isSpace() && !quoted) {
            if (!w.isEmpty()) words.append(w);
            w.clear();
            continue;
        }
        w += c;
    }
    if (!w.isEmpty()) words.append(w);
    int i = 0;
    if (!words.isEmpty() && QFileInfo(words.first()).fileName() == "env") {
        ++i;
        while (i < words.size() && (words.at(i).contains('=') || words.at(i).startsWith('-'))) ++i;
    }
    return i < words.size() ? words.at(i) : QString();
}

bool processAlive(int pidfd)
{
#ifdef SYS_pidfd_send_signal
    return ::syscall(SYS_pidfd_send_signal, pidfd, 0, nullptr, 0) == 0;
#else
    Q_UNUSED(pidfd);
    return true;
#endif
}
}

QString CallerResolver::exeOf(uint pid)
{
    if (pid == 0) return {};
    QString exe = QFile::symLinkTarget(QStringLiteral("/proc/%1/exe").arg(pid));
    // A program updated while it runs shows " (deleted)"; the path is still its own.
    if (exe.endsWith(QLatin1String(" (deleted)"))) exe.chop(10);
    return exe;
}

uint CallerResolver::parentOf(uint pid)
{
    QFile f(QStringLiteral("/proc/%1/stat").arg(pid));
    if (!f.open(QIODevice::ReadOnly)) return 0;
    const QByteArray s = f.read(4096);
    // "pid (comm) state ppid …": the name may contain spaces and ")".
    const int close = s.lastIndexOf(')');
    const QList<QByteArray> fields = s.mid(close + 2).split(' ');
    return fields.size() > 1 ? fields.at(1).toUInt() : 0;
}

void CallerResolver::scan()
{
    // Read the .desktop files again at most once a minute (apps get installed).
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (m_scanned && now - m_scanned < 60) return;
    m_scanned = now;
    m_names.clear();
    QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    dirs << "/var/lib/flatpak/exports/share/applications";
    for (const QString &dir : std::as_const(dirs)) {
        const QDir d(dir);
        for (const QString &name : d.entryList({"*.desktop"}, QDir::Files)) {
            QFile f(d.filePath(name));
            if (!f.open(QIODevice::ReadOnly)) continue;
            QString appName, exec, tryExec;
            bool inEntry = false;
            while (!f.atEnd()) {
                const QString line = QString::fromUtf8(f.readLine(4096)).trimmed();
                if (line.startsWith('[')) { inEntry = line == "[Desktop Entry]"; continue; }
                if (!inEntry) continue;
                if (line.startsWith("Name=") && appName.isEmpty()) appName = line.mid(5);
                else if (line.startsWith("Exec=") && exec.isEmpty()) exec = line.mid(5);
                else if (line.startsWith("TryExec=") && tryExec.isEmpty()) tryExec = line.mid(8);
            }
            for (const QString &prog : {programOf(exec), tryExec}) {
                if (prog.isEmpty() || appName.isEmpty()) continue;
                const QString path = prog.startsWith('/') ? prog : QStandardPaths::findExecutable(prog);
                const QString canonical = QFileInfo(path).canonicalFilePath();
                if (!canonical.isEmpty() && !m_names.contains(canonical)) m_names.insert(canonical, appName);
            }
        }
    }
}

QString CallerResolver::appName(const QString &exe)
{
    if (exe.isEmpty()) return {};
    scan();
    return m_names.value(exe);
}

Caller CallerResolver::resolve(const QString &busName)
{
    Caller c;
    c.busName = busName;
    if (busName.isEmpty() || !m_bus.isConnected()) return c;
    // A pidfd (dbus-daemon 1.15+, dbus-broker) pins the process, so a PID
    // reused by another program after the caller exited can't be mistaken for it.
    QDBusMessage m = QDBusMessage::createMethodCall("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                                                    "GetConnectionCredentials");
    m.setArguments({busName});
    const QDBusMessage reply = m_bus.call(m, QDBus::Block, 2000);
    int pidfd = -1;
    QDBusUnixFileDescriptor fdHolder;
    if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
        const QVariantMap creds = qdbus_cast<QVariantMap>(reply.arguments().constFirst());
        c.pid = creds.value("ProcessID").toUInt();
        if (creds.contains("ProcessFD")) {
            fdHolder = qdbus_cast<QDBusUnixFileDescriptor>(creds.value("ProcessFD"));
            pidfd = fdHolder.isValid() ? fdHolder.fileDescriptor() : -1;
        }
    }
    if (c.pid == 0) c.pid = m_bus.interface()->servicePid(busName).value();
    describe(c, pidfd);
    return c;
}

Caller CallerResolver::resolvePeer(int socketFd, const QString &owner)
{
    Caller c;
    c.busName = owner;
    ucred cred{};
    socklen_t len = sizeof cred;
    if (::getsockopt(socketFd, SOL_SOCKET, SO_PEERCRED, &cred, &len) != 0 || cred.pid <= 0) {
        c.app = QObject::tr("An unknown program");
        return c;
    }
    c.pid = uint(cred.pid);
    // The pidfd first, then the executable, then whether that process still
    // lives: if it does, the PID was still its own when exe was read
    int pidfd = -1;
    len = sizeof pidfd;
    if (::getsockopt(socketFd, SOL_SOCKET, SO_PEERPIDFD, &pidfd, &len) != 0) {
        // The peer is gone (ESRCH): nobody to name. An older kernel
        // (ENOPROTOOPT): the PID alone, as D-Bus without a pidfd.
        if (errno != ENOPROTOOPT && errno != EINVAL) {
            c.app = QObject::tr("An unknown program");
            return c;
        }
        pidfd = -1;
    }
    describe(c, pidfd);
    if (pidfd >= 0) ::close(pidfd);
    return c;
}

void CallerResolver::describe(Caller &c, int pidfd)
{
    c.exe = exeOf(c.pid);
    if (pidfd >= 0 && !processAlive(pidfd)) c.exe.clear();
    if (c.exe.isEmpty()) {
        c.app = QObject::tr("An unknown program");
        return;
    }
    c.app = appName(c.exe);
    if (c.app.isEmpty()) {
        // A helper (Firefox's native-messaging bridge, a script) is named
        // after the app that started it, when one of its parents is an app.
        uint pid = c.pid;
        for (int depth = 0; depth < 3 && c.app.isEmpty(); ++depth) {
            pid = parentOf(pid);
            if (pid <= 1) break;
            const QString exe = exeOf(pid);
            if (exe.endsWith("/systemd") || exe.isEmpty()) break;
            const QString name = appName(exe);
            if (!name.isEmpty()) {
                c.app = name;
                c.via = QFileInfo(c.exe).fileName();
            }
        }
    }
    if (c.app.isEmpty()) c.app = QFileInfo(c.exe).fileName();
}
}
