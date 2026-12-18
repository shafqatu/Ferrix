#include "jobs.h"
#include "folder.h"
#include "origin.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QStorageInfo>
#include <QThread>
#include <fcntl.h>
#include <unistd.h>

namespace
{
constexpr qint64 kChunk = 1 << 20;          // read and write 1 MiB at a time
constexpr qint64 kSyncEvery = 32 << 20;     // and make sure every 32 MiB is really written
constexpr qint64 kFatLimit = 4294967295LL;  // FAT can't hold a file of 4 GiB or more

QString tr(const char *text)
{
    return QCoreApplication::translate("FileOps", text);
}

bool copyFile(const QString &from, const QString &to, JobState *s, qint64 &sinceSync)
{
    QFile in(from), out(to);
    if (!in.open(QIODevice::ReadOnly)) return false;
    if (!out.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return false;
    QByteArray buffer;
    buffer.resize(kChunk);
    for (;;) {
        if (!s->keepGoing()) { out.close(); QFile::remove(to); return false; }
        const qint64 n = in.read(buffer.data(), kChunk);
        if (n < 0) { out.close(); QFile::remove(to); return false; }
        if (n == 0) break;
        if (out.write(buffer.constData(), n) != n) { out.close(); QFile::remove(to); return false; }
        s->done += n;
        sinceSync += n;
        // So the bar shows what's on the drive, not what waits in memory
        if (sinceSync >= kSyncEvery) { out.flush(); ::fdatasync(out.handle()); sinceSync = 0; }
    }
    out.flush();
    origin::Marks::of(from, true).put(to);  // where it came from goes along (before it can become read-only)
    out.setPermissions(in.permissions());   // (FAT and exFAT don't keep them)
    out.setFileTime(in.fileTime(QFileDevice::FileModificationTime), QFileDevice::FileModificationTime);
    return true;
}

bool copyTreeImpl(const QString &from, const QString &to, JobState *s, qint64 &sinceSync)
{
    const QFileInfo info(from);
    if (info.isSymLink()) return QFile::link(info.symLinkTarget(), to);
    if (!info.isDir()) {
        s->setCurrent(info.fileName());
        return copyFile(from, to, s, sinceSync);
    }
    if (!QDir().mkpath(to)) return false;
    const QDir dir(from);
    for (const QFileInfo &e : dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System))
        if (!copyTreeImpl(e.absoluteFilePath(), to + "/" + e.fileName(), s, sinceSync)) return false;
    QFile::setPermissions(to, QFile::permissions(from));
    return true;
}
}

bool JobState::keepGoing()
{
    while (paused && !cancel) QThread::msleep(100);
    return !cancel;
}

namespace jobs
{
QString uniqueIn(const QString &dir, const QString &name, const QString &firstSuffix)
{
    QDir d(dir);
    const QFileInfo info(name);
    const QString base = info.completeBaseName().isEmpty() ? name : info.completeBaseName();
    const QString ext = info.completeBaseName().isEmpty() || info.suffix().isEmpty() ? QString() : "." + info.suffix();
    QString candidate = firstSuffix.isEmpty() ? name : base + firstSuffix + ext;
    for (int i = 2; d.exists(candidate) || QFileInfo(d.filePath(candidate)).isSymLink(); ++i)
        candidate = base + firstSuffix + " " + QString::number(i) + ext;
    return candidate;
}

bool removeAny(const QString &path)
{
    const QFileInfo info(path);
    if (info.isDir() && !info.isSymLink()) return QDir(path).removeRecursively();
    return QFile::remove(path);
}

qint64 sizeOf(const QString &path, qint64 *largest)
{
    const QFileInfo info(path);
    if (info.isSymLink()) return 0;
    if (!info.isDir()) {
        if (largest && info.size() > *largest) *largest = info.size();
        return info.size();
    }
    qint64 sum = 0;
    for (const QFileInfo &e : QDir(path).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System))
        sum += sizeOf(e.absoluteFilePath(), largest);
    return sum;
}

bool copyTree(const QString &from, const QString &to, JobState *state)
{
    qint64 sinceSync = 0;
    const bool ok = copyTreeImpl(from, to, state, sinceSync);
    if (!ok) removeAny(to);   // nothing half-copied is left behind
    return ok;
}

void flushDisk(const QString &path)
{
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) return;
    ::syncfs(fd);
    ::close(fd);
}

JobResult transfer(const QStringList &sources, const QString &dir, TransferMode mode, const QString &trash, JobState *s)
{
    JobResult result;
    const QString target = QDir::cleanPath(QFileInfo(dir).absoluteFilePath());
    const QString trashInfo = QFileInfo(trash).path() + "/info/";
    QStringList failed;
    int copiedInstead = 0;
    s->itemsTotal = int(sources.size());

    struct Item { QString from, to, name; };
    QList<Item> toCopy;
    // First what can simply be renamed (a move on the same disk: at once);
    // the rest is copied, a piece at a time
    for (const QString &src : sources) {
        const QFileInfo info(src);
        if (!info.exists() && !info.isSymLink()) { failed << info.fileName(); continue; }
        const QString from = QDir::cleanPath(info.absoluteFilePath());
        if (info.isDir() && (target == from || target.startsWith(from + "/"))) { failed << info.fileName(); continue; }   // not into itself
        const bool sameDir = QDir::cleanPath(info.absolutePath()) == target;
        if (mode != TransferMode::Copy && sameDir) { ++s->itemsDone; continue; }
        const QString name = sameDir ? uniqueIn(target, info.fileName(), tr(" (copy)")) : uniqueIn(target, info.fileName());
        const QString to = target + "/" + name;
        if (mode != TransferMode::Copy && origin::move(from, to)) {
            result.moved << qMakePair(to, from);
            if (from.startsWith(QDir::cleanPath(trash) + "/")) QFile::remove(trashInfo + info.fileName() + ".trashinfo");
            ++s->itemsDone;
            continue;
        }
        toCopy << Item{from, to, info.fileName()};
    }

    // How much there is, and whether it fits
    qint64 largest = 0, total = 0;
    for (const Item &i : std::as_const(toCopy)) total += sizeOf(i.from, &largest);
    s->total = total;
    s->counting = false;
    const QStorageInfo volume(target);
    if (!toCopy.isEmpty() && volume.isValid()) {
        const QString where = volume.displayName().isEmpty() ? QFileInfo(target).fileName() : volume.displayName();
        if (volume.bytesAvailable() >= 0 && total > volume.bytesAvailable()) {
            result.message = tr("There isn’t room on “%1”: this needs %2, and it has %3 free.")
                                 .arg(where, FolderModel::sizeText(total), FolderModel::sizeText(volume.bytesAvailable()));
            return result;
        }
        if (volume.fileSystemType() == "vfat" && largest > kFatLimit) {
            result.message = tr("A file here is bigger than 4 GB, which “%1” can’t hold (it’s FAT). Format it as exFAT (“Everything”) to copy it.").arg(where);
            return result;
        }
    }

    for (const Item &i : std::as_const(toCopy)) {
        if (s->cancel) break;
        if (!copyTree(i.from, i.to, s)) {
            if (s->cancel) break;
            failed << i.name;
            continue;
        }
        if (mode == TransferMode::Move) {
            removeAny(i.from);
            result.moved << qMakePair(i.to, i.from);
            if (i.from.startsWith(QDir::cleanPath(trash) + "/")) QFile::remove(trashInfo + i.name + ".trashinfo");
        } else {
            // A copy (or a drop from another disk, which copies: the original stays)
            result.made << i.to;
            if (mode == TransferMode::DropMove) ++copiedInstead;
        }
        ++s->itemsDone;
    }

    // Really on the drive before it says done (a stick can be pulled out then)
    if (!toCopy.isEmpty() && !s->cancel) {
        s->finishing = true;
        s->setCurrent(QString());
        flushDisk(target);
    }

    const int done = s->itemsDone, all = s->itemsTotal;
    const bool copying = mode == TransferMode::Copy;
    if (s->cancel) {
        result.stopped = true;
        result.message = done == 0 ? tr("Stopped. Nothing was %1.").arg(copying ? tr("copied") : tr("moved"))
                                   : tr("Stopped. %1 of %2 items were %3.").arg(done).arg(all).arg(copying ? tr("copied") : tr("moved"));
    } else if (!failed.isEmpty()) {
        result.message = tr("Couldn't %1 %2.").arg(copying ? tr("copy") : tr("move"), failed.join(", "));
    } else if (mode == TransferMode::DropMove && copiedInstead > 0) {
        result.message = copiedInstead == 1 ? tr("Copied, as it’s on another disk.") : tr("%1 items copied, as they’re on another disk.").arg(copiedInstead);
    }
    return result;
}

JobResult moveBack(const QList<QPair<QString, QString>> &pairs, JobState *s)
{
    JobResult result;
    QStringList failed;
    s->itemsTotal = int(pairs.size());
    for (const auto &p : pairs) s->total += sizeOf(p.first);
    s->counting = false;
    for (const auto &p : pairs) {
        if (s->cancel) break;
        const QString dir = QFileInfo(p.second).path();
        QDir().mkpath(dir);
        const QString to = dir + "/" + uniqueIn(dir, QFileInfo(p.second).fileName());
        if (origin::move(p.first, to) || (copyTree(p.first, to, s) && removeAny(p.first))) ++s->itemsDone;
        else if (!s->cancel) failed << QFileInfo(p.first).fileName();
    }
    result.stopped = s->cancel;
    if (s->cancel) result.message = tr("Stopped. %1 of %2 items went back.").arg(int(s->itemsDone)).arg(int(s->itemsTotal));
    else if (!failed.isEmpty()) result.message = tr("Couldn't move back %1.").arg(failed.join(", "));
    else result.message = pairs.size() == 1 ? tr("Moved back.") : tr("%1 items moved back.").arg(pairs.size());
    return result;
}
}
