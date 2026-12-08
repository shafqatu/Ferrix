// SPDX-License-Identifier: GPL-3.0-or-later
#include "identity.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QStandardPaths>

#include <fcntl.h>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

// QT_LOGGING_RULES="ferrix.securityd.containers.debug=true" shows how
// Podman's helpers were matched to containers
Q_LOGGING_CATEGORY(lcCtr, "ferrix.securityd.containers", QtWarningMsg)

namespace {

QString readText(const QString &path, qint64 max = 1 << 20)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.read(max));
}

QString realPath(const QString &path)
{
    const QString r = QFileInfo(path).canonicalFilePath();
    return r.isEmpty() ? path : r;
}

// Flatpak apps (Ferrix Store): flatpak runs each in a systemd scope named
// app-flatpak-<app id>-<number>.scope, and bubblewrap gives it /.flatpak-info,
// whose [Application] name says the same. When both are there they must agree;
// a sub-sandbox (flatpak-spawn) has only the file. "" for anything else.
QString flatpakAppOf(uint pid)
{
    static const QRegularExpression scopeRe(QStringLiteral("/app-flatpak-([A-Za-z0-9_.-]+)-[0-9]+\\.scope"));
    const QRegularExpressionMatch m = scopeRe.match(readText(QStringLiteral("/proc/%1/cgroup").arg(pid), 8192));
    QString infoName;
    bool inApp = false;
    const QString info = readText(QStringLiteral("/proc/%1/root/.flatpak-info").arg(pid), 16384);
    for (const QString &raw : info.split(u'\n')) {
        const QString line = raw.trimmed();
        if (line.startsWith(u'[')) { inApp = line == QLatin1String("[Application]"); continue; }
        if (inApp && line.startsWith(QLatin1String("name="))) { infoName = line.mid(5).trimmed(); break; }
    }
    if (m.hasMatch()) {
        if (!infoName.isEmpty() && infoName != m.captured(1)) return {};
        return m.captured(1);
    }
    return infoName;
}

// The unit an app was started in by Ferrix's launcher (src/common/opener.cpp):
// app-ferrix-<desktop id>-<number>.scope. Other launchers use app-<them>-….
QString desktopIdOf(uint pid)
{
    const QString cg = readText(QStringLiteral("/proc/%1/cgroup").arg(pid));
    for (const QString &line : cg.split(u'\n', Qt::SkipEmptyParts)) {
        const QString path = line.section(u':', 2);
        for (const QString &part : path.split(u'/', Qt::SkipEmptyParts)) {
            if (!part.startsWith(QLatin1String("app-")) || !(part.endsWith(QLatin1String(".scope")) || part.endsWith(QLatin1String(".service"))))
                continue;
            QString id = part.mid(4).section(u'.', 0, -2);
            if (id.endsWith(QLatin1String(".desktop"))) id.chop(8);
            static const QRegularExpression tail(QStringLiteral("-[0-9a-f]+$"));
            id.remove(tail);
            if (id.startsWith(QLatin1String("ferrix-"))) id = id.mid(7);
            else if (id.contains(u'-')) id = id.section(u'-', 1);   // app-<launcher>-<id>
            if (!id.isEmpty()) return id;
        }
    }
    return {};
}

QHash<QString, QString> environOf(uint pid)
{
    QHash<QString, QString> env;
    QFile f(QStringLiteral("/proc/%1/environ").arg(pid));
    if (!f.open(QIODevice::ReadOnly)) return env;
    for (const QByteArray &kv : f.read(1 << 20).split('\0')) {
        const int eq = kv.indexOf('=');
        if (eq > 0) env.insert(QString::fromUtf8(kv.left(eq)), QString::fromUtf8(kv.mid(eq + 1)));
    }
    return env;
}

// The program a desktop entry starts: Exec's first word after any "env A=B"
QString programOf(const QString &exec)
{
    const QStringList words = exec.split(u' ', Qt::SkipEmptyParts);
    int i = 0;
    if (i < words.size() && (words[i] == QLatin1String("env") || words[i].endsWith(QLatin1String("/env")))) {
        ++i;
        while (i < words.size() && words[i].contains(u'=')) ++i;
    }
    if (i >= words.size()) return {};
    QString prog = words[i];
    if (prog.startsWith(u'"')) prog = exec.section(u'"', 1, 1);
    if (!prog.startsWith(u'/')) prog = QStandardPaths::findExecutable(prog);
    return prog.isEmpty() ? QString() : realPath(prog);
}

// ---- Containers' processes ----

const QString kConmon = QStringLiteral("/usr/bin/conmon");
const QString kRootlessport = QStringLiteral("/usr/libexec/podman/rootlessport");

bool isPasta(const QString &exe)
{
    return exe == QLatin1String("/usr/bin/pasta") || exe == QLatin1String("/usr/bin/pasta.avx2");
}

QStringList cmdlineOf(uint pid)
{
    QFile f(QStringLiteral("/proc/%1/cmdline").arg(pid));
    if (!f.open(QIODevice::ReadOnly)) return {};
    QStringList out;
    for (const QByteArray &a : f.read(64 << 10).split('\0')) out << QString::fromLocal8Bit(a);
    if (!out.isEmpty() && out.last().isEmpty()) out.removeLast();
    return out;
}

// "--netns PATH" or "--netns=PATH"
QString argAfter(const QStringList &args, const QString &name)
{
    for (int i = 0; i < args.size(); ++i) {
        if (args[i] == name && i + 1 < args.size()) return args[i + 1];
        if (args[i].startsWith(name + u'=')) return args[i].mid(name.size() + 1);
    }
    return {};
}

// The network namespace a process is in: /proc/<pid>/ns/net → net:[inode]
quint64 netNsOf(uint pid)
{
    const QString t = QFile::symLinkTarget(QStringLiteral("/proc/%1/ns/net").arg(pid));
    const int open = t.indexOf(u'['), close = t.lastIndexOf(u']');
    return open > 0 && close > open ? t.mid(open + 1, close - open - 1).toULongLong() : 0;
}

// When it started (/proc/<pid>/stat, field 22): with the pid, one process
QString startOf(uint pid)
{
    const QString st = readText(QStringLiteral("/proc/%1/stat").arg(pid), 4096);
    return st.mid(st.lastIndexOf(u')') + 2).section(u' ', 19, 19);
}

// The container a process runs in: Podman puts it in libpod-<id>.scope
QString containerIdOf(uint pid)
{
    static const QRegularExpression scope(QStringLiteral("/libpod-([0-9a-f]{64})\\.scope"));
    const QRegularExpressionMatch m = scope.match(readText(QStringLiteral("/proc/%1/cgroup").arg(pid), 8192));
    return m.hasMatch() ? m.captured(1) : QString();
}

// A file of the person's (Podman's state), read with care: only a plain file
// they own, without following links or waiting on a pipe
QByteArray readOwned(const QString &path, uint uid, qint64 max)
{
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return {};
    struct stat st{};
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_uid != uid || st.st_size > max) {
        ::close(fd);
        return {};
    }
    QFile f;
    if (!f.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        return {};
    }
    return f.read(max);
}

// A container's OCI file, in its bundle in the person's own storage
QJsonObject ociSpec(const QString &bundle, uint uid)
{
    const QString home = QDir::cleanPath(Identities::homeOf(uid));
    const QString dir = QDir::cleanPath(bundle);
    if (!((home.size() > 1 && dir.startsWith(home + u'/')) || dir.startsWith(QStringLiteral("/run/user/%1/").arg(uid)))) return {};
    return QJsonDocument::fromJson(readOwned(dir + QStringLiteral("/config.json"), uid, 8 << 20)).object();
}

// Who is on the shared networks (compose's and others with names): Podman's
// DNS helper keeps a file per network, a line per container: <id> <ip> … <name>
QHash<QString, QStringList> sharedNetworks(uint uid)
{
    QHash<QString, QStringList> out;   // container id → its networks
    const QDir dir(QStringLiteral("/run/user/%1/containers/networks/aardvark-dns").arg(uid));
    for (const QString &net : dir.entryList(QDir::Files)) {
        if (net.startsWith(u'.') || net.startsWith(QLatin1String("aardvark"))) continue;
        const QList<QByteArray> lines = readOwned(dir.filePath(net), uid, 1 << 20).split('\n');
        for (int i = 1; i < lines.size(); ++i) {   // the first line is the network's own address
            const QString id = QString::fromLatin1(lines[i].simplified().split(' ').value(0));
            if (id.size() == 64) out[id].append(net);
        }
    }
    return out;
}

// Whether a namespace has a network besides loopback (not --network none)
bool onlineNs(uint pid)
{
    const QString dev = readText(QStringLiteral("/proc/%1/net/dev").arg(pid), 64 << 10);
    for (const QString &line : dev.split(u'\n').mid(2)) {
        const QString name = line.section(u':', 0, 0).trimmed();
        if (!name.isEmpty() && name != QLatin1String("lo")) return true;
    }
    return false;
}

// Compose names containers <project>-<service>-<n> (podman-compose with
// "_"): their common start, up to a separator. Podman keeps labels out of
// the OCI file, so the name is what there is.
QString projectOf(const QStringList &names)
{
    static const QRegularExpression numbered(QStringLiteral("[-_][0-9]+$"));
    if (names.size() < 2) return {};
    QString prefix = names.first();
    for (const QString &n : names) {
        if (!numbered.match(n).hasMatch()) return {};
        int i = 0;
        while (i < prefix.size() && i < n.size() && prefix[i] == n[i]) ++i;
        prefix.truncate(i);
    }
    const int cut = qMax(prefix.lastIndexOf(u'-'), prefix.lastIndexOf(u'_'));
    return cut > 0 ? prefix.left(cut) : QString();
}

QString friendlyAppImageName(const QString &file)
{
    QString base = QFileInfo(file).completeBaseName();   // Weather-3.0-x86_64
    static const QRegularExpression version(QStringLiteral("[-_ ]v?[0-9][0-9.]*([-_].*)?$"));
    base.remove(version);
    base.replace(u'_', u' ');
    return base.isEmpty() ? QFileInfo(file).fileName() : base;
}

// ---- Virtual machines (Lockers) ----
//
// Lockers runs each VM as the person, in the user unit ferrix-vm@NAME.service:
// QEMU is its main process, and its traffic leaves through passt, beside it in
// the same unit. A process counts as a VM's only when it's passt or QEMU from
// /usr, in such a unit, with QEMU running in it, and the VM's folder
// (~/Virtual machines/NAME/vm.json, the person's own) is there: so a program
// can't pass for a VM by naming a unit of its own after one.

// /proc and /sys files say they're empty (size 0): read to the end, then cut
QString readKernelFile(const QString &path, qsizetype max)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll().left(max));
}

bool isPasst(const QString &exe)
{
    return exe == QLatin1String("/usr/bin/passt") || exe == QLatin1String("/usr/bin/passt.avx2");
}
bool isQemu(const QString &exe)
{
    return exe.startsWith(QLatin1String("/usr/bin/qemu-system-"));
}

Identity vmIdentity(uint pid, uint uid, const QString &exe)
{
    static const QRegularExpression unitRe(QStringLiteral("^0::(/.*/ferrix-vm@([a-z0-9][a-z0-9-]{0,39})\\.service)$"));
    QString cgroup, name;
    for (const QString &line : readKernelFile(QStringLiteral("/proc/%1/cgroup").arg(pid), 8192).split(u'\n')) {
        const QRegularExpressionMatch m = unitRe.match(line.trimmed());
        if (m.hasMatch()) {
            cgroup = m.captured(1);
            name = m.captured(2);
        }
    }
    if (name.isEmpty() || cgroup.contains(QLatin1String(".."))) return {};
    // QEMU runs in that unit
    bool qemu = false;
    for (const QString &p : readKernelFile(QStringLiteral("/sys/fs/cgroup") + cgroup + QStringLiteral("/cgroup.procs"), 65536).split(u'\n', Qt::SkipEmptyParts)) {
        const uint other = p.trimmed().toUInt();
        // (resolved: a process started before /usr was merged again, as when an
        // add-on joins, shows its file by the old mount's path, /bin/…)
        if (other && isQemu(realPath(QFile::symLinkTarget(QStringLiteral("/proc/%1/exe").arg(other))))) { qemu = true; break; }
    }
    if (!qemu) return {};
    const QString home = QDir::cleanPath(Identities::homeOf(uid));
    if (home.size() < 2) return {};
    const QJsonObject cfg = QJsonDocument::fromJson(readOwned(home + QStringLiteral("/Virtual machines/") + name + QStringLiteral("/vm.json"), uid, 1 << 20)).object();
    if (cfg.isEmpty()) return {};
    Identity id;
    id.uid = uid;
    id.key = QStringLiteral("vm:") + name;
    // Answered as containers are (kept by the service, by name; Standard lets
    // them go online unless blocked, Strict asks)
    id.kind = QStringLiteral("container");
    id.name = name;
    id.icon = QStringLiteral("org.ferrix.Lockers");
    id.exe = exe;
    id.file = exe;
    id.system = cfg.value(QLatin1String("os")).toString().left(80);
    id.origin = id.system.isEmpty() ? QStringLiteral("A virtual machine in Lockers") : QStringLiteral("A virtual machine in Lockers · %1").arg(id.system);
    return id;
}

}   // namespace

QString Identities::homeOf(uint uid)
{
    char buf[4096];
    passwd pw{}, *res = nullptr;
    if (getpwuid_r(uid, &pw, buf, sizeof buf, &res) == 0 && res && res->pw_dir) return QString::fromLocal8Bit(res->pw_dir);
    return {};
}

bool Identities::isBuiltin(const QString &exe)
{
    if (!m_baseLoaded) {
        m_baseLoaded = true;
        const QString list = readText(QStringLiteral("/usr/share/ferrix/base-programs"), 64 << 20);
        for (const QString &line : list.split(u'\n', Qt::SkipEmptyParts)) m_base.insert(line.trimmed());
    }
    return m_base.contains(exe) || m_base.contains(realPath(exe));
}

Identities::Entry Identities::desktopEntry(const QString &id, uint uid)
{
    const QString cacheKey = QString::number(uid) + u'/' + id;
    if (auto it = m_entries.constFind(cacheKey); it != m_entries.constEnd()) return *it;
    Entry e;
    QStringList dirs;
    const QString home = homeOf(uid);
    if (!home.isEmpty()) dirs << home + QStringLiteral("/.local/share/applications");
    if (!home.isEmpty()) dirs << home + QStringLiteral("/.local/share/flatpak/exports/share/applications");
    dirs << QStringLiteral("/var/lib/flatpak/exports/share/applications");
    dirs << QStringLiteral("/usr/local/share/applications") << QStringLiteral("/usr/share/applications");
    for (const QString &dir : dirs) {
        const QString text = readText(dir + u'/' + id + QStringLiteral(".desktop"));
        if (text.isEmpty()) continue;
        bool inMain = false;
        QString exec, tryExec;
        for (const QString &raw : text.split(u'\n')) {
            const QString line = raw.trimmed();
            if (line.startsWith(u'[')) { inMain = line == QLatin1String("[Desktop Entry]"); continue; }
            if (!inMain) continue;
            if (line.startsWith(QLatin1String("Name="))) e.name = line.mid(5);
            else if (line.startsWith(QLatin1String("Icon="))) e.icon = line.mid(5);
            else if (line.startsWith(QLatin1String("Exec="))) exec = line.mid(5);
            else if (line.startsWith(QLatin1String("TryExec="))) tryExec = line.mid(8);
            else if (line.startsWith(QLatin1String("X-Ferrix-File="))) e.file = line.mid(14);
        }
        e.program = programOf(exec);
        if (e.program.isEmpty() && !tryExec.isEmpty()) e.program = programOf(tryExec);
        e.found = true;
        break;
    }
    m_entries.insert(cacheKey, e);
    return e;
}

Identities::Entry Identities::appImageEntry(const QString &file, uint uid)
{
    Entry e;
    const QString home = homeOf(uid);
    if (home.isEmpty()) return e;
    QDir dir(home + QStringLiteral("/.local/share/applications"));
    for (const QString &name : dir.entryList({QStringLiteral("*.desktop")}, QDir::Files)) {
        const QString text = readText(dir.filePath(name));
        if (!text.contains(QStringLiteral("X-Ferrix-File=") + file)) continue;
        e = desktopEntry(name.chopped(8), uid);
        break;
    }
    return e;
}

Identity Identities::identify(uint pid, uint uid, const QString &exePath, const QHash<QString, QString> &envIn)
{
    Identity id;
    id.uid = uid;
    QString exe = exePath;
    if (exe.isEmpty()) exe = QFileInfo(QStringLiteral("/proc/%1/exe").arg(pid)).symLinkTarget();
    id.exe = exe;
    const QHash<QString, QString> env = envIn.isEmpty() ? environOf(pid) : envIn;

    // Services of the system itself: system accounts (below 1000, and from
    // 60000 up, like nobody and systemd's dynamic users); people are 1000–59999
    if (uid < 1000 || uid >= 60000) {
        id.uid = 0;   // all of the system's services are one "Ferrix", whichever account runs them
        id.key = QStringLiteral("system");
        id.kind = QStringLiteral("system");
        id.name = QStringLiteral("Ferrix");
        id.icon = QStringLiteral("org.ferrix.ControlPanel");
        id.origin = QStringLiteral("Part of Ferrix");
        id.builtin = true;
        id.file = exe;
        // The VPN helpers that carry traffic of their own, by name (Network
        // Monitor, the app firewall's list): Rosenpass's post-quantum keys
        // for one VPN (ferrix-rosenpass@ID.service), and Tailscale's daemon
        if (exe == QLatin1String("/usr/bin/rosenpass")) {
            static const QRegularExpression unit(QStringLiteral("ferrix-rosenpass@([0-9a-f]+)\\.service"));
            const auto m = unit.match(readText(QStringLiteral("/proc/%1/cgroup").arg(pid), 8192));
            const QString vpn = m.hasMatch() ? readText(QStringLiteral("/run/ferrix-rosenpass/%1.name").arg(m.captured(1)), 256).trimmed() : QString();
            id.key = QStringLiteral("system:rosenpass");
            id.name = vpn.isEmpty() ? QStringLiteral("Rosenpass") : QStringLiteral("Rosenpass (%1)").arg(vpn);
            id.origin = QStringLiteral("Part of Ferrix: a VPN’s post-quantum keys");
        } else if (exe == QLatin1String("/usr/sbin/tailscaled")) {
            id.key = QStringLiteral("system:tailscale");
            id.name = QStringLiteral("Tailscale");
            id.origin = QStringLiteral("A Ferrix add-on: your tailnet");
        }
        return id;
    }

    const QString realExe = realPath(exe);
    // Virtual machines: their passt (and QEMU), named after the VM
    if (isPasst(realExe) || isQemu(realExe)) {
        const Identity v = vmIdentity(pid, uid, realExe);
        if (v.valid()) return v;
    }

    // Containers: Podman's helpers, and processes inside a container on the
    // host's network, are named after the container (or its project)
    if (Containers::isHelper(realExe) || readText(QStringLiteral("/proc/%1/cgroup").arg(pid), 8192).contains(QLatin1String("/libpod-"))) {
        const Identity c = m_containers.identify(pid, uid, realExe);
        if (c.valid()) return c;
    }

    // Store apps (Flatpak): named by their app id, whatever program inside the
    // sandbox makes the connection; installed for everyone in /var/lib/flatpak
    // (or by this person in ~/.local/share/flatpak)
    if (const QString flatpak = flatpakAppOf(pid); !flatpak.isEmpty()) {
        Entry e = desktopEntry(flatpak, uid);
        id.key = QStringLiteral("flatpak:") + flatpak;
        id.kind = QStringLiteral("flatpak");
        id.name = e.found && !e.name.isEmpty() ? e.name : flatpak.section(u'.', -1);
        id.icon = e.found && !e.icon.isEmpty() ? e.icon : flatpak;
        id.origin = QFileInfo::exists(QStringLiteral("/var/lib/flatpak/app/") + flatpak) ? QStringLiteral("From Ferrix Store, in its own walls")
                                                                                       : QStringLiteral("A Flatpak app you installed, in its own walls");
        id.file.clear();   // its files change with every update; Flatpak checks them, not this service
        return id;
    }

    const QString appimage = env.value(QStringLiteral("APPIMAGE"));
    const QString desktopId = desktopIdOf(pid);
    const Entry app = desktopId.isEmpty() ? Entry() : desktopEntry(desktopId, uid);

    // Web apps (Control Panel › Web Apps, src/sites): Firefox in a profile of
    // its own, started by ferrix-site in a unit named after the app
    // (app-ferrix-org.ferrix.Site.<id>-…), so it is named after the app and
    // its answers are its own, not Firefox's
    if (desktopId.startsWith(QLatin1String("org.ferrix.Site.")) && realExe == QLatin1String("/usr/lib/firefox-esr/firefox-esr")) {
        id.key = QStringLiteral("site:") + desktopId.mid(16);
        id.kind = QStringLiteral("site");
        id.name = app.found && !app.name.isEmpty() ? app.name : desktopId.mid(16);
        id.icon = app.found && !app.icon.isEmpty() ? app.icon : desktopId;
        id.origin = QStringLiteral("A web app: Firefox in a wall of its own");
        id.builtin = true;
        id.file = realExe;
        return id;
    }

    if (!appimage.isEmpty() && QFileInfo(appimage).isFile()) {
        const Entry e = appImageEntry(appimage, uid);
        id.key = QStringLiteral("appimage:") + appimage;
        id.kind = QStringLiteral("appimage");
        id.name = e.found && !e.name.isEmpty() ? e.name : friendlyAppImageName(appimage);
        id.icon = e.icon;
        id.file = appimage;
        id.origin = QStringLiteral("Installed by you, a single-file app");
        return id;
    }

    const QString real = realPath(exe);
    id.builtin = isBuiltin(real);
    id.file = real;
    if (app.found && !app.program.isEmpty() && app.program == real) {
        id.key = QStringLiteral("app:") + desktopId;
        id.kind = QStringLiteral("app");
        id.name = app.name.isEmpty() ? desktopId : app.name;
        id.icon = app.icon.isEmpty() ? desktopId : app.icon;
        id.origin = id.builtin ? QStringLiteral("Came with Ferrix") : QStringLiteral("Installed on this computer");
        return id;
    }
    // A program without a window of its own, named by its file and where it started
    id.key = QStringLiteral("exe:") + real;
    id.kind = QStringLiteral("program");
    id.name = QFileInfo(real).fileName();
    // Web Apps' helper: fetches an app's icon when it's turned on, and Google's video add-on
    if (real == QLatin1String("/usr/bin/ferrix-site")) {
        id.name = QStringLiteral("Web Apps");
        id.icon = QStringLiteral("org.ferrix.ControlPanel");
    }
    // Cloud drives in Files (src/clouds): rclone, the engine, and the service
    // that signs in and makes share links; one name for both, their own key
    if (real == QLatin1String("/usr/libexec/ferrix/ferrix-rclone") || real == QLatin1String("/usr/libexec/ferrix-clouds")) {
        id.key = QStringLiteral("ferrix:clouds");
        id.name = QStringLiteral("Cloud drives");
        id.icon = QStringLiteral("org.ferrix.Files");
        id.origin = QStringLiteral("Came with Ferrix: Files’ cloud drives, to the services you signed in to");
    }
    // Ferrix Weather (src/weather): its fetcher, the only part of Weather that goes
    // online (to MET Norway, MeteoAlarm and the US National Weather Service only:
    // the rules 040/060-ferrix-weather-*.json)
    if (real == QLatin1String("/usr/libexec/ferrix-weather-fetch")) {
        id.key = QStringLiteral("ferrix:weather");
        id.name = QStringLiteral("Weather");
        id.icon = QStringLiteral("org.ferrix.Weather");
    }
    id.from = app.found ? app.name : QString();
    id.origin = id.builtin ? QStringLiteral("Came with Ferrix") : QString();
    id.helper = Containers::isHelper(real);
    return id;
}

Identity Identities::identifyPid(uint pid)
{
    uint uid = 0;
    const QString status = readText(QStringLiteral("/proc/%1/status").arg(pid));
    for (const QString &line : status.split(u'\n'))
        if (line.startsWith(QLatin1String("Uid:"))) { uid = line.section(u'\t', 1, 1).toUInt(); break; }
    return identify(pid, uid, QString(), {});
}

// ---- Containers ---------------------------------------------------------

bool Containers::isHelper(const QString &exe)
{
    // passt carries virtual machines' traffic (Lockers): one not matched to a
    // VM is never let through as a whole either
    return isPasta(exe) || exe == kRootlessport || isPasst(exe);
}

const Containers::Scan &Containers::scan(uint uid, bool fresh)
{
    const qint64 t = QDateTime::currentMSecsSinceEpoch();
    Scan &s = m_scans[uid];
    if (s.at && t - s.at < (fresh ? 250 : 2000)) return s;
    s = Scan();
    s.at = t;
    const QHash<QString, QStringList> shared = sharedNetworks(uid);
    s.dnsLists = !shared.isEmpty();
    const QDir proc(QStringLiteral("/proc"));
    for (const QString &name : proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool ok = false;
        const uint pid = name.toUInt(&ok);
        if (!ok || QFileInfo(proc.filePath(name)).ownerId() != uid) continue;
        const QString exe = QFile::symLinkTarget(proc.filePath(name) + QStringLiteral("/exe"));
        if (isPasta(exe)) {
            const QString ns = argAfter(cmdlineOf(pid), QStringLiteral("--netns"));
            if (!ns.isEmpty()) s.ownPasta.insert(ns);
            continue;
        }
        if (exe != kConmon) continue;
        const QStringList args = cmdlineOf(pid);
        Ctr c;
        QString bundle;
        for (int i = 0; i + 1 < args.size(); ++i) {
            if (args[i] == QLatin1String("-c") || args[i] == QLatin1String("--cid")) c.id = args[i + 1];
            else if (args[i] == QLatin1String("-n") || args[i] == QLatin1String("--name")) c.name = args[i + 1];
            else if (args[i] == QLatin1String("-b") || args[i] == QLatin1String("--bundle")) bundle = args[i + 1];
        }
        if (c.id.isEmpty() || c.name.isEmpty()) continue;
        c.networks = shared.value(c.id);
        // conmon's child runs in the container
        const uint kid = readText(QStringLiteral("/proc/%1/task/%1/children").arg(pid), 4096).simplified().section(u' ', 0, 0).toUInt();
        if (kid) {
            c.ns = netNsOf(kid);
            c.online = onlineNs(kid);
        }
        const QJsonObject spec = ociSpec(bundle, uid);
        if (!spec.isEmpty()) {
            bool netEntry = false;
            for (const QJsonValue &v : spec.value(QLatin1String("linux")).toObject().value(QLatin1String("namespaces")).toArray()) {
                const QJsonObject n = v.toObject();
                if (n.value(QLatin1String("type")).toString() != QLatin1String("network")) continue;
                netEntry = true;
                c.netns = n.value(QLatin1String("path")).toString();
            }
            c.hostNet = !netEntry;
            const QJsonObject ann = spec.value(QLatin1String("annotations")).toObject();
            c.box = ann.value(QLatin1String("org.ferrix.box")).toString() == QLatin1String("1");
            c.system = ann.value(QLatin1String("org.ferrix.box.system")).toString();
            c.project = ann.value(QLatin1String("com.docker.compose.project")).toString();
        }
        s.ctrs.append(c);
    }
    return s;
}

Identity Containers::identify(uint pid, uint uid, const QString &exe)
{
    const qint64 t = QDateTime::currentSecsSinceEpoch();
    const QString cacheKey = QString::number(pid) + u'/' + startOf(pid);
    if (auto it = m_byPid.constFind(cacheKey); it != m_byPid.constEnd()) {
        // Shared pastas and misses are looked at again soon: containers come and go
        const qint64 keep = !it->second.valid() ? 2 : it->second.key.startsWith(QLatin1String("container:")) ? 30 : 4;
        if (t - it->first < keep) return it->second;
    }
    if (m_byPid.size() > 512) m_byPid.clear();

    Identity id;
    QList<Ctr> found;
    bool shared = false;
    const QString netns = isPasta(exe) ? argAfter(cmdlineOf(pid), QStringLiteral("--netns")) : QString();
    const quint64 ownNs = exe == kRootlessport ? netNsOf(pid) : 0;
    const QString cid = !isPasta(exe) && exe != kRootlessport ? containerIdOf(pid) : QString();
    const auto match = [&](const Scan &s) {
        found.clear();
        if (isPasta(exe)) {
            if (netns.contains(QLatin1String("/containers/networks/rootless-netns/"))) {
                // The shared one: the containers on a network without a pasta of their own
                shared = true;
                for (const Ctr &c : s.ctrs)
                    if (s.dnsLists ? !c.networks.isEmpty() : (!c.hostNet && c.online && !c.netns.isEmpty() && !s.ownPasta.contains(c.netns))) found << c;
            } else if (!netns.isEmpty()) {
                for (const Ctr &c : s.ctrs)
                    if (c.netns == netns) found << c;
            }
        } else if (ownNs) {
            for (const Ctr &c : s.ctrs)
                if (c.ns == ownNs) found << c;
        } else if (!cid.isEmpty()) {
            for (const Ctr &c : s.ctrs)
                if (c.id == cid) found << c;
        }
    };
    if (netns.isEmpty() && !ownNs && cid.isEmpty()) {
        m_byPid.insert(cacheKey, {t, id});
        return id;
    }
    match(scan(uid, false));
    // A container just started (its first connection, or its port) may be
    // newer than the last look: look again before giving up
    if (found.isEmpty()) match(scan(uid, true));
    if (!found.isEmpty() || shared) id = named(found, uid, exe);
    qCDebug(lcCtr) << "pid" << pid << exe << (netns.isEmpty() ? (cid.isEmpty() ? QString::number(ownNs) : cid.left(12)) : netns)
                   << "->" << (id.valid() ? id.key : QStringLiteral("(none)")) << "of" << m_scans.value(uid).ctrs.size() << "containers";
    m_byPid.insert(cacheKey, {t, id});
    return id;
}

Identity Containers::named(const QList<Ctr> &ctrs, uint uid, const QString &exe) const
{
    Identity id;
    id.uid = uid;
    id.kind = QStringLiteral("container");
    id.icon = QStringLiteral("org.ferrix.Lockers");
    id.exe = exe;
    // A pod's infra container only holds the network for the others; a
    // container restarting has two conmons for a moment (one leaving) that
    // share its bundle, so each name counts once
    QList<Ctr> list;
    QStringList names;
    for (const Ctr &c : ctrs) {
        if (names.contains(c.name) || (ctrs.size() > 1 && c.name.endsWith(QLatin1String("-infra")))) continue;
        list << c;
        names << c.name;
    }
    QSet<QString> projects;
    for (const Ctr &c : list) {
        QString p = c.project;
        // compose names its networks <project>_<network>
        for (const QString &net : c.networks)
            if (p.isEmpty() && net.lastIndexOf(u'_') > 0) p = net.left(net.lastIndexOf(u'_'));
        projects.insert(p);
    }
    names.sort();
    // One project, or none known (then the names are all there is); several stay apart
    QString project = projects.size() == 1 ? *projects.cbegin() : QString();
    if (project.isEmpty() && projects.contains(QString())) project = projectOf(names);

    if (list.size() == 1) {
        const Ctr &c = list.first();
        id.key = QStringLiteral("container:") + c.name;
        id.name = c.name;
        id.box = c.box;
        id.system = c.system;
        id.origin = c.box ? (c.system.isEmpty() ? QStringLiteral("A Linux box in Lockers") : QStringLiteral("A Linux box in Lockers · %1").arg(c.system))
                  : !project.isEmpty() && c.name.startsWith(project) ? QStringLiteral("A container in Lockers · project %1").arg(project)
                                                                     : QStringLiteral("A container in Lockers");
    } else if (!project.isEmpty()) {
        id.key = QStringLiteral("project:") + project;
        id.name = project;
        id.origin = QStringLiteral("A project in Lockers: %1").arg(names.join(QStringLiteral(", ")));
    } else {
        id.key = QStringLiteral("containers:shared");
        id.name = list.isEmpty() ? QStringLiteral("Containers") : QStringLiteral("Containers on shared networks");
        id.origin = list.isEmpty() ? QStringLiteral("Containers in Lockers") : QStringLiteral("In Lockers: %1").arg(names.join(QStringLiteral(", ")));
    }
    return id;
}
