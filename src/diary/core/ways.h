#pragma once
// The ways back of one locker: copies of everything that's its own, a day
// each, in a folder beside the others (<root>/<locker>/), and putting one of
// them back.
//
//   <root>/<locker>/lock            one program at a time
//   <root>/<locker>/way-<id>/       way.json, <part>/ and <part>.index
//   <root>/<locker>/.making-<n>/    one being made (thrown away if it's found later)
//   <root>/<locker>/ready/<part>/   what's about to change places with the locker's own
//   <root>/<locker>/doing.json      a putting back that has begun
//
// Putting back never changes the locker's files one by one: the way is copied
// in full beside it first, written onto the disk, and then each part's two
// folders change places in one step (renameat2). From then on doing.json says
// how far it got, and whoever looks at this locker next finishes it, so a
// power cut leaves the locker as it was or as it should be, never between.
// What was there goes back to being a way ("undo") before anything moves.
#include "tree.h"

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <functional>

namespace diary
{
constexpr qint64 kMostRoom = 10LL * 1000 * 1000 * 1000;   // all the ways of a person together
constexpr int kMostAside = 3;                             // of each locker's, what putting back set aside
constexpr double kDiskLow = 5e9;                          // the desktop warns below this, or a tenth of a small disk
constexpr double kAhead = 1e9;                            // and ways back go this much earlier

struct Part
{
    QString name;       // "drive", "system", "home", "data"
    QString live;       // the locker's own folder
    TreeRules rules;
};

struct Way
{
    QString id;         // 20261214-0904-update
    qint64 at = 0;      // the moment it shows, seconds
    QString day, why;   // 2026-12-14; day | update | undo
    QString version;    // the app's, then
    QString before;     // why update: the version it was before
    qint64 bytes = 0;   // what it took
    int changed = 0;    // files that weren't as in the one before it
    bool hurt = false;  // a file it shared with the app was changed in place: it can't be put back whole
    QJsonObject state;  // what else the locker needs to go back (Locker::state())
    QJsonObject toJson() const;
    static Way fromJson(const QJsonObject &o);
};

/** What putting back needs from one kind of locker (src/diary/tool; made up in the tests). Each may run twice. */
class Locker
{
  public:
    virtual ~Locker() = default;
    virtual QList<Part> parts() = 0;
    /** Its version and whatever isn't in its parts (a store app's commit, an app.json). */
    virtual QJsonObject state() = 0;
    /** Wishes that came with the putting back (leave the newer version alone); told before program(). */
    virtual void wishes(const QJsonObject &extra) { Q_UNUSED(extra) }
    /** Nothing of it runs any more, and nothing starts until this program ends. */
    virtual bool close(QString *why) = 0;
    /** What isn't in its parts, as in `to`. Before the parts change places. */
    virtual bool program(const QJsonObject &to, QString *why) { Q_UNUSED(to) Q_UNUSED(why) return true; }
    /** After they have: its entries in search and the like. */
    virtual void finish(const QJsonObject &to) { Q_UNUSED(to) }
    /** Whether it starts. */
    virtual bool starts(QString *why) { Q_UNUSED(why) return true; }
    /** Changed their mind, after it was put back: the version it left is skipped, or not. */
    virtual bool skips(bool on) { Q_UNUSED(on) return false; }
};

/** A room for ways. `left` and `total` are the disk's. */
struct Room
{
    qint64 used = 0, most = kMostRoom;
    double left = 0, total = 0;
    /** What has to go for the rules to hold (0: nothing). */
    qint64 over() const;
    bool full(qint64 wanted) const;   // no room for another one
};

class Ways
{
  public:
    Ways(const QString &root, const QString &locker);
    ~Ways();

    /** This program's alone until it ends; false when another one has it longer than `ms`. */
    bool lock(int ms);
    QString folder() const { return m_folder; }
    QList<Way> list() const;                     // the oldest first
    bool find(const QString &id, Way *w) const;
    QString pathOf(const Way &w, const QString &part) const;

    /** The present, kept. Its id in `about->id`; what it took in `about`. Why "day": the one before it of the same day goes. */
    bool take(const QList<Part> &parts, Way *about, QString *why, const std::atomic<bool> *stop = nullptr);
    void drop(const QString &id);
    /** These go, and whatever an earlier try left. Those still there afterwards: looked at, not taken for granted. */
    QStringList forget(const QStringList &ids);
    /** Is nothing of it left, half removed or whole? */
    bool gone(const QString &id) const;
    /** The folders here that hold a copy of the locker: ways, half made or half removed ones, and a room for putting back. */
    QStringList copies() const;
    /** What's said about a way (why, version, before, at), written again. */
    bool say(const Way &w);
    /** How many of the parts' files aren't now as they were then; -1: can't tell. */
    int differs(const Way &w, const QList<Part> &parts) const;
    /** What they take on the disk, each file once, without those that are the app's own too. */
    qint64 room() const;
    /** The same, as it was last counted (room.json: a box's files can't be looked at from outside it). */
    qint64 knownRoom() const;
    void countRoom();
    /** What taking one now would need on the disk, at most. */
    qint64 wanted(const QList<Part> &parts) const;
    /** Every part's name in any of them. */
    QStringList partNames() const;

    using Say = std::function<void(const QString &step, double part)>;   // closing | aside | opening | program | checking | back
    /** Puts `id` back. False with a reason: the locker is as it was. `undo`: the id of what it was, kept. */
    bool putBack(Locker &locker, const QString &id, bool check, const QJsonObject &extra, QString *undo, QString *why, const Say &say = {});
    /** Finishes or takes back what a power cut left. "" when there was nothing; else what it did: done | undone. */
    QString recover(Locker &locker);
    bool unfinished() const;
    /**
     * Before the app opens: what a putting back left is finished first. False when it can't
     * be (a disk's fault): then it may have folders of two days, and what's done in it now
     * would go when it's finished later. `did` as recover() says it.
     */
    bool mayOpen(Locker &locker, QString *did = nullptr);

    /** Tests: called with each step's name; what it throws goes through. */
    std::function<void(const char *)> at;

  private:
    struct Doing;
    bool write(const Doing &d);
    bool read(Doing *d) const;
    bool swap(Doing &d, bool back, QString *why);
    bool copyOut(const Way &from, const QString &part, const QByteArray &to, QString *why);
    bool readyAgain(const Doing &d, QString *why);
    void done();
    void fewAside();
    void here(const char *step) const { if (at) at(step); }
    void leftovers();
    QByteArray ready(const QString &part) const;

    QString m_folder;
    int m_lock = -1;
};

/** Which go: older than `days`, then the oldest until the room's rules hold. Each with its locker's folder name. */
struct Kept
{
    QString locker;
    Way way;
};
QList<Kept> tooOld(const QList<Kept> &all, const QDate &today, int days);
/** The oldest first; what was just set aside (undo, today's) last. */
QList<Kept> inOrderToGo(QList<Kept> all);
}
