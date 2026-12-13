#pragma once
// Which files have older versions kept, and for how long. Plain functions,
// shared by the service and its tests.
#include <QByteArray>
#include <QList>
#include <QtGlobal>

namespace versions
{
constexpr qint64 kMinute = 60 * 1000;
constexpr qint64 kHour = 60 * kMinute;
constexpr qint64 kDay = 24 * kHour;

constexpr qint64 kBiggest = 500LL * 1000 * 1000;   // bigger files are left alone
constexpr qint64 kBig = 50LL * 1000 * 1000;        // kept at most once an hour
constexpr qint64 kBurst = 5 * kMinute;             // saves within five minutes count as one
constexpr qint64 kEvery = 7 * kDay;                // all of them for a week, then the last of each day
constexpr int kDays = 30;                          // gone after this, unless the person chose 7 or 90
constexpr double kShare = 0.05;                    // of the disk, for everyone together
constexpr double kFileShare = 0.25;                // of that, for one file

/** What one person chose (Control Panel › Backup). */
struct Choice
{
    bool on = true;
    int days = kDays;
    QList<QByteArray> left;   // folders left alone, whole paths
};

/** Why a file has no versions kept; None means they are. */
enum class Why { None, Off, Hidden, Cloud, Machine, Elsewhere, Big, Kind, Left, Outside, Trash };
QByteArray name(Why why);

/** A folder by this name, anywhere in a home: worth looking into? */
bool folderKept(const QByteArray &name);
/** A folder at the top of a home that has its own keeping (cloud drives, virtual machines). */
Why topFolder(const QByteArray &name);
/** A file by this name: not hidden, not half of a download, not a program's working file. */
bool fileKept(const QByteArray &name);

/** `path` is `folder` or inside it. */
bool within(const QByteArray &path, const QByteArray &folder);
}
