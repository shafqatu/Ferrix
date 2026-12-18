#include "folder.h"

#include "loader.h"
#include "meta.h"

#include <QCollator>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QtConcurrent>
#include <algorithm>
#include <utility>
#include <sys/xattr.h>

namespace Pictures
{
namespace
{
// Files' colour words → the dot's colour key (the QML picks the theme's shade)
QString colourTag(const QString &path)
{
    static const QStringList colours{"red", "orange", "yellow", "green", "blue", "purple", "gray"};
    char buf[512];
    const ssize_t n = ::getxattr(QFile::encodeName(path).constData(), "user.xdg.tags", buf, sizeof buf);
    if (n <= 0) return {};
    for (const QString &t : QString::fromUtf8(buf, int(n)).split(',', Qt::SkipEmptyParts)) {
        const QString w = t.trimmed().toLower();
        if (colours.contains(w)) return w;
    }
    return {};
}

bool isVideo(const QString &path)
{
    static const QStringList kinds{"mp4", "m4v", "mov", "mkv", "webm", "avi", "3gp", "mts", "m2ts"};
    return kinds.contains(QFileInfo(path).suffix().toLower());
}

// The badge on a tile: the kind when it isn't an everyday JPEG or PNG
QString badgeFor(const QString &suffix)
{
    static const QHash<QString, QString> b{
        {"heic", "HEIC"}, {"heif", "HEIF"}, {"hif", "HEIF"}, {"avif", "AVIF"}, {"jxl", "JXL"}, {"webp", "WEBP"}, {"gif", "GIF"},
        {"apng", "APNG"}, {"tif", "TIFF"}, {"tiff", "TIFF"}, {"svg", "SVG"}, {"svgz", "SVG"}, {"psd", "PSD"}, {"psb", "PSD"},
        {"xcf", "XCF"}, {"kra", "KRA"}, {"ora", "ORA"}, {"exr", "EXR"}, {"hdr", "HDR"}, {"jp2", "JP2"}, {"bmp", "BMP"},
        {"ico", "ICO"}, {"tga", "TGA"}, {"dds", "DDS"}, {"qoi", "QOI"}, {"pcx", "PCX"}};
    if (isRaw("x." + suffix)) return QStringLiteral("RAW");
    return b.value(suffix);
}
}

FolderModel::FolderModel(QObject *parent) : QAbstractListModel(parent)
{
    m_rescan.setSingleShot(true);
    m_rescan.setInterval(400);
    connect(&m_rescan, &QTimer::timeout, this, &FolderModel::scan);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_rescan, qOverload<>(&QTimer::start));
    connect(&m_dates, &QFutureWatcher<QList<QPair<QString, QDateTime>>>::finished, this, [this] {
        if (m_dates.isCanceled()) return;
        const auto found = m_dates.result();
        QHash<QString, QDateTime> byPath;
        for (const auto &[p, d] : found) byPath.insert(p, d);
        for (Item &it : m_items) {
            if (!byPath.contains(it.path)) continue;
            const QDateTime d = byPath.value(it.path);
            if (d.isValid()) it.taken = d;
            it.takenRead = true;
        }
        if (m_sortBy == QLatin1String("taken")) {
            beginResetModel();
            sort();
            endResetModel();
            emit reordered();
        }
    });
}

int FolderModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());
}

QHash<int, QByteArray> FolderModel::roleNames() const
{
    return {{PathRole, "path"}, {NameRole, "name"}, {BadgeRole, "badge"}, {KindRole, "kind"}, {TagRole, "tag"},
            {TakenRole, "taken"}, {BytesRole, "bytes"}, {SuffixRole, "suffix"}};
}

QVariant FolderModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size()) return {};
    const Item &it = m_items.at(index.row());
    switch (role) {
    case PathRole: return it.path;
    case NameRole: return it.name;
    case BadgeRole: return it.badge;
    case KindRole: return it.kind;
    case TagRole: return it.tag;
    case TakenRole: return it.taken;
    case BytesRole: return it.bytes;
    case SuffixRole: return it.suffix;
    }
    return {};
}

QString FolderModel::folderName() const
{
    return m_folder.isEmpty() ? m_title : QDir(m_folder).dirName();
}

FolderModel::Item FolderModel::itemFor(const QString &path) const
{
    const QFileInfo fi(path);
    Item it;
    it.path = fi.absoluteFilePath();
    it.name = fi.fileName();
    it.suffix = fi.suffix().toLower();
    it.badge = badgeFor(it.suffix);
    it.kind = kindName(path);
    it.tag = colourTag(path);
    it.bytes = fi.size();
    it.modified = fi.lastModified();
    it.taken = it.modified;
    return it;
}

void FolderModel::setFolder(const QString &folder)
{
    const QString f = QDir(folder).absolutePath();
    if (f == m_folder) return;
    if (!m_folder.isEmpty()) m_watcher.removePath(m_folder);
    if (!m_sortBefore.isEmpty()) { m_sortBy = std::exchange(m_sortBefore, QString()); emit sortChanged(); }
    m_title.clear();
    m_folder = f;
    m_watcher.addPath(m_folder);
    emit folderChanged();
    scan();
}

void FolderModel::setList(const QString &title, const QStringList &paths)
{
    if (!m_folder.isEmpty()) m_watcher.removePath(m_folder);
    m_rescan.stop();
    m_dates.cancel();
    m_folder.clear();
    m_title = title;
    if (m_sortBefore.isEmpty()) m_sortBefore = m_sortBy;
    m_sortBy = QStringLiteral("found");
    QList<Item> items;
    for (const QString &p : paths)
        if (QFileInfo(p).isFile() && isPicture(p)) items.append(itemFor(p));
    beginResetModel();
    m_items = items;
    m_videos = 0;
    endResetModel();
    emit folderChanged();
    emit sortChanged();
    emit countChanged();
    emit reordered();
    readDates();
}

void FolderModel::scan()
{
    if (m_folder.isEmpty()) return;
    QList<Item> items;
    int videos = 0;
    const QFileInfoList list = QDir(m_folder).entryInfoList(QDir::Files | QDir::Readable, QDir::NoSort);
    for (const QFileInfo &fi : list) {
        if (fi.fileName().startsWith('.')) continue;
        if (isVideo(fi.filePath())) { ++videos; continue; }
        if (!isPicture(fi.filePath())) continue;
        // Dates already read survive a rescan
        Item it = itemFor(fi.filePath());
        for (const Item &old : std::as_const(m_items))
            if (old.path == it.path && old.takenRead && old.modified == it.modified) { it.taken = old.taken; it.takenRead = true; break; }
        items.append(it);
    }
    beginResetModel();
    m_items = items;
    m_videos = videos;
    sort();
    endResetModel();
    emit countChanged();
    emit reordered();
    readDates();
}

void FolderModel::readDates()
{
    QStringList todo;
    for (const Item &it : std::as_const(m_items))
        if (!it.takenRead) todo << it.path;
    if (todo.isEmpty()) return;
    m_dates.cancel();
    m_dates.setFuture(QtConcurrent::run([todo] {
        QList<QPair<QString, QDateTime>> out;
        for (const QString &p : todo) out.append({p, readDetails(p).taken});
        return out;
    }));
}

void FolderModel::sort()
{
    if (m_sortBy == QLatin1String("found")) return;   // as they were found
    QCollator coll;
    coll.setNumericMode(true);
    coll.setCaseSensitivity(Qt::CaseInsensitive);
    const QString by = m_sortBy;
    std::stable_sort(m_items.begin(), m_items.end(), [&](const Item &a, const Item &b) {
        int c = 0;
        if (by == QLatin1String("taken")) c = a.taken < b.taken ? -1 : b.taken < a.taken ? 1 : 0;
        else if (by == QLatin1String("modified")) c = a.modified < b.modified ? -1 : b.modified < a.modified ? 1 : 0;
        else if (by == QLatin1String("size")) c = a.bytes < b.bytes ? -1 : b.bytes < a.bytes ? 1 : 0;
        else if (by == QLatin1String("kind")) c = coll.compare(a.kind, b.kind);
        if (c == 0) c = coll.compare(a.name, b.name);
        return m_desc ? c > 0 : c < 0;
    });
}

void FolderModel::setSortBy(const QString &s)
{
    if (s == m_sortBy) return;
    m_sortBy = s;
    beginResetModel();
    sort();
    endResetModel();
    emit sortChanged();
    emit reordered();
}

void FolderModel::setDescending(bool d)
{
    if (d == m_desc) return;
    m_desc = d;
    beginResetModel();
    sort();
    endResetModel();
    emit sortChanged();
    emit reordered();
}

int FolderModel::indexOf(const QString &path) const
{
    const QString abs = QFileInfo(path).absoluteFilePath();
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items[i].path == abs) return i;
    return -1;
}

QString FolderModel::pathAt(int i) const
{
    return i >= 0 && i < m_items.size() ? m_items[i].path : QString();
}

QString FolderModel::nameAt(int i) const
{
    return i >= 0 && i < m_items.size() ? m_items[i].name : QString();
}

QStringList FolderModel::paths() const
{
    QStringList out;
    for (const Item &it : m_items) out << it.path;
    return out;
}

void FolderModel::renamed(const QString &from, const QString &to)
{
    const int i = indexOf(from);
    if (i < 0) return;
    Item it = itemFor(to);
    it.taken = m_items[i].taken;
    it.takenRead = m_items[i].takenRead;
    beginResetModel();
    m_items[i] = it;
    sort();
    endResetModel();
    emit reordered();
}

void FolderModel::removed(const QString &path)
{
    const int i = indexOf(path);
    if (i < 0) return;
    beginRemoveRows({}, i, i);
    m_items.removeAt(i);
    endRemoveRows();
    emit countChanged();
}

void FolderModel::added(const QString &path)
{
    if (QFileInfo(path).absolutePath() != m_folder || indexOf(path) >= 0 || !isPicture(path)) return;
    beginResetModel();
    m_items.append(itemFor(path));
    sort();
    endResetModel();
    emit countChanged();
    emit reordered();
    readDates();
}
}
