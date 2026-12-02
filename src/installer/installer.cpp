#include "installer.h"
#include "installedpackages.h"

#include "opener.h"
#include "packageinfo.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtConcurrent/QtConcurrentRun>

#include <pwd.h>
#include <stdio.h>
#include <unistd.h>

namespace
{
const char *kHelper = "/usr/libexec/ferrix/ferrix-software-helper";

QString s_path;
bool s_askNow = false;
QString s_show;

// A file name for the app in ~/Applications: its name, without anything a
// shell or a desktop entry would read specially
QString fileNameFor(const QString &name)
{
    QString out;
    for (const QChar c : name) {
        if (c.isLetterOrNumber() || c == u' ' || c == u'.' || c == u'-' || c == u'_' || c == u'+' || c == u'(' || c == u')') out += c;
        else out += u'-';
    }
    out = out.trimmed();
    while (out.startsWith(u'.')) out.remove(0, 1);
    return out.isEmpty() ? QStringLiteral("App") : out.left(100);
}

// A quoted argument in a desktop entry's Exec= (the spec's quoting, then its string escapes)
QString execQuoted(const QString &arg)
{
    QString q;
    for (const QChar c : arg) {
        if (c == u'"' || c == u'`' || c == u'$' || c == u'\\') q += u'\\';
        q += c;
    }
    q.replace(u'\\', QStringLiteral("\\\\"));
    return u'"' + q + u'"';
}

// Copy a single-file app into ~/Applications and add its entry. Returns "" or what went wrong.
QString copyApp(const QString &source, const QString &name, const QString &appId, std::atomic<double> *copied)
{
    const QString dir = ferrix::userAppsFolder();
    if (!QFileInfo(dir).isDir()) {
        if (!QDir().mkpath(dir)) return QCoreApplication::translate("Installer", "Couldn’t make the Applications folder in your home folder.");
        QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner | QFileDevice::ReadGroup
                                       | QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::ExeOther);
    }
    const QString target = dir + u'/' + fileNameFor(name) + QStringLiteral(".AppImage");
    const QString part = dir + QStringLiteral("/.") + fileNameFor(name) + QStringLiteral(".AppImage.part");
    QFile in(source), out(part);
    if (!in.open(QIODevice::ReadOnly)) return QCoreApplication::translate("Installer", "Couldn’t read the package.");
    QFile::remove(part);
    if (!out.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return QCoreApplication::translate("Installer", "Couldn’t write into your Applications folder.");
    const qint64 total = qMax<qint64>(1, in.size());
    qint64 done = 0;
    QByteArray buf;
    while (!(buf = in.read(1 << 20)).isEmpty()) {
        if (out.write(buf) != buf.size()) {
            out.close();
            QFile::remove(part);
            return QCoreApplication::translate("Installer", "There isn’t enough space to copy it.");
        }
        done += buf.size();
        copied->store(double(done) / double(total));
    }
    out.close();
    QFile::setPermissions(part, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner | QFileDevice::ReadGroup
                                    | QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::ExeOther);
    if (::rename(QFile::encodeName(part).constData(), QFile::encodeName(target).constData()) != 0) {
        QFile::remove(part);
        return QCoreApplication::translate("Installer", "Couldn’t put it in your Applications folder.");
    }

    // Single-file apps mount themselves with FUSE; without it they can still
    // run by unpacking themselves first (slower to start)
    const bool fuse = !QStandardPaths::findExecutable(QStringLiteral("fusermount3")).isEmpty()
                   || !QStandardPaths::findExecutable(QStringLiteral("fusermount")).isEmpty();
    const QString exec = (fuse ? QString() : QStringLiteral("env APPIMAGE_EXTRACT_AND_RUN=1 ")) + execQuoted(target) + QStringLiteral(" %U");
    QString entryName = name;
    entryName.replace(u'\n', u' ');
    const QString entry = QStringLiteral("[Desktop Entry]\n"
                                         "Type=Application\n"
                                         "Name=%1\n"
                                         "Exec=%2\n"
                                         "TryExec=%3\n"
                                         "Icon=application-x-executable\n"
                                         "Terminal=false\n"
                                         "Categories=Utility;\n"
                                         "X-Ferrix-Installed=appimage\n"
                                         "X-Ferrix-File=%3\n")
                              .arg(entryName, exec, target);
    const QString entries = ferrix::userEntriesFolder();
    QDir().mkpath(entries);
    QSaveFile f(entries + u'/' + appId + QStringLiteral(".desktop"));
    if (!f.open(QIODevice::WriteOnly) || f.write(entry.toUtf8()) < 0 || !f.commit())
        return QCoreApplication::translate("Installer", "Couldn’t add it to Applications.");
    QFile::setPermissions(f.fileName(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther);
    copied->store(1.0);
    return {};
}
}   // namespace

void Installer::setStart(const QString &path, bool askNow, const QString &show)
{
    s_path = path;
    s_askNow = askNow;
    s_show = show;
}

Installer::Installer(QObject *parent) : QObject(parent)
{
    m_path = QFileInfo(s_path).absoluteFilePath();
    // What's known at once (the cache, or a guess from the file's name),
    // then the package read in full in the background
    m_info = ferrix::cachedPackageInfo(m_path).toMap();
    m_info.insert(QStringLiteral("checked"), false);
    m_state = s_askNow ? QStringLiteral("ask") : QStringLiteral("package");
    auto *watcher = new QFutureWatcher<ferrix::PackageInfo>(this);
    connect(watcher, &QFutureWatcher<ferrix::PackageInfo>::finished, this, [this, watcher] {
        watcher->deleteLater();
        const ferrix::PackageInfo p = watcher->result();
        m_info = p.toMap();
        m_info.insert(QStringLiteral("checked"), true);
        m_info.insert(QStringLiteral("sha256"), p.sha256);
        // Test hooks for snapshots of the later steps
        if (s_show == QStringLiteral("busy")) {
            m_state = QStringLiteral("busy");
            m_progress = tr("Copying %1 into place…").arg(p.name);
            m_fraction = 0.45;
        } else if (s_show == QStringLiteral("done")) {
            m_state = QStringLiteral("done");
        } else if (s_show == QStringLiteral("error") && m_state == QStringLiteral("ask")) {
            m_error = tr("Nothing was installed: the password wasn’t given.");
        }
        emit changed();
        // Tests: answer the question for an app that installs just for you
        // (never for one that needs an administrator)
        if (s_show == QStringLiteral("yes-for-me") && m_state == QStringLiteral("ask") && p.forMe && !p.forEveryone) install(false);
    });
    watcher->setFuture(QtConcurrent::run(ferrix::checkPackage, m_path));

    m_poll.setInterval(100);
    connect(&m_poll, &QTimer::timeout, this, [this] {
        const double f = m_copied.load();
        if (f != m_fraction) {
            m_fraction = f;
            emit changed();
        }
    });
}

bool Installer::startedAsking() const { return s_askNow; }

QString Installer::userName() const
{
    const passwd *pw = getpwuid(getuid());
    if (!pw) return {};
    const QString gecos = QString::fromUtf8(pw->pw_gecos).section(u',', 0, 0).trimmed();
    return gecos.isEmpty() ? QString::fromUtf8(pw->pw_name) : gecos;
}

void Installer::setState(const QString &s, const QString &error)
{
    m_state = s;
    m_error = error;
    emit changed();
}

void Installer::ask()
{
    if (m_state == QStringLiteral("package")) setState(QStringLiteral("ask"));
}

void Installer::back()
{
    if (m_state != QStringLiteral("ask")) return;
    if (s_askNow) QCoreApplication::quit();   // the question was all this window was for
    else setState(QStringLiteral("package"));
}

void Installer::install(bool forEveryone)
{
    if (m_state != QStringLiteral("ask") || !m_info.value(QStringLiteral("checked")).toBool()
        || !m_info.value(QStringLiteral("canInstall")).toBool())
        return;
    const QString kind = m_info.value(QStringLiteral("kind")).toString();
    if (forEveryone && !m_info.value(QStringLiteral("forEveryone")).toBool()) return;
    if (!forEveryone && !m_info.value(QStringLiteral("forMe")).toBool()) return;
    m_error.clear();
    if (kind == QStringLiteral("deb")) installSystem();
    else if (kind == QStringLiteral("appimage")) installForMe();
    else if (kind == QStringLiteral("flatpak")) installFlatpak();
}

void Installer::installSystem()
{
    if (!QFileInfo(QString::fromLatin1(kHelper)).isExecutable()) {
        setState(QStringLiteral("ask"), tr("Ferrix’s installer helper is missing, so nothing was installed."));
        return;
    }
    const QString name = m_info.value(QStringLiteral("name")).toString();
    m_output.clear();
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::readyRead, this, &Installer::readHelperOutput);
    connect(m_process, &QProcess::finished, this, [this, name](int code, QProcess::ExitStatus status) {
        readHelperOutput();
        m_process->deleteLater();
        m_process = nullptr;
        QStringList lines;
        for (const QByteArray &l : m_output.split('\n'))
            if (!l.trimmed().isEmpty() && !l.startsWith("step ") && !l.startsWith("installed ")) lines << QString::fromUtf8(l.trimmed());
        const QString said = lines.mid(qMax(0, lines.size() - 3)).join(u'\n');
        if (status == QProcess::NormalExit && code == 0) finished(true, {});
        else if (code == 126) finished(false, tr("Nothing was installed: the password wasn’t given."));
        else if (code == 127) finished(false, tr("Nothing was installed: the password couldn’t be checked."));
        else if (code == 3) finished(false, said.isEmpty() ? tr("Ferrix refused to install %1.").arg(name) : said);
        else if (code == 4) finished(false, tr("%1 couldn’t be installed.").arg(name) + (said.isEmpty() ? QString() : u'\n' + said));
        else finished(false, tr("Nothing was installed (error %1).").arg(code));
    });
    m_progress = tr("Waiting for an administrator’s password…");
    m_fraction = -1;
    m_doneAppId = m_info.value(QStringLiteral("hasApp")).toBool() ? m_info.value(QStringLiteral("appId")).toString() : QString();
    setState(QStringLiteral("busy"));
    m_process->start(QStringLiteral("pkexec"), {QString::fromLatin1(kHelper), QStringLiteral("install"), m_path,
                                                m_info.value(QStringLiteral("sha256")).toString()});
}

void Installer::readHelperOutput()
{
    if (!m_process) return;
    m_output += m_process->readAll();
    const QString name = m_info.value(QStringLiteral("name")).toString();
    QString progress = m_progress;
    for (const QByteArray &l : m_output.split('\n')) {
        if (l == "step checking") progress = tr("Checking the package…");
        else if (l == "step unpacking") progress = tr("Copying %1 into place…").arg(name);
        else if (l == "step configuring") progress = tr("Setting %1 up…").arg(name);
    }
    if (progress != m_progress) {
        m_progress = progress;
        emit changed();
    }
}

void Installer::installForMe()
{
    const QString name = m_info.value(QStringLiteral("name")).toString();
    const QString appId = m_info.value(QStringLiteral("appId")).toString();
    m_copied.store(0);
    m_fraction = 0;
    m_progress = tr("Copying %1 into Applications…").arg(name);
    m_doneAppId = appId;
    setState(QStringLiteral("busy"));
    m_poll.start();
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher] {
        watcher->deleteLater();
        m_poll.stop();
        const QString why = watcher->result();
        finished(why.isEmpty(), why);
    });
    watcher->setFuture(QtConcurrent::run(copyApp, m_path, name, appId, &m_copied));
}

void Installer::installFlatpak()
{
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        const QString out = QString::fromUtf8(m_process->readAll()).trimmed();
        m_process->deleteLater();
        m_process = nullptr;
        if (status == QProcess::NormalExit && code == 0) finished(true, {});
        else finished(false, out.isEmpty() ? tr("Nothing was installed (error %1).").arg(code) : out.section(u'\n', -2));
    });
    m_progress = tr("Installing %1…").arg(m_info.value(QStringLiteral("name")).toString());
    m_fraction = -1;
    m_doneAppId.clear();
    setState(QStringLiteral("busy"));
    QFile f(m_path);
    const bool ref = f.open(QIODevice::ReadOnly) && f.read(256).contains("[Flatpak Ref]");
    m_process->start(QStringLiteral("flatpak"), {QStringLiteral("install"), QStringLiteral("--user"), QStringLiteral("--noninteractive"),
                                                 ref ? QStringLiteral("--from") : QStringLiteral("--bundle"), m_path});
}

void Installer::finished(bool ok, const QString &message)
{
    if (ok) {
        m_progress.clear();
        // Remembered, so Files shows the package as installed and Ferrix later
        // offers to move it to the Trash
        ferrix::rememberInstalled(m_path, m_info.value(QStringLiteral("name")).toString(),
                                  m_doneAppId.isEmpty() ? m_info.value(QStringLiteral("appId")).toString() : m_doneAppId);
        setState(QStringLiteral("done"));
    } else {
        setState(QStringLiteral("ask"), message);
    }
}

bool Installer::openApp()
{
    const QString id = m_doneAppId.isEmpty() && m_state == QStringLiteral("done") ? m_info.value(QStringLiteral("appId")).toString() : m_doneAppId;
    if (id.isEmpty()) return false;
    return ferrix::launchApp(id);
}
