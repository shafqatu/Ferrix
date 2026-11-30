#include "opener.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMimeDatabase>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextStream>

#include <functional>

namespace ferrix
{
namespace
{
QString tr(const char *s) { return QCoreApplication::translate("ferrix::Opener", s); }

struct DesktopApp
{
    QString id, path, name, exec;
    QStringList mimeTypes;
    bool terminal = false;
};

// Key/value pairs of one [Section] of an ini-style freedesktop file.
QHash<QString, QString> readSection(const QString &file, const QString &section)
{
    QHash<QString, QString> kv;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return kv;
    QTextStream in(&f);
    bool inside = false;
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.startsWith('[')) { inside = line == "[" + section + "]"; continue; }
        if (!inside || line.isEmpty() || line.startsWith('#')) continue;
        const int eq = line.indexOf('=');
        if (eq > 0) kv.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
    }
    return kv;
}

// Installed apps by desktop id; user entries win over system ones. Read
// again when an applications folder changes (an app installed or removed).
const QHash<QString, DesktopApp> &installedApps()
{
    static QHash<QString, DesktopApp> apps;
    static QString stamp = "-";
    QString now;
    for (const QString &dir : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation))
        now += dir + QString::number(QFileInfo(dir).lastModified().toMSecsSinceEpoch()) + ";";
    if (now == stamp) return apps;
    stamp = now;
    apps.clear();
    std::function<void(const QString &, const QString &)> scan = [&](const QString &dir, const QString &prefix) {
        for (const QFileInfo &fi : QDir(dir).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            if (fi.isDir()) { scan(fi.filePath(), prefix + fi.fileName() + "-"); continue; }
            if (fi.suffix() != "desktop") continue;
            const QString id = prefix + fi.completeBaseName();
            if (apps.contains(id)) continue;
            const QHash<QString, QString> kv = readSection(fi.filePath(), "Desktop Entry");
            DesktopApp a;
            a.id = id;
            a.path = fi.filePath();
            a.name = kv.value("Name");
            a.exec = kv.value("Exec");
            a.terminal = kv.value("Terminal") == "true";
            a.mimeTypes = kv.value("MimeType").split(';', Qt::SkipEmptyParts);
            // Hidden entries are deleted ones; keep them so they shadow system copies.
            if (kv.value("Hidden") == "true" || kv.value("Type", "Application") != "Application") a.exec.clear();
            apps.insert(id, a);
        }
    };
    for (const QString &dir : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation)) scan(dir, {});
    return apps;
}

bool usable(const QString &id)
{
    const DesktopApp a = installedApps().value(id);
    if (a.exec.isEmpty()) return false;
    const QString program = QProcess::splitCommand(a.exec).value(0);
    return !program.isEmpty() && (!QStandardPaths::findExecutable(program).isEmpty() || QFileInfo(program).isExecutable());
}

// The mimeapps.list files, most important first (freedesktop.org spec).
QStringList mimeappsLists()
{
    QStringList files;
    const QStringList configDirs = QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation);
    for (const QString &d : configDirs) files << d + "/ferrix-mimeapps.list" << d + "/mimeapps.list";
    for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation))
        files << d + "/ferrix-mimeapps.list" << d + "/mimeapps.list";
    return files;
}

// Field codes per the Desktop Entry spec; the file is always one argument,
// never passed through a shell.
QStringList commandFor(const DesktopApp &app, const QString &path)
{
    QStringList argv;
    bool placed = false;
    for (QString arg : QProcess::splitCommand(app.exec)) {
        if (arg == "%f" || arg == "%F" || arg == "%u" || arg == "%U") { argv << path; placed = true; continue; }
        if (arg == "%i" || arg == "%d" || arg == "%D" || arg == "%n" || arg == "%N" || arg == "%v" || arg == "%m") continue;
        arg.replace("%c", app.name).replace("%k", app.path);
        arg.replace(QRegularExpression("%[fFuU]"), path);
        arg.replace("%%", "%");
        argv << arg;
    }
    if (!placed) argv << path;
    if (app.terminal) {
        const QString term = QStandardPaths::findExecutable("foot");
        if (!term.isEmpty()) argv = QStringList{term, "--"} + argv;
    }
    return argv;
}
}

QString refusalFor(const QString &path)
{
    static QMimeDatabase mimes;
    const QString mime = mimes.mimeTypeForFile(path).name();
    static const QStringList programs{
        "application/x-executable", "application/x-pie-executable", "application/x-sharedlib",
        "application/x-shellscript", "application/x-desktop", "application/vnd.appimage",
        "application/x-ms-dos-executable", "application/x-msdownload", "application/x-elf"};
    if (programs.contains(mime))
        return tr("“%1” is a program, so it isn't started from here. If you trust it, start it from Terminal.")
            .arg(QFileInfo(path).fileName());
    static const QStringList packages{"application/vnd.debian.binary-package", "application/x-deb",
                                      "application/x-rpm", "application/x-redhat-package-manager"};
    if (packages.contains(mime))
        return tr("Installing apps from package files arrives with the Software app. Nothing was installed.");
    return {};
}

QString defaultAppFor(const QString &path)
{
    static QMimeDatabase mimes;
    const QMimeType type = mimes.mimeTypeForFile(path);
    QStringList types{type.name()};
    types += type.aliases();
    types += type.allAncestors();   // text/x-python → text/plain → application/octet-stream

    // Read each list once
    struct Lists { QHash<QString, QString> defaults, added, removed; };
    QList<Lists> lists;
    for (const QString &file : mimeappsLists()) {
        if (!QFileInfo::exists(file)) continue;
        lists << Lists{readSection(file, "Default Applications"), readSection(file, "Added Associations"),
                       readSection(file, "Removed Associations")};
    }
    auto removed = [&](const QString &mime, const QString &id) {
        for (const Lists &l : lists)
            if (l.removed.value(mime).split(';', Qt::SkipEmptyParts).contains(id + ".desktop")) return true;
        return false;
    };
    for (const QString &mime : types) {
        if (mime == "application/octet-stream") break;   // "any file": no app is a sensible default
        for (const Lists &l : lists)
            for (const QString &entry : l.defaults.value(mime).split(';', Qt::SkipEmptyParts)) {
                const QString id = entry.chopped(entry.endsWith(".desktop") ? 8 : 0);
                if (usable(id)) return id;
            }
        for (const Lists &l : lists)
            for (const QString &entry : l.added.value(mime).split(';', Qt::SkipEmptyParts)) {
                const QString id = entry.chopped(entry.endsWith(".desktop") ? 8 : 0);
                if (usable(id) && !removed(mime, id)) return id;
            }
        // Any installed app that says it handles the type; Ferrix's own first.
        QStringList candidates;
        for (const DesktopApp &a : installedApps())
            if (a.mimeTypes.contains(mime) && usable(a.id) && !removed(mime, a.id)) candidates << a.id;
        std::sort(candidates.begin(), candidates.end(), [](const QString &a, const QString &b) {
            const bool fa = a.startsWith("org.ferrix."), fb = b.startsWith("org.ferrix.");
            return fa != fb ? fa : a < b;
        });
        if (!candidates.isEmpty()) return candidates.first();
    }
    return {};
}

bool launchDetached(const QStringList &argv, const QString &unitHint)
{
    if (argv.isEmpty()) return false;
    QString unit = unitHint;
    unit.replace(QRegularExpression("[^A-Za-z0-9_.-]"), "-");
    unit = QString("app-ferrix-%1-%2").arg(unit).arg(QRandomGenerator::global()->bounded(100000, 999999));
    const QString systemdRun = QStandardPaths::findExecutable("systemd-run");
    if (!systemdRun.isEmpty()) {
        QStringList args{"--user", "--quiet", "--collect", "--same-dir",
                         "--unit=" + unit, "--slice=app.slice", "--property=ExitType=cgroup", "--"};
        args += argv;
        QProcess p;
        p.start(systemdRun, args);
        if (p.waitForFinished(3000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) return true;
    }
    return QProcess::startDetached(argv.first(), argv.mid(1));
}

QString openDocument(const QString &path)
{
    const QFileInfo info(path);
    if (!info.exists()) return tr("“%1” isn't there any more.").arg(info.fileName());
    if (const QString why = refusalFor(path); !why.isEmpty()) return why;
    const QString id = defaultAppFor(info.absoluteFilePath());
    if (id.isEmpty()) return tr("No app on this computer can open “%1”.").arg(info.fileName());
    if (!launchDetached(commandFor(installedApps().value(id), info.absoluteFilePath()), id))
        return tr("Couldn't start the app for “%1”.").arg(info.fileName());
    return {};
}
}
