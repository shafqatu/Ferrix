#pragma once
// Files' long jobs (copying, moving, unpacking, zipping), run off the
// window's thread: how far they've got (bytes, items, the file now), and a
// pause and a stop that they check between pieces. FileOps runs one at a
// time and shows it (JobPanel.qml).
#include <QList>
#include <QMutex>
#include <QPair>
#include <QString>
#include <QStringList>
#include <atomic>

struct JobState {
    std::atomic<qint64> done{0}, total{0};          // bytes
    std::atomic<int> itemsDone{0}, itemsTotal{0};
    std::atomic<bool> cancel{false}, paused{false};
    std::atomic<bool> counting{true}, finishing{false};
    QMutex mutex;
    QString current;   // the file it's on
    void setCurrent(const QString &name)
    {
        QMutexLocker lock(&mutex);
        current = name;
    }
    QString currentName()
    {
        QMutexLocker lock(&mutex);
        return current;
    }
    /** Wait while paused; false once stopped */
    bool keepGoing();
};

struct JobResult {
    QString message;
    bool stopped = false;
    // For Undo: what moved (to, from) and what was made
    QList<QPair<QString, QString>> moved;
    QStringList made;
};

enum class TransferMode { Copy, Move, DropMove };

namespace jobs
{
/** Copy or move @sources into @dir (a folder already there keeps a "name 2"). */
JobResult transfer(const QStringList &sources, const QString &dir, TransferMode mode, const QString &trash, JobState *state);
/** Move each (from, to) back: Undo of a move across disks */
JobResult moveBack(const QList<QPair<QString, QString>> &pairs, JobState *state);
/** Copy one file or folder tree, a piece at a time, pausable; false if it failed or was stopped (nothing half-made is left) */
bool copyTree(const QString &from, const QString &to, JobState *state);
/** Size of a file or folder tree in bytes, and its largest file */
qint64 sizeOf(const QString &path, qint64 *largest = nullptr);
/** "name", or "name 2"… (with @firstSuffix first, e.g. " (copy)") so nothing is overwritten */
QString uniqueIn(const QString &dir, const QString &name, const QString &firstSuffix = QString());
bool removeAny(const QString &path);
/** Everything written to the disk @path is on, really written (before a stick is pulled out) */
void flushDisk(const QString &path);
}
