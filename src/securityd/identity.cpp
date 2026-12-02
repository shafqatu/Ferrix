// SPDX-License-Identifier: GPL-3.0-or-later
#include "identity.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>

#include <pwd.h>
#include <unistd.h>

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

QString friendlyAppImageName(const QString &file)
{
    QString base = QFileInfo(file).completeBaseName();   // Weather-3.0-x86_64
    static const QRegularExpression version(QStringLiteral("[-_ ]v?[0-9][0-9.]*([-_].*)?$"));
    base.remove(version);
    base.replace(u'_', u' ');
    return base.isEmpty() ? QFileInfo(file).fileName() : base;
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
        return id;
    }

    const QString appimage = env.value(QStringLiteral("APPIMAGE"));
    const QString desktopId = desktopIdOf(pid);
    const Entry app = desktopId.isEmpty() ? Entry() : desktopEntry(desktopId, uid);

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
    id.from = app.found ? app.name : QString();
    id.origin = id.builtin ? QStringLiteral("Came with Ferrix") : QString();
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
