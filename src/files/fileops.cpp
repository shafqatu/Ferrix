#include "fileops.h"
#include "opener.h"
#include "folder.h"
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMimeData>
#include <QMimeDatabase>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QtConcurrent>
#include <functional>

namespace
{
const char *kGnomeCopied = "x-special/gnome-copied-files";

QString trashRoot()
{
    return QFileInfo(FolderModel::trashFilesPath()).path();
}

/** Inside @root (after resolving links), and not @root itself? */
bool isInside(const QString &path, const QString &root)
{
    const QString p = QFileInfo(path).absoluteFilePath();
    const QString r = QDir::cleanPath(root) + "/";
    return p.startsWith(r);
}

QString display(const QString &path)
{
    return QFileInfo(path).fileName();
}

/** "name", or "name 2", "name 3"… so nothing is overwritten. */
QString uniqueIn(const QString &dir, const QString &name, const QString &firstSuffix = QString())
{
    QDir d(dir);
    const QFileInfo info(name);
    const QString base = info.completeBaseName().isEmpty() ? name : info.completeBaseName();
    const QString ext = info.completeBaseName().isEmpty() || info.suffix().isEmpty() ? QString() : "." + info.suffix();
    QString candidate = firstSuffix.isEmpty() ? name : base + firstSuffix + ext;
    for (int i = 2; d.exists(candidate); ++i)
        candidate = base + (firstSuffix.isEmpty() ? QString() : firstSuffix) + " " + QString::number(i) + ext;
    return candidate;
}

bool copyRecursive(const QString &src, const QString &dst)
{
    const QFileInfo info(src);
    if (info.isSymLink()) return QFile::link(info.symLinkTarget(), dst);
    if (!info.isDir()) return QFile::copy(src, dst);
    if (!QDir().mkpath(dst)) return false;
    const QDir dir(src);
    for (const QFileInfo &e : dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System)) {
        if (!copyRecursive(e.absoluteFilePath(), dst + "/" + e.fileName())) return false;
    }
    QFile::setPermissions(dst, QFile::permissions(src));
    return true;
}

bool removeAny(const QString &path)
{
    const QFileInfo info(path);
    if (info.isDir() && !info.isSymLink()) return QDir(path).removeRecursively();
    return QFile::remove(path);
}
}

FileOps::FileOps(QObject *parent) : QObject(parent)
{
    m_encrypted = rootIsEncrypted();
    // The Trash folders, so the Trash place always opens (freedesktop.org spec)
    QDir().mkpath(trashRoot() + "/files");
    QDir().mkpath(trashRoot() + "/info");
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &FileOps::clipboardChanged);
    connect(&m_job, &QFutureWatcher<QString>::finished, this, [this] {
        m_busy = false;
        emit busyChanged();
        emit done(m_job.result());
    });
}

QString FileOps::homePath() const
{
    return QDir::homePath();
}

QString FileOps::trashPath() const
{
    return QDir::cleanPath(FolderModel::trashFilesPath());
}

QVariantList FileOps::places() const
{
    // Icons are the design's 24-unit line paths.
    struct Place { QString label; QStandardPaths::StandardLocation where; QString icon; };
    const QList<Place> list{
        {tr("Home"), QStandardPaths::HomeLocation, "M4 11l8-7l8 7v9H4z M10 20v-5h4v5"},
        {tr("Documents"), QStandardPaths::DocumentsLocation, "M6 3h9l4 4v14H6z M14 3v5h5"},
        {tr("Downloads"), QStandardPaths::DownloadLocation, "M12 4v11 M7 10l5 5l5-5 M5 20h14"},
        {tr("Pictures"), QStandardPaths::PicturesLocation, "M5 4h14a1 1 0 0 1 1 1v14a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1V5a1 1 0 0 1 1-1z M4 16l5-5l4 4l3-3l4 4"},
        {tr("Music"), QStandardPaths::MusicLocation, "M9 18V6l10-2v12 M6.5 15.5a2.5 2.5 0 1 0 0 5a2.5 2.5 0 1 0 0-5z M16.5 13.5a2.5 2.5 0 1 0 0 5a2.5 2.5 0 1 0 0-5z"},
        {tr("Videos"), QStandardPaths::MoviesLocation, "M4 6h11a1 1 0 0 1 1 1v10a1 1 0 0 1-1 1H4a1 1 0 0 1-1-1V7a1 1 0 0 1 1-1z M16 10l5-3v10l-5-3"},
    };
    QVariantList out;
    for (const Place &p : list) {
        const QString path = QStandardPaths::writableLocation(p.where);
        // XDG folders that are just Home (not set up) are left out.
        if (path.isEmpty() || !QFileInfo(path).isDir()) continue;
        if (p.where != QStandardPaths::HomeLocation && QDir(path) == QDir::home()) continue;
        out.append(QVariantMap{{"label", p.label}, {"path", QDir::cleanPath(path)}, {"icon", p.icon}, {"section", "places"}});
    }
    out.append(QVariantMap{{"label", tr("Trash")}, {"path", trashPath()}, {"icon", "M4 7h16 M9 7V4h6v3 M6 7l1 13h10l1-13 M10 11v6 M14 11v6"}, {"section", "other"}});
    out.append(QVariantMap{{"label", tr("Computer")}, {"path", "/"}, {"icon", "M3 5h18v11H3z M8 20h8 M12 16v4"}, {"section", "other"}});
    return out;
}

bool FileOps::trashEmpty() const
{
    return QDir(trashPath()).isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
}

QString FileOps::open(const QString &path)
{
    // Files opens documents in their default app (src/common/opener.h); it
    // never runs programs.
    return ferrix::openDocument(path);
}

QString FileOps::newFolder(const QString &dir)
{
    const QString name = uniqueIn(dir, tr("New folder"));
    return QDir(dir).mkdir(name) ? name : QString();
}

QString FileOps::rename(const QString &path, const QString &newName)
{
    const QString name = newName.trimmed();
    const QFileInfo info(path);
    if (name.isEmpty()) return tr("Type a name.");
    if (name.contains('/')) return tr("Names can't contain “/”.");
    if (name == "." || name == "..") return tr("That name isn't allowed.");
    if (name.toUtf8().size() > 255) return tr("That name is too long.");
    if (name == info.fileName()) return {};
    QDir parent = info.dir();
    if (parent.exists(name)) return tr("There is already something called “%1” here.").arg(name);
    if (!parent.rename(info.fileName(), name)) return tr("Couldn't rename “%1”.").arg(info.fileName());
    return {};
}

QString FileOps::moveToTrash(const QStringList &paths)
{
    QStringList failed;
    for (const QString &p : paths)
        if (!QFile::moveToTrash(p)) failed << display(p);
    emit trashChanged();
    if (failed.isEmpty()) return {};
    return tr("Couldn't move %1 to the Trash.").arg(failed.join(", "));
}

QString FileOps::restore(const QStringList &trashedPaths)
{
    QStringList failed;
    for (const QString &p : trashedPaths) {
        if (!isInside(p, trashPath())) continue;
        const QString name = QFileInfo(p).fileName();
        const QString infoPath = trashRoot() + "/info/" + name + ".trashinfo";
        QString original;
        {
            QSettings info(infoPath, QSettings::IniFormat);
            original = QUrl::fromPercentEncoding(info.value("Trash Info/Path").toString().toUtf8());
        }
        if (original.isEmpty() || !original.startsWith('/')) { failed << name; continue; }
        const QString dir = QFileInfo(original).path();
        QDir().mkpath(dir);
        const QString target = dir + "/" + uniqueIn(dir, QFileInfo(original).fileName());
        if (QFile::rename(p, target) || (copyRecursive(p, target) && removeAny(p))) QFile::remove(infoPath);
        else failed << name;
    }
    emit trashChanged();
    return failed.isEmpty() ? QString() : tr("Couldn't put back %1.").arg(failed.join(", "));
}

QString FileOps::deleteForever(const QStringList &trashedPaths)
{
    QStringList failed;
    for (const QString &p : trashedPaths) {
        // Only things already in the Trash are ever deleted outright.
        if (!isInside(p, trashPath())) continue;
        const QString name = QFileInfo(p).fileName();
        if (removeAny(p)) QFile::remove(trashRoot() + "/info/" + name + ".trashinfo");
        else failed << name;
    }
    emit trashChanged();
    return failed.isEmpty() ? QString() : tr("Couldn't delete %1.").arg(failed.join(", "));
}

QString FileOps::emptyTrash()
{
    QStringList all;
    for (const QFileInfo &e : QDir(trashPath()).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System))
        all << e.absoluteFilePath();
    return deleteForever(all);
}

void FileOps::putOnClipboard(const QStringList &paths, bool cut)
{
    QList<QUrl> urls;
    QByteArray gnome = cut ? "cut" : "copy";
    for (const QString &p : paths) {
        const QUrl u = QUrl::fromLocalFile(QFileInfo(p).absoluteFilePath());
        urls << u;
        gnome += "\n" + u.toEncoded();
    }
    auto *data = new QMimeData;
    data->setUrls(urls);
    data->setData(kGnomeCopied, gnome);
    QGuiApplication::clipboard()->setMimeData(data);
}

void FileOps::copy(const QStringList &paths)
{
    putOnClipboard(paths, false);
}

void FileOps::cut(const QStringList &paths)
{
    putOnClipboard(paths, true);
}

bool FileOps::canPaste() const
{
    const QMimeData *data = QGuiApplication::clipboard()->mimeData();
    if (!data || !data->hasUrls()) return false;
    for (const QUrl &u : data->urls())
        if (u.isLocalFile()) return true;
    return false;
}

void FileOps::paste(const QString &dir)
{
    if (m_busy) return;
    const QMimeData *data = QGuiApplication::clipboard()->mimeData();
    if (!data || !data->hasUrls()) return;
    QStringList sources;
    for (const QUrl &u : data->urls())
        if (u.isLocalFile()) sources << u.toLocalFile();
    const bool cut = data->data(kGnomeCopied).startsWith("cut");
    if (sources.isEmpty()) return;
    if (cut) QGuiApplication::clipboard()->clear();

    m_busy = true;
    emit busyChanged();
    m_job.setFuture(QtConcurrent::run([sources, dir, cut]() -> QString {
        QStringList failed;
        const QString target = QDir::cleanPath(QFileInfo(dir).absoluteFilePath());
        for (const QString &src : sources) {
            const QFileInfo info(src);
            if (!info.exists()) { failed << info.fileName(); continue; }
            const QString from = QDir::cleanPath(info.absoluteFilePath());
            // A folder can't go inside itself.
            if (info.isDir() && (target == from || target.startsWith(from + "/"))) { failed << info.fileName(); continue; }
            const bool sameDir = QDir::cleanPath(info.absolutePath()) == target;
            if (cut && sameDir) continue;
            const QString name = sameDir ? uniqueIn(target, info.fileName(), QObject::tr(" (copy)"))
                                         : uniqueIn(target, info.fileName());
            const QString to = target + "/" + name;
            bool ok;
            if (cut) ok = QFile::rename(from, to) || (copyRecursive(from, to) && removeAny(from));
            else ok = copyRecursive(from, to);
            if (!ok) failed << info.fileName();
        }
        if (failed.isEmpty()) return {};
        return QObject::tr("Couldn't %1 %2.").arg(cut ? QObject::tr("move") : QObject::tr("copy"), failed.join(", "));
    }));
}

bool FileOps::rootIsEncrypted()
{
    // Find what "/" is mounted from, then walk down device-mapper layers
    // (LVM and the like) looking for a dm-crypt one.
    QFile mounts("/proc/self/mountinfo");
    if (!mounts.open(QIODevice::ReadOnly)) return false;
    QString source;
    while (!mounts.atEnd()) {
        const QString line = QString::fromUtf8(mounts.readLine());
        const QStringList f = line.split(' ');
        if (f.size() < 10 || f.at(4) != "/") continue;
        const int dash = f.indexOf("-");
        if (dash > 0 && dash + 2 < f.size()) source = f.at(dash + 2);
    }
    if (!source.startsWith("/dev/")) return false;
    const QString dev = QFileInfo(QFileInfo(source).canonicalFilePath()).fileName();

    std::function<bool(const QString &, int)> crypt = [&](const QString &name, int depth) -> bool {
        if (depth > 6 || name.isEmpty()) return false;
        QFile uuid("/sys/class/block/" + name + "/dm/uuid");
        if (uuid.open(QIODevice::ReadOnly) && uuid.readAll().startsWith("CRYPT-")) return true;
        for (const QString &slave : QDir("/sys/class/block/" + name + "/slaves").entryList(QDir::NoDotAndDotDot | QDir::AllEntries))
            if (crypt(slave, depth + 1)) return true;
        return false;
    };
    return crypt(dev, 0);
}
