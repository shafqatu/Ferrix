#pragma once
// A folder copied so that what hasn't changed since the last copy takes no
// room: a file that is as it was becomes a second name (hard link) of the last
// copy's, anything else is copied. The files an app changes in place are never
// shared with the app's own folder, only among the copies; those that are only
// ever replaced (a Linux box's programs, which apt and dnf put in place whole)
// may be, and are looked at again each time.
#include <QByteArray>
#include <QHash>
#include <QString>

#include <atomic>
#include <functional>

namespace diary
{
struct Entry
{
    char type = 'f';            // f file, d folder, l link, w a name an overlay hides, p pipe
    bool shared = false;        // one name of it is the app's own file
    quint64 ino = 0;
    qint64 size = 0, mtime = 0, ctime = 0;   // nanoseconds
    quint32 mode = 0, uid = 0, gid = 0;
};
using Index = QHash<QByteArray, Entry>;      // path in the tree → as it was in the app's own folder

struct TreeRules
{
    /** Only ever replaced, never changed in place: it may be a second name of the app's own file. */
    std::function<bool(const QByteArray &path, qint64 size)> share;
    qint64 shareAge = 2;   // and not touched for so many seconds
    /** Left out (caches): a folder with all that's in it. */
    std::function<bool(const QByteArray &path, bool folder)> skip;
};

struct TreeDone
{
    int files = 0, copied = 0, changed = 0;   // changed: not as in the last copy (new, different or gone)
    qint64 bytes = 0;                         // what the copy took
    QList<QByteArray> hurt;                   // shared files that were changed in place after all
    QString error;
};

/**
 * `from` into the new folder `to`. `last` and `lastIndex` are the copy before it (or empty).
 * False with `error` set when anything couldn't be read or written; `to` is then left for removeTree().
 */
bool copyTree(const QByteArray &from, const QByteArray &to, const QByteArray &last, const Index *lastIndex, const TreeRules &rules,
              Index *index, TreeDone *done, const std::atomic<bool> *stop = nullptr);

/** A folder and everything in it. True when nothing is left. */
bool removeTree(const QByteArray &path);

QByteArray packIndex(const Index &index);
bool unpackIndex(const QByteArray &data, Index *index);

/** Onto the disk for sure: the file system `path` is on. */
bool syncDisk(const QByteArray &path);
/** The two folders change places, in one step. */
bool exchange(const QByteArray &a, const QByteArray &b);
quint64 inodeOfFolder(const QByteArray &path);
}
