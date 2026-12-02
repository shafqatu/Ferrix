#include "desktop.h"
#include "packagekind.h"
#include "shell.h"

#include <QCollator>
#include <QDir>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QProcess>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QStorageInfo>

namespace
{
QString kindFor(const QFileInfo &info)
{
    if (info.isDir()) return "folder";
    static QMimeDatabase mimes;
    const QString name = mimes.mimeTypeForFile(info).name();
    if (name.startsWith("image/")) return "image";
    static const QStringList packages{"application/vnd.debian.binary-package", "application/x-deb",
                                      "application/x-rpm", "application/x-redhat-package-manager"};
    if (packages.contains(name)) return "pkg";
    return "doc";
}

QString trashFiles()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Trash/files";
}
}

DesktopModel::DesktopModel(QObject *parent) : QAbstractListModel(parent)
{
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(250);
    connect(&m_refresh, &QTimer::timeout, this, &DesktopModel::refresh);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_refresh, qOverload<>(&QTimer::start));
    // Drives come and go under /media/NAME (udisks2): look again every few
    // seconds while they're shown
    m_drivePoll.setInterval(3000);
    connect(&m_drivePoll, &QTimer::timeout, this, &DesktopModel::refresh);
    refresh();
}

QString DesktopModel::folder() const
{
    const QString home = QDir::homePath();
    const QString desktop = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    // Without xdg-user-dirs the "desktop" is the home folder itself; use ~/Desktop instead.
    return desktop.isEmpty() || desktop == home ? home + "/Desktop" : desktop;
}

int DesktopModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : m_entries.size(); }

QVariant DesktopModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_entries.size()) return {};
    const Entry &e = m_entries.at(index.row());
    switch (role) {
    case NameRole: return e.name;
    case PathRole: return e.path;
    case KindRole: return e.kind;
    case SpecialRole: return e.special;
    }
    return {};
}

QHash<int, QByteArray> DesktopModel::roleNames() const
{
    return {{NameRole, "name"}, {PathRole, "path"}, {KindRole, "kind"}, {SpecialRole, "special"}};
}

void DesktopModel::watch()
{
    const QStringList want{QDir::homePath(), folder()};
    for (const QString &p : want)
        if (QFileInfo(p).isDir() && !m_watcher.directories().contains(p)) m_watcher.addPath(p);
}

void DesktopModel::refresh()
{
    QList<Entry> list;
    if (m_showHome) list << Entry{tr("Home"), QDir::homePath(), "home", "home", {}};
    if (m_showTrash) list << Entry{tr("Trash"), trashFiles(), "trash", "trash", {}};
    // Drives that are plugged in: what udisks2 mounted for this person
    if (m_showDrives) {
        const QString user = qEnvironmentVariable("USER");
        QList<Entry> drives;
        for (const QStorageInfo &v : QStorageInfo::mountedVolumes()) {
            const QString root = v.rootPath();
            if (!v.isValid() || !v.isReady() || user.isEmpty()) continue;
            if (!root.startsWith("/media/" + user + "/") && !root.startsWith("/run/media/" + user + "/")) continue;
            const QString name = v.displayName().isEmpty() ? QFileInfo(root).fileName() : v.displayName();
            drives << Entry{name, root, "drive", "drive", QString::fromUtf8(v.device())};
        }
        std::sort(drives.begin(), drives.end(), [](const Entry &a, const Entry &b) { return a.name < b.name; });
        list += drives;
    }
    if (m_showDrives != m_drivePoll.isActive()) { if (m_showDrives) m_drivePoll.start(); else m_drivePoll.stop(); }

    QList<Entry> items;
    const QFileInfoList infos = m_showFiles ? QDir(folder()).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::NoSort) : QFileInfoList();
    for (const QFileInfo &info : infos) {
        const QString kind = kindFor(info);
        // A software package shows the app's name, never its file name
        items << Entry{kind == "pkg" ? ferrix::guessAppName(info.fileName()) : info.fileName(), info.absoluteFilePath(), kind, QString(), {}};
    }
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(items.begin(), items.end(), [&](const Entry &a, const Entry &b) {
        if ((a.kind == "folder") != (b.kind == "folder")) return a.kind == "folder";
        return collator.compare(a.name, b.name) < 0;
    });
    list += items;
    watch();
    if (list == m_entries) return;
    beginResetModel();
    m_entries = list;
    endResetModel();
    emit countChanged();
}

int DesktopModel::indexOfPath(const QString &path) const
{
    for (int i = 0; i < m_entries.size(); ++i)
        if (m_entries.at(i).path == path) return i;
    return -1;
}

QString DesktopModel::open(const QString &path) const
{
    ShellController *shell = ShellController::instance();
    if (!shell) return {};
    if (path == trashFiles()) { shell->openTrash(); return {}; }
    if (QFileInfo(path).isDir()) { shell->openFolder(path); return {}; }
    return shell->openFile(path);
}

QString DesktopModel::moveToTrash(const QStringList &paths)
{
    QStringList failed;
    for (const QString &p : paths) {
        // Only things on the desktop itself; never Home or the Trash.
        if (QFileInfo(p).path() != folder()) continue;
        if (!QFile::moveToTrash(p)) failed << QFileInfo(p).fileName();
    }
    refresh();
    return failed.isEmpty() ? QString() : tr("Couldn't move %1 to the Trash.").arg(failed.join(", "));
}

QString DesktopModel::newFolder()
{
    QDir dir(folder());
    if (!dir.exists() && !QDir().mkpath(folder())) return {};
    QString name = tr("New Folder");
    for (int n = 2; dir.exists(name); ++n) name = tr("New Folder %1").arg(n);
    if (!dir.mkdir(name)) return {};
    refresh();
    return dir.filePath(name);
}

QString DesktopModel::rename(const QString &path, const QString &newName)
{
    const QString name = newName.trimmed();
    const QFileInfo info(path);
    if (info.path() != folder()) return tr("Only things on the desktop can be renamed here.");
    if (name.isEmpty() || name == info.fileName()) return {};
    if (name == "." || name == ".." || name.contains('/')) return tr("“%1” can't be used as a name.").arg(name);
    QDir dir(folder());
    if (dir.exists(name)) return tr("There's already something called “%1” on the desktop.").arg(name);
    if (!dir.rename(info.fileName(), name)) return tr("Couldn't rename “%1”.").arg(info.fileName());
    refresh();
    return {};
}

bool DesktopModel::isSpecial(const QString &path) const
{
    const int i = indexOfPath(path);
    return i >= 0 && !m_entries.at(i).special.isEmpty();
}

QString DesktopModel::eject(const QString &path)
{
    const int i = indexOfPath(path);
    if (i < 0 || m_entries.at(i).special != "drive") return tr("That isn’t a drive.");
    const QString device = m_entries.at(i).device;
    QProcess un;
    un.start("udisksctl", {"unmount", "--block-device", device, "--no-user-interaction"});
    if (!un.waitForFinished(20000) || un.exitCode() != 0) {
        const QString why = QString::fromUtf8(un.readAllStandardError());
        return why.contains("busy", Qt::CaseInsensitive) ? tr("An app is still using the drive. Close it, then try again.")
                                                          : tr("The drive couldn’t be ejected.");
    }
    // The whole disk (sdb for sdb1): powered off, so it can be pulled out
    QString disk = device;
    disk.remove(QRegularExpression("(?<=[a-z])[0-9]+$|(?<=[0-9])p[0-9]+$"));
    QProcess::execute("udisksctl", {"power-off", "--block-device", disk, "--no-user-interaction"});
    refresh();
    return {};
}
