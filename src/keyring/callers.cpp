#include "callers.h"

#include "../capture/trust.hpp"

#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>

#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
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

const QString kStorePrefix = QStringLiteral("flatpak:");

// Where Store apps' entries are: Exec=/usr/bin/flatpak run … <id>, so they
// name the app by its id (X-Flatpak=), never by that program
QStringList storeEntryDirs()
{
    return {QDir::homePath() + QStringLiteral("/.local/share/flatpak/exports/share/applications"),
            QStringLiteral("/var/lib/flatpak/exports/share/applications")};
}

bool isAppId(const QString &id)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z_][A-Za-z0-9_-]*(\\.[A-Za-z_][A-Za-z0-9_-]*)+$"));
    return id.size() <= 255 && re.match(id).hasMatch();
}

// The shell and the lock screen run setgid (their own groups), which makes
// them non-dumpable: their /proc/PID/exe is closed to this process. They're
// told by the group the kernel gave them instead, and keep the identity
// their path gave them before, so what they saved stays theirs.
QString protectedProgram(uint pid, int pidfd)
{
    using ferrix_trust::protected_program;
    if (ferrix_trust::is_protected(pid_t(pid), pidfd, protected_program::shell, ::getuid())) return QStringLiteral("/usr/bin/ferrix-shell");
    if (ferrix_trust::is_protected(pid_t(pid), pidfd, protected_program::lock, ::getuid())) return QStringLiteral("/usr/bin/ferrix-lock");
    return {};
}
}

// ---- Ferrix Store (Flatpak) apps ----------------------------------------------------------------------------
// bubblewrap gives each app its own /.flatpak-info, whose [Application] name=
// is the app's id; flatpak binds the same file into the sandbox of the app's
// D-Bus proxy (xdg-dbus-proxy), which is who the bus names for an app that
// hasn't the whole session bus. So the file is what tells Store apps apart,
// and it's required: a program outside any sandbox can name its own systemd
// scope app-flatpak-<id>-<n>.scope, so the scope proves nothing on its own;
// when it's there too it must name the same app. An app inside can't make a
// root of its own with another file there (Flatpak's seccomp filter refuses
// new namespaces and mounts); a program outside could do anything the user
// can anyway (see callers.h), `flatpak run` an app's own command included.
QString CallerResolver::flatpakInfoApp(const QByteArray &info)
{
    bool inApp = false;
    for (const QByteArray &raw : info.split('\n')) {
        const QByteArray line = raw.trimmed();
        if (line.startsWith('[')) {
            inApp = line == "[Application]";
            continue;
        }
        if (!inApp || !line.startsWith("name")) continue;
        const qsizetype eq = line.indexOf('=');
        if (eq < 0 || line.left(eq).trimmed() != "name") continue;
        const QString id = QString::fromUtf8(line.mid(eq + 1).trimmed());
        return isAppId(id) ? id : QString();
    }
    return {};
}

QString CallerResolver::flatpakScopeApp(const QByteArray &cgroup)
{
    static const QRegularExpression scopeRe(QStringLiteral("/app-flatpak-([A-Za-z0-9_.-]+)-[0-9]+\\.scope(/|$)"),
                                            QRegularExpression::MultilineOption);
    const QRegularExpressionMatch m = scopeRe.match(QString::fromUtf8(cgroup));
    return m.hasMatch() ? m.captured(1) : QString();
}

CallerResolver::Sandbox CallerResolver::flatpakAppOf(uint pid, QString *app)
{
    app->clear();
    if (pid == 0) return Sandbox::Unknown;
    // The process's own root: only an ordinary file, not through a symlink,
    // opened without waiting (a FIFO would) and read up to a limit
    constexpr qsizetype kMax = 16 * 1024;
    const QByteArray path = "/proc/" + QByteArray::number(pid) + "/root/.flatpak-info";
    const int fd = ::open(path.constData(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC | O_NOCTTY);
    if (fd < 0) return errno == ENOENT ? Sandbox::None : Sandbox::Unknown;
    QByteArray info;
    struct stat st;
    bool ok = ::fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_size <= kMax;
    if (ok) {
        info.resize(kMax + 1);
        qsizetype got = 0;
        while (got < info.size()) {
            const ssize_t n = ::read(fd, info.data() + got, size_t(info.size() - got));
            if (n > 0) got += n;
            else if (n < 0 && errno == EINTR) continue;
            else break;
        }
        info.truncate(got);
        ok = got <= kMax;
    }
    ::close(fd);
    const QString id = ok ? flatpakInfoApp(info) : QString();
    if (id.isEmpty()) return Sandbox::Unknown;
    QFile cgroup(QStringLiteral("/proc/%1/cgroup").arg(pid));
    const QString scope = cgroup.open(QIODevice::ReadOnly) ? flatpakScopeApp(cgroup.read(8192)) : QString();
    if (!scope.isEmpty() && scope != id) return Sandbox::Unknown;
    *app = id;
    return Sandbox::App;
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
    const QStringList storeDirs = storeEntryDirs();
    for (const QString &dir : storeDirs)
        if (!dirs.contains(dir)) dirs << dir;
    for (const QString &dir : std::as_const(dirs)) {
        const QDir d(dir);
        const bool store = storeDirs.contains(dir);
        for (const QString &name : d.entryList({"*.desktop"}, QDir::Files)) {
            QFile f(d.filePath(name));
            if (!f.open(QIODevice::ReadOnly)) continue;
            QString appName, exec, tryExec, flatpak;
            bool inEntry = false;
            while (!f.atEnd()) {
                const QString line = QString::fromUtf8(f.readLine(4096)).trimmed();
                if (line.startsWith('[')) { inEntry = line == "[Desktop Entry]"; continue; }
                if (!inEntry) continue;
                if (line.startsWith("Name=") && appName.isEmpty()) appName = line.mid(5);
                else if (line.startsWith("Exec=") && exec.isEmpty()) exec = line.mid(5);
                else if (line.startsWith("TryExec=") && tryExec.isEmpty()) tryExec = line.mid(8);
                else if (line.startsWith("X-Flatpak=") && flatpak.isEmpty()) flatpak = line.mid(10).trimmed();
            }
            if (!flatpak.isEmpty()) {
                // A Store app: named by its id (its own entry first, if it has several)
                const QString key = kStorePrefix + flatpak;
                if (store && isAppId(flatpak) && !appName.isEmpty() && (!m_names.contains(key) || name == flatpak + ".desktop"))
                    m_names.insert(key, appName);
                continue;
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

QString CallerResolver::nameOf(const QString &identity)
{
    if (identity.isEmpty()) return {};
    const QString name = appName(identity);
    if (!name.isEmpty()) return name;
    if (identity.startsWith(kStorePrefix)) return identity.mid(kStorePrefix.size());
    const QString file = QFileInfo(identity).fileName();
    // What Store apps saved before each was told apart was saved under their D-Bus proxy (see describe)
    if (file == QLatin1String("xdg-dbus-proxy")) return QObject::tr("a Ferrix Store app");
    return file;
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
    // A Store app by its id; a sandbox that can't be named is nobody, whatever its paths say
    QString store;
    const Sandbox sandbox = flatpakAppOf(c.pid, &store);
    if (sandbox == Sandbox::App) c.exe = kStorePrefix + store;
    else if (sandbox == Sandbox::None) c.exe = exeOf(c.pid);
    if (c.exe.isEmpty()) c.exe = protectedProgram(c.pid, pidfd);
    // A D-Bus proxy speaks for whoever is behind it, so its own path names
    // nobody (Flatpak's are named by their app's file, above). Store apps'
    // items from before they were told apart were saved under its path: no
    // program reads those quietly now, each read is asked about.
    if (sandbox == Sandbox::None && QFileInfo(c.exe).fileName() == QLatin1String("xdg-dbus-proxy")) c.exe.clear();
    if (pidfd >= 0 && !processAlive(pidfd)) c.exe.clear();
    if (c.exe.isEmpty()) {
        c.app = QObject::tr("An unknown program");
        return;
    }
    if (!c.storeApp().isEmpty()) {
        c.app = appName(c.exe);
        if (c.app.isEmpty()) c.app = store.section(u'.', -1);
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
