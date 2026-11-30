#include "folder.h"
#include <QCollator>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QMimeDatabase>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QUrl>
#include <algorithm>

namespace
{
// Item counts are worked out for this many subfolders; past that, "Folder".
constexpr int kMaxCountedDirs = 300;

QString kindFor(const QMimeType &mime, bool isDir)
{
    if (isDir) return "folder";
    const QString name = mime.name();
    if (name.startsWith("image/")) return "image";
    static const QStringList packages{"application/vnd.debian.binary-package", "application/x-deb",
                                      "application/x-rpm", "application/x-redhat-package-manager"};
    if (packages.contains(name)) return "pkg";
    return "doc";
}
}

FolderModel::FolderModel(QObject *parent) : QAbstractListModel(parent)
{
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(200);
    connect(&m_refresh, &QTimer::timeout, this, &FolderModel::refresh);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_refresh, qOverload<>(&QTimer::start));
}

QString FolderModel::trashFilesPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Trash/files";
}

int FolderModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_items.size();
}

QVariant FolderModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size()) return {};
    const Item &it = m_items.at(index.row());
    switch (role) {
    case NameRole: return it.name;
    case PathRole: return it.path;
    case IsDirRole: return it.isDir;
    case KindRole: return it.kind;
    case SubRole: return it.sub;
    case HiddenRole: return it.hidden;
    default: return {};
    }
}

QHash<int, QByteArray> FolderModel::roleNames() const
{
    return {{NameRole, "name"}, {PathRole, "path"}, {IsDirRole, "isDir"},
            {KindRole, "kind"}, {SubRole, "sub"}, {HiddenRole, "hidden"}};
}

void FolderModel::setPath(const QString &path)
{
    go(path, true);
}

bool FolderModel::go(const QString &path, bool record)
{
    const QFileInfo info(path);
    const QString clean = info.canonicalFilePath().isEmpty() ? QDir::cleanPath(path) : info.canonicalFilePath();
    if (!info.isDir()) {
        setError(tr("That folder isn't there any more."));
        return false;
    }
    if (!info.isReadable() || !info.isExecutable()) {
        setError(tr("You don't have permission to open “%1”.").arg(info.fileName().isEmpty() ? clean : info.fileName()));
        return false;
    }
    if (clean == m_path) {
        refresh();
        return true;
    }
    if (record && !m_path.isEmpty()) {
        m_back.append(m_path);
        m_forward.clear();
    }
    if (!m_watcher.directories().isEmpty()) m_watcher.removePaths(m_watcher.directories());
    m_path = clean;
    m_watcher.addPath(m_path);
    setError({});
    emit pathChanged();
    if (!m_filter.isEmpty()) {
        m_filter.clear();
        emit filterChanged();
    }
    refresh();
    return true;
}

void FolderModel::back()
{
    while (!m_back.isEmpty()) {
        const QString target = m_back.takeLast();
        const QString current = m_path;
        if (go(target, false)) {
            m_forward.append(current);
            emit pathChanged();
            return;
        }
    }
}

void FolderModel::forward()
{
    while (!m_forward.isEmpty()) {
        const QString target = m_forward.takeLast();
        const QString current = m_path;
        if (go(target, false)) {
            m_back.append(current);
            emit pathChanged();
            return;
        }
    }
}

bool FolderModel::canGoUp() const
{
    return !m_path.isEmpty() && m_path != "/" && !isTrash();
}

void FolderModel::up()
{
    if (canGoUp()) go(QFileInfo(m_path).path(), true);
}

bool FolderModel::isTrash() const
{
    return m_path == QDir::cleanPath(trashFilesPath());
}

QString FolderModel::title() const
{
    if (m_path.isEmpty()) return {};
    if (m_path == QDir::homePath()) return tr("Home");
    if (m_path == "/") return tr("Computer");
    if (isTrash()) return tr("Trash");
    return QFileInfo(m_path).fileName();
}

void FolderModel::setShowHidden(bool show)
{
    if (show == m_showHidden) return;
    m_showHidden = show;
    emit showHiddenChanged();
    refresh();
}

void FolderModel::setFilter(const QString &filter)
{
    if (filter == m_filter) return;
    m_filter = filter;
    emit filterChanged();
    refresh();
}

FolderModel::Item FolderModel::describe(const QFileInfo &info, int &dirsCounted) const
{
    static QMimeDatabase mimes;
    Item it;
    it.name = info.fileName();
    it.path = info.absoluteFilePath();
    it.isDir = info.isDir();
    it.hidden = info.isHidden();
    const QMimeType mime = it.isDir ? QMimeType() : mimes.mimeTypeForFile(info, QMimeDatabase::MatchExtension);
    it.kind = kindFor(mime, it.isDir);

    if (isTrash()) {
        // Where it came from, from the matching .trashinfo
        const QString infoPath = QFileInfo(trashFilesPath()).path() + "/info/" + it.name + ".trashinfo";
        QSettings trashInfo(infoPath, QSettings::IniFormat);
        const QString from = QUrl::fromPercentEncoding(trashInfo.value("Trash Info/Path").toString().toUtf8());
        if (!from.isEmpty()) {
            it.name = QFileInfo(from).fileName();
            QString dir = QFileInfo(from).path();
            if (dir.startsWith(QDir::homePath())) dir.replace(0, QDir::homePath().size(), "~");
            it.sub = tr("From %1").arg(dir);
            return it;
        }
    }

    const QLocale locale;
    if (it.isDir) {
        if (dirsCounted++ < kMaxCountedDirs) {
            const QDir::Filters f = QDir::AllEntries | QDir::NoDotAndDotDot | (m_showHidden ? QDir::Hidden : QDir::Filters());
            const int n = QDir(it.path).entryList(f).size();
            it.sub = n == 1 ? tr("1 item") : tr("%1 items").arg(locale.toString(n));
        } else {
            it.sub = tr("Folder");
        }
    } else if (it.kind == "image") {
        it.sub = tr("Image · %1").arg(locale.formattedDataSize(info.size(), 1));
    } else if (it.kind == "pkg") {
        it.sub = tr("Linux app package");
    } else {
        const QString comment = mime.isValid() && !mime.isDefault() ? mime.comment() : tr("File");
        it.sub = tr("%1 · %2").arg(comment, locale.formattedDataSize(info.size(), 1));
    }
    return it;
}

void FolderModel::refresh()
{
    if (m_path.isEmpty()) return;
    QDir dir(m_path);
    QDir::Filters filters = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System;
    if (m_showHidden) filters |= QDir::Hidden;
    QFileInfoList entries = dir.entryInfoList(filters, QDir::NoSort);

    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(entries.begin(), entries.end(), [&](const QFileInfo &a, const QFileInfo &b) {
        if (a.isDir() != b.isDir()) return a.isDir();
        return collator.compare(a.fileName(), b.fileName()) < 0;
    });

    QList<Item> items;
    int dirsCounted = 0;
    for (const QFileInfo &info : entries) {
        Item it = describe(info, dirsCounted);
        if (!m_filter.isEmpty() && !it.name.contains(m_filter, Qt::CaseInsensitive)) continue;
        items.append(it);
    }

    // Unchanged listings keep their delegates (and an open rename field).
    if (items != m_items) {
        beginResetModel();
        m_items = items;
        endResetModel();
    }
    emit contentsChanged();
}

QString FolderModel::statusText() const
{
    const QLocale locale;
    QString items = m_items.size() == 1 ? tr("1 item") : tr("%1 items").arg(locale.toString(m_items.size()));
    if (!m_filter.isEmpty()) items = tr("%1 matching “%2”").arg(items, m_filter);
    const QStorageInfo storage(m_path);
    if (!storage.isValid()) return items;
    return tr("%1 · %2 free").arg(items, locale.formattedDataSize(storage.bytesAvailable(), 0));
}

void FolderModel::setError(const QString &error)
{
    if (error == m_error) return;
    m_error = error;
    emit errorChanged();
}

int FolderModel::indexOfName(const QString &name) const
{
    for (int i = 0; i < m_items.size(); ++i)
        if (QFileInfo(m_items.at(i).path).fileName() == name) return i;
    return -1;
}

QString FolderModel::pathAt(int row) const
{
    return row >= 0 && row < m_items.size() ? m_items.at(row).path : QString();
}

bool FolderModel::isDirAt(int row) const
{
    return row >= 0 && row < m_items.size() && m_items.at(row).isDir;
}
