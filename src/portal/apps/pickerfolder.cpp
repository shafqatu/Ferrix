#include "pickerfolder.h"

#include <QDir>
#include <QFileInfo>
#include <QMimeDatabase>

PickerFolder::PickerFolder(QObject *parent) : FolderModel(parent)
{
    // Rows that come and go are drawn with their fading from the start (data()
    // decides); only a changed filter has to say so
}

void PickerFolder::setFileFilter(const QVariantMap &filter)
{
    if (filter == m_filter) return;
    m_filter = filter;
    rebuild();
}

void PickerFolder::setFoldersOnly(bool on)
{
    if (on == m_foldersOnly) return;
    m_foldersOnly = on;
    rebuild();
}

void PickerFolder::rebuild()
{
    m_globs.clear();
    m_mimes.clear();
    for (const QVariant &v : m_filter.value(QStringLiteral("rules")).toList()) {
        const QVariantMap rule = v.toMap();
        const QString pattern = rule.value(QStringLiteral("pattern")).toString().trimmed();
        if (pattern.isEmpty()) continue;
        if (rule.value(QStringLiteral("mime")).toBool()) m_mimes << pattern.toLower();
        else m_globs << QRegularExpression(QRegularExpression::wildcardToRegularExpression(pattern, QRegularExpression::UnanchoredWildcardConversion),
                                           QRegularExpression::CaseInsensitiveOption);
    }
    emit fileFilterChanged();
    if (rowCount() > 0) emit dataChanged(index(0), index(rowCount() - 1), {FadedRole});
}

bool PickerFolder::takes(const QString &name, const QString &mime) const
{
    if (m_foldersOnly) return false;
    if (m_globs.isEmpty() && m_mimes.isEmpty()) return true;
    for (const QRegularExpression &re : m_globs) {
        const QRegularExpressionMatch m = re.match(name);
        if (m.hasMatch() && m.capturedStart() == 0 && m.capturedLength() == name.size()) return true;
    }
    if (m_mimes.isEmpty()) return false;
    static QMimeDatabase db;
    const QMimeType type = mime.isEmpty() ? db.mimeTypeForFile(name, QMimeDatabase::MatchExtension) : db.mimeTypeForName(mime);
    QStringList names{type.name()};
    names += type.aliases();
    names += type.allAncestors();
    for (const QString &want : m_mimes) {
        if (want == QLatin1String("*/*") || want == QLatin1String("*")) return true;
        for (const QString &have : names) {
            if (have == want) return true;
            if (want.endsWith(QLatin1String("/*")) && have.startsWith(want.chopped(1))) return true;
        }
    }
    return false;
}

bool PickerFolder::takesRow(int row) const
{
    if (row < 0 || row >= rowCount()) return false;
    const QModelIndex i = index(row);
    if (FolderModel::data(i, IsDirRole).toBool()) return true;
    return takes(FolderModel::data(i, NameRole).toString(), FolderModel::data(i, MimeRole).toString());
}

QVariant PickerFolder::data(const QModelIndex &index, int role) const
{
    if (role == FadedRole && index.isValid())
        return FolderModel::data(index, FadedRole).toBool() || !takesRow(index.row());
    return FolderModel::data(index, role);
}

QString PickerFolder::join(const QString &name) const
{
    if (name.startsWith(QLatin1Char('/'))) return QDir::cleanPath(name);
    return QDir::cleanPath(path() + QLatin1Char('/') + name);
}

bool PickerFolder::exists(const QString &name) const
{
    return QFileInfo::exists(join(name));
}

bool PickerFolder::isDirPath(const QString &p) const
{
    return QFileInfo(p).isDir();
}

QString PickerFolder::checkName(const QString &name) const
{
    const QString n = name.trimmed();
    if (n.isEmpty()) return tr("Give it a name.");
    if (n == QLatin1String(".") || n == QLatin1String("..")) return tr("“%1” can't be a file's name.").arg(n);
    if (n.contains(QLatin1Char('/'))) {
        // A path typed in: its folder must be there
        const QFileInfo info(join(n));
        if (!QFileInfo(info.absolutePath()).isDir()) return tr("There is no folder “%1”.").arg(info.absolutePath());
        if (info.fileName().isEmpty()) return tr("Give it a name.");
        return {};
    }
    if (n.toUtf8().size() > 255) return tr("That name is too long.");
    return {};
}

QString PickerFolder::freeName(const QString &name) const
{
    if (!exists(name)) return name;
    const QFileInfo info(name);
    QString base = info.completeBaseName(), ext = info.suffix();
    // "archive.tar.gz" keeps both parts of its ending
    if (base.endsWith(QLatin1String(".tar"))) { base.chop(4); ext = QStringLiteral("tar.") + ext; }
    for (int i = 2; i < 1000; ++i) {
        const QString candidate = ext.isEmpty() ? QStringLiteral("%1 (%2)").arg(base).arg(i) : QStringLiteral("%1 (%2).%3").arg(base).arg(i).arg(ext);
        if (!exists(candidate)) return candidate;
    }
    return name;
}

bool PickerFolder::writable() const
{
    const QFileInfo info(path());
    return info.isDir() && info.isWritable();
}

QString PickerFolder::extensionFor(const QVariantMap &filter) const
{
    for (const QVariant &v : filter.value(QStringLiteral("rules")).toList()) {
        const QVariantMap rule = v.toMap();
        const QString p = rule.value(QStringLiteral("pattern")).toString();
        if (!rule.value(QStringLiteral("mime")).toBool()) {
            // "*.png" (any case written as "*.[pP][nN][gG]" too)
            static const QRegularExpression simple(QStringLiteral("^\\*\\.([A-Za-z0-9_+-]+)$"));
            const QRegularExpressionMatch m = simple.match(p);
            if (m.hasMatch()) return QLatin1Char('.') + m.captured(1).toLower();
            continue;
        }
        static QMimeDatabase db;
        const QString suffix = db.mimeTypeForName(p).preferredSuffix();
        if (!suffix.isEmpty()) return QLatin1Char('.') + suffix;
    }
    return {};
}
