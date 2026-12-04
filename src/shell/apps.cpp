#include "apps.h"
#include "launchtoken.h"
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QTextStream>
#include <QDebug>

QVariantMap AppEntry::toMap() const
{
    return {{"id", id}, {"name", name}, {"comment", comment}, {"icon", icon},
            {"categories", categories}, {"terminal", terminal}, {"path", path},
            {"exec", exec.value(0)}, {"wmClass", wmClass},
            {"box", box}, {"boxLetter", boxLetter}, {"boxHue", boxHue}};
}

Apps::Apps(QObject *parent) : QObject(parent) { reload(); }

static QString localized(const QHash<QString, QString> &kv, const QString &key)
{
    const QString lang = QLocale::system().name();          // en_US
    const QString shortLang = lang.section('_', 0, 0);       // en
    for (const QString &k : {key + "[" + lang + "]", key + "[" + shortLang + "]", key})
        if (kv.contains(k)) return kv.value(k);
    return {};
}

// Entries Ferrix keeps out of the launcher: helpers that an app installs for
// itself (servers, preference dialogs) rather than things people open. One
// desktop id per line; users can add their own in ~/.config/ferrix/hidden-apps.
static QSet<QString> hiddenIds()
{
    QSet<QString> ids;
    for (const QString &path : {QString("/usr/share/ferrix/hidden-apps"),
                                QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/ferrix/hidden-apps"}) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
        for (const QString &line : QString::fromUtf8(f.readAll()).split('\n')) {
            const QString t = line.trimmed();
            if (!t.isEmpty() && !t.startsWith('#')) ids.insert(t);
        }
    }
    return ids;
}

void Apps::readDir(const QString &dir, const QString &prefix)
{
    static const QSet<QString> hidden = hiddenIds();
    QDir d(dir);
    for (const QFileInfo &fi : d.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (fi.isDir()) { readDir(fi.filePath(), prefix + fi.fileName() + "-"); continue; }
        if (!fi.fileName().endsWith(".desktop")) continue;
        const QString id = prefix + fi.completeBaseName();
        if (m_byId.contains(id)) continue;   // earlier directories win (user over system)

        QFile f(fi.filePath());
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
        QTextStream in(&f);
        QHash<QString, QString> kv;
        bool inEntry = false;
        while (!in.atEnd()) {
            const QString line = in.readLine().trimmed();
            if (line.startsWith('[')) { inEntry = (line == "[Desktop Entry]"); continue; }
            if (!inEntry || line.isEmpty() || line.startsWith('#')) continue;
            const int eq = line.indexOf('=');
            if (eq > 0) kv.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
        }
        if (kv.value("Type", "Application") != "Application") continue;
        if (kv.value("NoDisplay") == "true" || kv.value("Hidden") == "true") continue;
        if (hidden.contains(id)) continue;   // Ferrix's curated list, see /usr/share/ferrix/hidden-apps
        if (kv.contains("OnlyShowIn")) {
            const QStringList only = kv.value("OnlyShowIn").split(';', Qt::SkipEmptyParts);
            if (!only.contains("Ferrix")) continue;
        }
        if (kv.value("NotShowIn").split(';', Qt::SkipEmptyParts).contains("Ferrix")) continue;
        if (kv.contains("TryExec")) {
            const QString t = kv.value("TryExec");
            if (QStandardPaths::findExecutable(t).isEmpty() && !QFile::exists(t)) continue;
        }
        AppEntry e;
        e.id = id;
        e.path = fi.filePath();
        e.name = localized(kv, "Name");
        e.comment = localized(kv, "Comment");
        e.icon = kv.value("Icon");
        e.wmClass = kv.value("StartupWMClass");
        e.categories = kv.value("Categories").split(';', Qt::SkipEmptyParts);
        e.terminal = kv.value("Terminal") == "true";
        e.box = kv.value("X-Ferrix-Box");
        e.boxLetter = kv.value("X-Ferrix-Box-Letter").left(1);
        e.boxHue = kv.value("X-Ferrix-Box-Hue");
        // Exec: drop field codes (%f %u %F %U %i %c %k and friends), keep quoting.
        QString exec = kv.value("Exec");
        exec.replace(QRegularExpression("%[fFuUdDnNickvm]"), "");
        e.exec = QProcess::splitCommand(exec.simplified());
        if (e.exec.isEmpty() || e.name.isEmpty()) continue;
        m_byId.insert(id, m_entries.size());
        m_entries.append(e);
    }
}

void Apps::reload()
{
    m_entries.clear();
    m_byId.clear();
    for (const QString &base : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation))
        readDir(base);
    std::sort(m_entries.begin(), m_entries.end(),
              [](const AppEntry &a, const AppEntry &b) { return a.name.localeAwareCompare(b.name) < 0; });
    m_byId.clear();
    for (int i = 0; i < m_entries.size(); ++i) m_byId.insert(m_entries[i].id, i);
    emit changed();
}

const AppEntry *Apps::byId(const QString &id) const
{
    const int i = m_byId.value(id, -1);
    return i >= 0 ? &m_entries[i] : nullptr;
}

const AppEntry *Apps::forAppId(const QString &appId) const
{
    if (appId.isEmpty()) return nullptr;
    if (const AppEntry *e = byId(appId)) return e;
    const QString lower = appId.toLower();
    const AppEntry *best = nullptr;
    for (const AppEntry &e : m_entries) {
        if (e.id.compare(appId, Qt::CaseInsensitive) == 0) return &e;
        if (!e.wmClass.isEmpty() && e.wmClass.compare(appId, Qt::CaseInsensitive) == 0) return &e;
        const QString exe = QFileInfo(e.exec.value(0)).fileName().toLower();
        if (exe == lower) best = &e;
        else if (!best && (e.id.toLower().endsWith("." + lower) || lower.endsWith("." + e.id.toLower()))) best = &e;
    }
    return best;
}

bool Apps::launchCommand(const QStringList &argv, const QString &unitHint) const
{
    if (argv.isEmpty()) return false;
    QString unit = unitHint;
    unit.replace(QRegularExpression("[^A-Za-z0-9_.-]"), "-");
    unit = QString("app-ferrix-%1-%2").arg(unit).arg(QRandomGenerator::global()->bounded(100000, 999999));
    // The person's click or key: the app, or its copy that is already open,
    // comes forward with it (src/common/activation.h)
    const QString token = ferrix::launchToken();
    const QString systemdRun = QStandardPaths::findExecutable("systemd-run");
    if (!systemdRun.isEmpty()) {
        QStringList args{"--user", "--quiet", "--collect", "--same-dir",
                         "--unit=" + unit, "--slice=app.slice", "--property=ExitType=cgroup"};
        if (!token.isEmpty()) args << "--setenv=XDG_ACTIVATION_TOKEN=" + token;
        args << "--";
        args += argv;
        QProcess p;
        p.start(systemdRun, args);
        if (p.waitForFinished(3000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) return true;
        qWarning() << "ferrix-shell: systemd-run failed, starting directly:" << p.readAllStandardError();
    }
    QProcess direct;
    direct.setProgram(argv.first());
    direct.setArguments(argv.mid(1));
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.remove("XDG_ACTIVATION_TOKEN");
    if (!token.isEmpty()) env.insert("XDG_ACTIVATION_TOKEN", token);
    direct.setProcessEnvironment(env);
    return direct.startDetached();
}

bool Apps::launch(const AppEntry &app, const QStringList &extraArgs) const
{
    QStringList argv = app.exec + extraArgs;
    if (app.terminal) {
        // Terminal apps run in Ferrix Terminal (foot if it's missing)
        QString term = QStandardPaths::findExecutable("ferrix-terminal");
        if (term.isEmpty()) term = QStandardPaths::findExecutable("foot");
        if (!term.isEmpty()) argv = QStringList{term, term.endsWith("foot") ? "--" : "-e"} + argv;
    }
    return launchCommand(argv, app.id);
}
