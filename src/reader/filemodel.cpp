#include "filemodel.h"

#include <QCollator>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QStandardPaths>

namespace
{
QString kindOfSuffix(const QString &suffix)
{
    const QString s = suffix.toLower();
    if (s == "pdf") return QStringLiteral("pdf");
    if (s == "md" || s == "markdown" || s == "mdown" || s == "mkd") return QStringLiteral("markdown");
    if (s == "epub") return QStringLiteral("book");
    static const QStringList images{"png", "jpg", "jpeg", "webp", "bmp", "gif", "tif", "tiff"};
    if (images.contains(s)) return QStringLiteral("image");
    return {};
}
}

FileModel::FileModel(QObject *parent) : QAbstractListModel(parent) {}

int FileModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : int(m_entries.size()); }

QVariant FileModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_entries.size()) return {};
    const Entry &e = m_entries.at(index.row());
    switch (role) {
    case NameRole: return e.name;
    case PathRole: return e.path;
    case IsDirRole: return e.isDir;
    case OpenableRole: return e.openable;
    case SubRole: return e.sub;
    case KindRole: return e.kind;
    }
    return {};
}

QHash<int, QByteArray> FileModel::roleNames() const
{
    return {{NameRole, "name"}, {PathRole, "path"}, {IsDirRole, "isDir"}, {OpenableRole, "openable"}, {SubRole, "sub"}, {KindRole, "kind"}};
}

void FileModel::setPath(const QString &path)
{
    const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    if (!QFileInfo(clean).isDir()) return;
    m_path = clean;
    refresh();
}

QString FileModel::title() const
{
    if (m_path == QDir::homePath()) return tr("Home");
    if (m_path == "/") return tr("Computer");
    return QFileInfo(m_path).fileName();
}

bool FileModel::canGoUp() const { return !m_path.isEmpty() && m_path != "/"; }

void FileModel::setShowHidden(bool show)
{
    if (m_showHidden == show) return;
    m_showHidden = show;
    emit showHiddenChanged();
    refresh();
}

void FileModel::setFilter(const QString &filter)
{
    if (m_filter == filter) return;
    m_filter = filter;
    emit filterChanged();
    if (!m_path.isEmpty()) refresh();
}

bool FileModel::matches(const QString &kind) const
{
    if (m_filter == "all") return true;
    if (m_filter == "pdf") return kind == "pdf";
    if (m_filter == "insert") return kind == "pdf" || kind == "image";
    if (m_filter == "markdown") return kind == "markdown";
    if (m_filter == "images") return kind == "image";
    if (m_filter == "books") return kind == "book" || kind == "pdf";
    // Folders as the answer (Add a folder…): only folders show
    if (m_filter == "folders") return false;
    return !kind.isEmpty();
}

QVariantList FileModel::places() const
{
    QVariantList list;
    const QString home = QDir::homePath();
    list << QVariantMap{{"name", tr("Home")}, {"path", home}};
    const QList<QPair<QStandardPaths::StandardLocation, QString>> std{
        {QStandardPaths::DocumentsLocation, tr("Documents")},
        {QStandardPaths::DownloadLocation, tr("Downloads")},
        {QStandardPaths::DesktopLocation, tr("Desktop")},
        {QStandardPaths::PicturesLocation, tr("Pictures")}};
    for (const auto &[location, name] : std) {
        const QString p = QStandardPaths::writableLocation(location);
        if (p != home && QFileInfo(p).isDir()) list << QVariantMap{{"name", name}, {"path", p}};
    }
    return list;
}

void FileModel::up()
{
    if (canGoUp()) setPath(QFileInfo(m_path).path());
}

void FileModel::refresh()
{
    QDir dir(m_path);
    QDir::Filters filters = QDir::AllEntries | QDir::NoDotAndDotDot;
    if (m_showHidden) filters |= QDir::Hidden;
    const QFileInfoList infos = dir.entryInfoList(filters, QDir::NoSort);
    m_error = dir.isReadable() ? QString() : tr("You don't have permission to see what's in “%1”.").arg(title());

    const QLocale locale;
    QList<Entry> folders, files;
    for (const QFileInfo &info : infos) {
        Entry e;
        e.name = info.fileName();
        e.path = info.absoluteFilePath();
        e.isDir = info.isDir();
        if (e.isDir) {
            e.sub = tr("Folder");
            e.openable = true;
            folders << e;
            continue;
        }
        e.kind = kindOfSuffix(info.suffix());
        if (!matches(e.kind) && m_filter != "save") continue;
        e.openable = !e.kind.isEmpty() || m_filter == "all";
        e.sub = locale.formattedDataSize(info.size(), 1, QLocale::DataSizeTraditionalFormat);
        files << e;
    }
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    auto byName = [&](const Entry &a, const Entry &b) { return collator.compare(a.name, b.name) < 0; };
    std::sort(folders.begin(), folders.end(), byName);
    std::sort(files.begin(), files.end(), byName);

    beginResetModel();
    m_entries = folders + files;
    endResetModel();
    emit pathChanged();
    emit countChanged();
}

int FileModel::indexOfName(const QString &name) const
{
    for (int i = 0; i < m_entries.size(); ++i)
        if (m_entries.at(i).name == name) return i;
    return -1;
}

QString FileModel::nameAt(int row) const { return row >= 0 && row < m_entries.size() ? m_entries.at(row).name : QString(); }
QString FileModel::pathAt(int row) const { return row >= 0 && row < m_entries.size() ? m_entries.at(row).path : QString(); }
bool FileModel::isDirAt(int row) const { return row >= 0 && row < m_entries.size() && m_entries.at(row).isDir; }
bool FileModel::openableAt(int row) const { return row >= 0 && row < m_entries.size() && m_entries.at(row).openable; }

QString FileModel::checkName(const QString &raw) const
{
    const QString name = raw.trimmed();
    if (name.isEmpty()) return tr("Type a name for the file.");
    if (name == "." || name == "..") return tr("“%1” can't be used as a name.").arg(name);
    if (name.contains('/')) return tr("A name can't contain “/”.");
    if (name.toUtf8().size() > 255) return tr("That name is too long.");
    if (QFileInfo(join(name)).isDir()) return tr("There's a folder called “%1” here.").arg(name);
    if (!QFileInfo(m_path).isWritable()) return tr("You can't save in “%1”. Choose another folder.").arg(title());
    return {};
}

bool FileModel::exists(const QString &name) const { return QFileInfo::exists(join(name.trimmed())); }
QString FileModel::join(const QString &name) const { return QDir(m_path).filePath(name.trimmed()); }
