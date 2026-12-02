#include "uninstall.h"

#include "polkitagent.h"
#include "shell.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHash>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QtConcurrent/QtConcurrentRun>

#include <grp.h>
#include <pwd.h>
#include <unistd.h>

namespace
{
const char *kHelper = "/usr/libexec/ferrix/ferrix-software-helper";
const char *kAction = "org.ferrix.software.remove";
Uninstaller *s_instance = nullptr;

QString run(const QString &program, const QStringList &args, int *status = nullptr)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::SeparateChannels);
    p.start(program, args);
    if (!p.waitForFinished(20000)) {
        if (status) *status = -1;
        return {};
    }
    if (status) *status = p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1;
    return QString::fromUtf8(p.readAllStandardOutput());
}

// "38 MB", "4.2 MB", "500 kB": one decimal only between 1 and 10 of a unit
QString sizeText(qint64 bytes)
{
    const bool decimal = (bytes >= 1'000'000 && bytes < 10'000'000) || (bytes >= 1'000'000'000 && bytes < 10'000'000'000);
    return QLocale().formattedDataSize(bytes, decimal ? 1 : 0, QLocale::DataSizeSIFormat);
}

QSet<QString> basePackages()
{
    QSet<QString> out;
    QFile f("/usr/share/ferrix/base-packages");
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return out;
    for (const QString &line : QString::fromUtf8(f.readAll()).split('\n'))
        if (!line.trimmed().isEmpty()) out << line.trimmed().section(':', 0, 0);
    return out;
}

// Who types the password: the person, if they are an administrator, else the first administrator
QString administrator()
{
    const uid_t me = getuid();
    const passwd *pw = getpwuid(me);
    const QString myName = pw ? QString::fromUtf8(pw->pw_name) : QString();
    auto display = [](const passwd *p) {
        const QString gecos = QString::fromUtf8(p->pw_gecos).section(',', 0, 0).trimmed();
        return gecos.isEmpty() ? QString::fromUtf8(p->pw_name) : gecos;
    };
    if (const group *g = getgrnam("sudo")) {
        QStringList members;
        for (char **m = g->gr_mem; m && *m; ++m) members << QString::fromUtf8(*m);
        if (members.contains(myName) || (pw && pw->pw_gid == g->gr_gid)) return display(pw);
        for (const QString &m : members)
            if (const passwd *p = getpwnam(m.toUtf8().constData())) return display(p);
    }
    return {};
}

qint64 folderSize(const QString &path)
{
    qint64 total = 0;
    int count = 0;
    QDirIterator it(path, QDir::Files | QDir::Hidden | QDir::System | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext() && ++count < 200000) {
        it.next();
        total += it.fileInfo().size();
    }
    return total;
}

// "[Desktop Entry]" keys of an app's entry
QHash<QString, QString> desktopEntry(const QString &file)
{
    QHash<QString, QString> kv;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text) || f.size() > 256 * 1024) return kv;
    bool inside = false;
    for (const QString &raw : QString::fromUtf8(f.readAll()).split('\n')) {
        const QString line = raw.trimmed();
        if (line.startsWith('[')) { inside = line == QStringLiteral("[Desktop Entry]"); continue; }
        const int eq = line.indexOf('=');
        if (inside && eq > 0 && !line.startsWith('#')) kv.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
    }
    return kv;
}

// The app's own folders in the home folder: settings, data, caches
QStringList dataFolders(const QVariantMap &app, const QString &package, const QString &kind)
{
    const QString home = QDir::homePath();
    QStringList out;
    if (kind == "flatpak") {
        const QString d = home + "/.var/app/" + app.value("id").toString();
        if (QFileInfo(d).isDir()) out << d;
        return out;
    }
    QSet<QString> names;
    auto addName = [&](QString n) {
        n = n.trimmed().toLower();
        static const QSet<QString> generic{"bin", "sbin", "share", "lib", "app", "apps", "data", "config", "cache", "local",
                                           "ferrix", "env", "sh", "bash", "zsh", "python3", "python", "java", "flatpak"};
        if (n.size() >= 3 && !generic.contains(n) && !n.contains('/')) names << n;
    };
    addName(package);
    const QString id = app.value("id").toString();
    addName(id);
    addName(id.section('.', -1));
    addName(QFileInfo(app.value("exec").toString()).fileName());
    addName(app.value("wmClass").toString());
    const QStringList parents{home + "/.config", home + "/.local/share", home + "/.cache", home + "/.local/state", home};
    for (const QString &parent : parents) {
        const bool hiddenOnly = parent == home;   // in the home folder itself, only ~/.name
        for (const QFileInfo &fi : QDir(parent).entryInfoList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
            QString n = fi.fileName();
            if (hiddenOnly) {
                if (!n.startsWith('.')) continue;
                n = n.mid(1);
            }
            if (names.contains(n.toLower())) out << fi.filePath();
        }
    }
    out.removeDuplicates();
    return out;
}

QVariantMap lookUp(const QVariantMap &app, const QString &from)
{
    QVariantMap info = app;
    info.insert("appId", app.value("id"));
    info.insert("from", from);
    const QString path = app.value("path").toString();
    const QString home = QDir::homePath();
    const QString id = app.value("id").toString();
    if (id.startsWith("org.ferrix.") || path.isEmpty()) {
        info.insert("kind", "builtin");
        return info;
    }
    QString kind, package;
    if (path.contains("/flatpak/exports/")) {
        kind = "flatpak";
        info.insert("system", !path.startsWith(home + "/"));
        info.insert("kindText", QObject::tr("App"));
    } else if (path.startsWith(home + "/")) {
        kind = "local";
        const QHash<QString, QString> entry = desktopEntry(path);
        if (entry.value("X-Ferrix-Installed") == QStringLiteral("appimage")) {
            // A single-file app Ferrix's installer put in ~/Applications: just
            // for this person, so no administrator; the entry and the app
            // itself go to the Trash together
            info.insert("kindText", QObject::tr("App"));
            const QString file = QFileInfo(entry.value("X-Ferrix-File")).absoluteFilePath();
            if (!file.isEmpty() && file.startsWith(home + "/") && QFileInfo(file).isFile()) {
                info.insert("appFile", file);
                info.insert("sizeText", sizeText(QFileInfo(file).size()));
            }
            package = id.startsWith(QStringLiteral("ferrix-app-")) ? id.mid(11) : id;   // its settings folders are named after it
            info.insert("version", QString());
        } else {
            info.insert("kindText", QObject::tr("Your own app entry"));
        }
    } else {
        int status = 0;
        const QString owner = run("dpkg-query", {"-S", path}, &status);
        package = owner.section(':', 0, 0).trimmed();
        if (status != 0 || package.isEmpty() || package.contains(' ') || basePackages().contains(package)) {
            info.insert("kind", "builtin");
            return info;
        }
        kind = "deb";
        info.insert("package", package);
        info.insert("kindText", QObject::tr("App"));
        const QStringList f = run("dpkg-query", {"-W", "-f", "${Version}\t${Installed-Size}", package}).split('\t');
        info.insert("version", f.value(0).section('-', 0, 0).section(':', -1));
        const qint64 kib = f.value(1).toLongLong();
        if (kib > 0) info.insert("sizeText", sizeText(kib * 1024));
        // What goes with it, as the helper itself works it out (the same code
        // decides what "remove" takes away): packages that need it, and
        // packages only it needed
        int planStatus = 0;
        const QString plan = run(kHelper, {"plan", package}, &planStatus);
        if (planStatus == 3) {
            info.insert("kind", "builtin");
            info.insert("reason", plan.trimmed());
            return info;
        }
        if (planStatus != 0) {
            info.insert("error", QObject::tr("Ferrix can’t work out what removing it would take away."));
        }
        QStringList needsIt, onlyIt;
        qint64 freed = 0;
        for (const QString &line : plan.split('\n', Qt::SkipEmptyParts)) {
            const QStringList f = line.split('\t');
            if (f.size() < 4) continue;
            freed += f.at(2).toLongLong() * 1024;
            if (f.at(3) == "needs-it") needsIt << f.at(0);
            else if (f.at(3) == "only-it") onlyIt << f.at(0);
        }
        info.insert("needsIt", needsIt);
        info.insert("onlyIt", onlyIt);
        info.insert("freedText", freed > 0 ? sizeText(freed) : QString());
        info.insert("admin", administrator());
        info.insert("needsAdmin", true);
    }
    info.insert("kind", kind);
    const QStringList data = dataFolders(app, package, kind);
    qint64 dataBytes = 0;
    for (const QString &d : data) dataBytes += folderSize(d);
    info.insert("dataFolders", data);
    info.insert("dataText", data.isEmpty() ? QString() : sizeText(dataBytes));
    return info;
}
}   // namespace

Uninstaller::Uninstaller(QObject *parent) : QObject(parent) { s_instance = this; }

Uninstaller *Uninstaller::instance() { return s_instance; }

void Uninstaller::setState(const QString &s, const QString &error)
{
    m_state = s;
    m_error = error;
    emit changed();
}

void Uninstaller::ask(const QString &appId, const QString &from)
{
    if (m_state == "busy") return;   // one at a time
    ShellController *shell = ShellController::instance();
    const QVariantMap app = shell ? shell->app(appId) : QVariantMap();
    if (app.isEmpty()) return;
    shell->closePanels();
    const int generation = ++m_generation;
    m_info = {{"appId", appId}, {"name", app.value("name")}, {"icon", app.value("icon")}, {"from", from}};
    m_doneText.clear();
    setState("loading");
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher, generation] {
        watcher->deleteLater();
        if (generation != m_generation || m_state != "loading") return;
        m_info = watcher->result();
        setState(m_info.value("kind").toString() == "builtin" ? "builtin" : "ask");
    });
    watcher->setFuture(QtConcurrent::run(lookUp, app, from));
}

void Uninstaller::confirm(const QString &password, bool deleteData)
{
    if (m_state != "ask") return;
    m_deleteData = deleteData;
    const bool needsAdmin = m_info.value("needsAdmin").toBool();
    if (needsAdmin && password.isEmpty()) {
        setState("ask", tr("Type the password first."));
        return;
    }
    AdminAgent *agent = AdminAgent::instance();
    // A wrong password earlier: the request is still waiting for another
    if (m_process && agent) {
        if (agent->retryPrepared(password)) setState("busy");
        return;
    }
    if (needsAdmin && (!agent || !agent->registered())) {
        setState("ask", tr("Ferrix can’t ask for passwords in this session, so nothing was removed."));
        return;
    }
    if (needsAdmin) agent->prepare(kAction, password);
    setState("busy");
    runRemoval();
}

void Uninstaller::runRemoval()
{
    const QString kind = m_info.value("kind").toString();
    if (kind == "local") {
        const QString path = m_info.value("path").toString();
        if (!QFile::moveToTrash(path)) { removed(false, tr("Couldn’t move its entry to the Trash.")); return; }
        // An app of yours that the entry started goes with it: one Ferrix's
        // installer put in ~/Applications, or a program in your home folder
        const QString appFile = m_info.value("appFile").toString();
        if (!appFile.isEmpty() && QFileInfo(appFile).isFile()) QFile::moveToTrash(appFile);
        const QString exec = m_info.value("exec").toString();
        if (exec.startsWith(QDir::homePath() + "/") && QFileInfo(exec).isFile()) QFile::moveToTrash(exec);
        removed(true, {});
        return;
    }
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    AdminAgent *agent = AdminAgent::instance();
    QMetaObject::Connection failed;
    if (agent)
        failed = connect(agent, &AdminAgent::preparedFailed, this, [this](const QString &why) {
            if (m_state == "busy") setState("ask", why);
        });
    connect(m_process, &QProcess::finished, this, [this, failed](int code, QProcess::ExitStatus status) {
        disconnect(failed);
        const QString out = QString::fromUtf8(m_process->readAll()).trimmed();
        m_process->deleteLater();
        m_process = nullptr;
        if (AdminAgent *a = AdminAgent::instance()) a->unprepare();
        if (m_state.isEmpty()) return;   // cancelled
        if (status == QProcess::NormalExit && code == 0) { removed(true, {}); return; }
        if (code == 126) { removed(false, tr("Nothing was removed: the password wasn’t given.")); return; }
        if (code == 127) { removed(false, tr("Nothing was removed: the password couldn’t be checked.")); return; }
        removed(false, out.isEmpty() ? tr("Nothing was removed (error %1).").arg(code) : out.section('\n', -3));
    });
    if (kind == "flatpak") {
        const bool system = m_info.value("system").toBool();
        m_process->start("flatpak", {"uninstall", "--noninteractive", system ? "--system" : "--user", m_info.value("appId").toString()});
    } else {
        m_process->start("pkexec", {kHelper, "remove", m_info.value("package").toString()});
    }
}

void Uninstaller::removed(bool ok, const QString &message)
{
    if (!ok) {
        setState("ask", message);
        return;
    }
    const QString name = m_info.value("name").toString();
    const QStringList data = m_info.value("dataFolders").toStringList();
    QStringList notes;
    const QString freed = m_info.value("freedText").toString();
    if (!freed.isEmpty()) notes << tr("%1 freed.").arg(freed);
    if (!data.isEmpty()) {
        if (m_deleteData) {
            for (const QString &d : data) QFile::moveToTrash(d);
            notes << tr("Its settings and data are in the Trash.");
        } else {
            notes << tr("Your %1 settings are still in your home folder.").arg(name);
        }
    }
    m_doneText = notes.join(' ');
    if (ShellController *shell = ShellController::instance()) {
        const QString id = m_info.value("appId").toString();
        QStringList pinned = shell->pinned();
        if (pinned.removeAll(id)) shell->setPinned(pinned);
        shell->reloadApps();
    }
    setState("done");
}

void Uninstaller::cancel()
{
    if (m_state == "busy") return;   // the password is being checked, or the app removed
    ++m_generation;
    const bool waiting = m_process != nullptr;
    setState("");
    if (waiting) {
        // A wrong password left the request open: close it, which ends pkexec
        if (AdminAgent *a = AdminAgent::instance()) a->cancel();
    }
}

void Uninstaller::dismiss()
{
    if (m_state == "done" || m_state == "builtin") setState("");
}
