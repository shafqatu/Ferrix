#include "ways.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStringList>
#include <QThread>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace diary
{
namespace
{
QJsonObject readJson(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

bool writeBytes(const QString &path, const QByteArray &data)
{
    QSaveFile f(path);   // (fsynced, then renamed into place)
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    f.write(data);
    return f.commit();
}

bool writeJson(const QString &path, const QJsonObject &o) { return writeBytes(path, QJsonDocument(o).toJson(QJsonDocument::Compact)); }

// The folder's own entry, onto the disk: a name made or changed in it
void syncFolder(const QString &path)
{
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) return;
    ::fsync(fd);
    ::close(fd);
}

Index indexOf(const QString &wayFolder, const QString &part)
{
    Index i;
    QFile f(wayFolder + u'/' + part + QStringLiteral(".index"));
    if (f.open(QIODevice::ReadOnly)) unpackIndex(f.readAll(), &i);
    return i;
}
}

QJsonObject Way::toJson() const
{
    return {{"id", id}, {"at", at}, {"day", day}, {"why", why}, {"version", version}, {"before", before}, {"bytes", bytes}, {"changed", changed}, {"hurt", hurt}, {"state", state}};
}

Way Way::fromJson(const QJsonObject &o)
{
    Way w;
    w.id = o.value(QLatin1String("id")).toString();
    w.at = o.value(QLatin1String("at")).toInteger();
    w.day = o.value(QLatin1String("day")).toString();
    w.why = o.value(QLatin1String("why")).toString();
    w.version = o.value(QLatin1String("version")).toString();
    w.before = o.value(QLatin1String("before")).toString();
    w.bytes = o.value(QLatin1String("bytes")).toInteger();
    w.changed = o.value(QLatin1String("changed")).toInt();
    w.hurt = o.value(QLatin1String("hurt")).toBool();
    w.state = o.value(QLatin1String("state")).toObject();
    return w;
}

// ---- Room ------------------------------------------------------------------------

qint64 Room::over() const
{
    const double low = std::min(kDiskLow, total * 0.1), ahead = std::min(kAhead, total * 0.02);
    const qint64 byCap = used - most, byDisk = total > 0 ? qint64(low + ahead - left) : 0;
    return std::max<qint64>(0, std::max(byCap, std::min(byDisk, used)));
}

bool Room::full(qint64 wanted) const
{
    const double low = std::min(kDiskLow, total * 0.1), ahead = std::min(kAhead, total * 0.02);
    return wanted > most || (total > 0 && left - double(wanted) < low + ahead);
}

QList<Kept> tooOld(const QList<Kept> &all, const QDate &today, int days)
{
    QList<Kept> out;
    for (const Kept &k : all) {
        const QDate d = QDate::fromString(k.way.day, Qt::ISODate);
        // What was set aside by a putting back is counted from then, like the others
        if (!d.isValid() || d.daysTo(today) >= days) out << k;
    }
    return out;
}

QList<Kept> inOrderToGo(QList<Kept> all)
{
    std::stable_sort(all.begin(), all.end(), [](const Kept &a, const Kept &b) {
        const bool ua = a.way.why == QLatin1String("undo"), ub = b.way.why == QLatin1String("undo");
        if (ua != ub && a.way.day == b.way.day) return ub;
        return a.way.at < b.way.at;
    });
    return all;
}

// ---- The ways --------------------------------------------------------------------

struct Ways::Doing
{
    QString way, undo, step;     // program | swap | finish | check
    bool back = false;           // on the way back to how it was (it didn't start, or something failed)
    QJsonObject from, to, extra;
    struct P { QString name, live; quint64 ready = 0; };
    QList<P> parts;

    QJsonObject toJson() const
    {
        QJsonArray p;
        for (const P &x : parts) p.append(QJsonObject{{"name", x.name}, {"live", x.live}, {"ready", QString::number(x.ready)}});
        return {{"v", 1}, {"way", way}, {"undo", undo}, {"step", step}, {"back", back}, {"from", from}, {"to", to}, {"extra", extra}, {"parts", p}};
    }
};

Ways::Ways(const QString &root, const QString &locker) : m_folder(root + u'/' + locker)
{
    QDir().mkpath(m_folder);
    ::chmod(QFile::encodeName(root).constData(), 0700);
    ::chmod(QFile::encodeName(m_folder).constData(), 0700);
}

Ways::~Ways()
{
    if (m_lock >= 0) ::close(m_lock);
}

bool Ways::lock(int ms)
{
    if (m_lock >= 0) return true;
    const int fd = ::open(QFile::encodeName(m_folder + QStringLiteral("/lock")).constData(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) return false;
    for (int waited = 0;; waited += 50) {
        if (::flock(fd, LOCK_EX | LOCK_NB) == 0) break;
        if (waited >= ms) {
            ::close(fd);
            return false;
        }
        QThread::msleep(50);
    }
    m_lock = fd;
    return true;
}

QByteArray Ways::ready(const QString &part) const { return QFile::encodeName(m_folder + QStringLiteral("/ready/") + part); }

QList<Way> Ways::list() const
{
    QList<Way> out;
    for (const QString &name : QDir(m_folder).entryList({QStringLiteral("way-*")}, QDir::Dirs | QDir::NoDotAndDotDot)) {
        Way w = Way::fromJson(readJson(m_folder + u'/' + name + QStringLiteral("/way.json")));
        if (w.id.isEmpty() || QLatin1String("way-") + w.id != name) continue;
        out << w;
    }
    std::stable_sort(out.begin(), out.end(), [](const Way &a, const Way &b) { return a.at != b.at ? a.at < b.at : a.id < b.id; });
    return out;
}

bool Ways::find(const QString &id, Way *w) const
{
    for (const Way &x : list())
        if (x.id == id) {
            *w = x;
            return true;
        }
    return false;
}

QString Ways::pathOf(const Way &w, const QString &part) const { return m_folder + QStringLiteral("/way-") + w.id + u'/' + part; }

// Unfinished copies, and a room for putting back that nothing needs any more
void Ways::leftovers()
{
    for (const QString &name : QDir(m_folder).entryList({QStringLiteral(".making-*"), QStringLiteral(".going-*")}, QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot))
        removeTree(QFile::encodeName(m_folder + u'/' + name));
    if (!unfinished() && QFileInfo::exists(m_folder + QStringLiteral("/ready"))) removeTree(QFile::encodeName(m_folder + QStringLiteral("/ready")));
}

bool Ways::take(const QList<Part> &parts, Way *about, QString *why, const std::atomic<bool> *stop)
{
    leftovers();
    const QList<Way> before = list();
    if (!about->at) {
        about->at = QDateTime::currentSecsSinceEpoch();
        // Two in one second: the one made last is the newer one all the same
        if (!before.isEmpty() && before.last().at >= about->at && before.last().at - about->at < 60) about->at = before.last().at + 1;
    }
    const QDateTime when = QDateTime::fromSecsSinceEpoch(about->at);
    about->day = when.date().toString(Qt::ISODate);
    QString id = when.toString(QStringLiteral("yyyyMMdd-HHmm-")) + about->why;
    for (int n = 2; std::any_of(before.begin(), before.end(), [&id](const Way &w) { return w.id == id; }); ++n)
        id = when.toString(QStringLiteral("yyyyMMdd-HHmm-")) + about->why + QString::number(n);

    const QString making = m_folder + QStringLiteral("/.making-%1").arg(::getpid());
    if (!QDir().mkpath(making)) {
        *why = QStringLiteral("no folder for it");
        return false;
    }
    // Compared with the newest whole one
    Way last;
    for (const Way &w : before)
        if (!w.hurt) last = w;
    about->bytes = 0;
    about->changed = 0;
    bool hurt = false;
    for (const Part &p : parts) {
        const QString lastTree = last.id.isEmpty() ? QString() : pathOf(last, p.name);
        Index lastIndex, index;
        const bool have = !lastTree.isEmpty() && QFileInfo::exists(lastTree);
        if (have) lastIndex = indexOf(m_folder + QStringLiteral("/way-") + last.id, p.name);
        if (!QFileInfo::exists(p.live)) {
            // (a part it doesn't have yet: an empty folder stands for it)
            if (!QDir().mkdir(making + u'/' + p.name) || !writeBytes(making + u'/' + p.name + QStringLiteral(".index"), packIndex({}))) return false;
            continue;
        }
        TreeDone done;
        here("copying");
        if (!copyTree(QFile::encodeName(p.live), QFile::encodeName(making + u'/' + p.name), have ? QFile::encodeName(lastTree) : QByteArray(), &lastIndex, p.rules, &index, &done, stop)
            || !writeBytes(making + u'/' + p.name + QStringLiteral(".index"), packIndex(index))) {
            *why = done.error.isEmpty() ? QStringLiteral("its list couldn’t be written") : done.error;
            removeTree(QFile::encodeName(making));
            return false;
        }
        about->bytes += done.bytes;
        about->changed += have ? done.changed : 0;
        hurt = hurt || !done.hurt.isEmpty();
    }
    about->id = id;
    if (!writeJson(making + QStringLiteral("/way.json"), about->toJson()) || !syncDisk(QFile::encodeName(making))) {
        *why = QStringLiteral("it couldn’t be written onto the disk");
        removeTree(QFile::encodeName(making));
        return false;
    }
    here("made");
    if (!QDir().rename(making, m_folder + QStringLiteral("/way-") + id)) {
        *why = QStringLiteral("it couldn’t be put in its place");
        removeTree(QFile::encodeName(making));
        return false;
    }
    syncFolder(m_folder);
    // A file the older ones share with the app was changed in place: they no
    // longer hold what they say, so they go
    for (const Way &w : before)
        if (hurt || (about->why == QLatin1String("day") && w.why == QLatin1String("day") && w.day == about->day)) drop(w.id);
    return true;
}

bool Ways::say(const Way &w)
{
    return QFileInfo::exists(m_folder + QStringLiteral("/way-") + w.id) && writeJson(m_folder + QStringLiteral("/way-") + w.id + QStringLiteral("/way.json"), w.toJson());
}

void Ways::drop(const QString &id)
{
    if (id.isEmpty() || id.contains(u'/')) return;
    const QString from = m_folder + QStringLiteral("/way-") + id, going = m_folder + QStringLiteral("/.going-") + id;
    // Out of the list in one step, then thrown away at leisure
    if (::rename(QFile::encodeName(from).constData(), QFile::encodeName(going).constData()) == 0) removeTree(QFile::encodeName(going));
}

bool Ways::gone(const QString &id) const
{
    return !QFileInfo::exists(m_folder + QStringLiteral("/way-") + id) && !QFileInfo::exists(m_folder + QStringLiteral("/.going-") + id);
}

QStringList Ways::copies() const
{
    return QDir(m_folder).entryList({QStringLiteral("way-*"), QStringLiteral(".making-*"), QStringLiteral(".going-*"), QStringLiteral("ready")}, QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot);
}

QStringList Ways::forget(const QStringList &ids)
{
    // What a putting back in the middle set aside is still needed to finish it
    Doing d;
    const QString needed = unfinished() && read(&d) ? d.undo : QString();
    leftovers();
    for (const QString &id : ids)
        if (id != needed) drop(id);
    QStringList left;
    for (const QString &id : ids)
        if (!gone(id)) left << id;
    return left;
}

int Ways::differs(const Way &w, const QList<Part> &parts) const
{
    int n = 0;
    for (const Part &p : parts) {
        const Index then = indexOf(m_folder + QStringLiteral("/way-") + w.id, p.name);
        QHash<QByteArray, bool> seen;
        const std::function<bool(const QByteArray &, const QByteArray &)> look = [&](const QByteArray &dir, const QByteArray &rel) {
            DIR *d = ::opendir(dir.constData());
            if (!d) return false;
            while (const dirent *e = ::readdir(d)) {
                if (std::strcmp(e->d_name, ".") == 0 || std::strcmp(e->d_name, "..") == 0) continue;
                const QByteArray r = rel.isEmpty() ? QByteArray(e->d_name) : rel + '/' + e->d_name, path = dir + '/' + e->d_name;
                struct stat st{};
                if (::lstat(path.constData(), &st) != 0 || (p.rules.skip && p.rules.skip(r, S_ISDIR(st.st_mode)))) continue;
                if (S_ISDIR(st.st_mode)) {
                    look(path, r);
                    continue;
                }
                if (!S_ISREG(st.st_mode)) continue;
                seen.insert(r, true);
                const auto it = then.constFind(r);
                if (it == then.constEnd() || it->size != qint64(st.st_size) || it->mtime != qint64(st.st_mtim.tv_sec) * 1000000000LL + st.st_mtim.tv_nsec) ++n;
            }
            ::closedir(d);
            return true;
        };
        if (!look(QFile::encodeName(p.live), {})) return -1;
        for (auto it = then.constBegin(); it != then.constEnd(); ++it)
            if (it->type == 'f' && !seen.contains(it.key())) ++n;
    }
    return n;
}

qint64 Ways::room() const
{
    struct One { qint64 room = 0; quint64 names = 0, here = 0; };
    QHash<quint64, One> files;
    qint64 sum = 0;
    const std::function<void(const QByteArray &)> look = [&](const QByteArray &dir) {
        DIR *d = ::opendir(dir.constData());
        if (!d) return;
        while (const dirent *e = ::readdir(d)) {
            if (std::strcmp(e->d_name, ".") == 0 || std::strcmp(e->d_name, "..") == 0) continue;
            struct stat st{};
            if (::fstatat(::dirfd(d), e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0) continue;
            if (S_ISDIR(st.st_mode)) {
                sum += qint64(st.st_blocks) * 512;
                look(dir + '/' + e->d_name);
                continue;
            }
            One &o = files[quint64(st.st_ino)];
            o.room = qint64(st.st_blocks) * 512;
            o.names = quint64(st.st_nlink);
            ++o.here;
        }
        ::closedir(d);
    };
    look(QFile::encodeName(m_folder));
    for (const One &o : std::as_const(files))
        if (o.names <= o.here) sum += o.room;   // (one more name than here: the app's own file)
    return sum;
}

qint64 Ways::knownRoom() const { return readJson(m_folder + QStringLiteral("/room.json")).value(QLatin1String("bytes")).toInteger(); }

void Ways::countRoom() { writeJson(m_folder + QStringLiteral("/room.json"), {{"bytes", room()}}); }

QStringList Ways::partNames() const
{
    QStringList out;
    for (const Way &w : list())
        for (const QString &f : QDir(m_folder + QStringLiteral("/way-") + w.id).entryList({QStringLiteral("*.index")}, QDir::Files | QDir::Hidden))
            if (!out.contains(f.chopped(6))) out << f.chopped(6);
    return out;
}

qint64 Ways::wanted(const QList<Part> &parts) const
{
    Way last;
    for (const Way &w : list())
        if (!w.hurt) last = w;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    qint64 sum = 0;
    for (const Part &p : parts) {
        const Index then = last.id.isEmpty() ? Index() : indexOf(m_folder + QStringLiteral("/way-") + last.id, p.name);
        const std::function<void(const QByteArray &, const QByteArray &)> look = [&](const QByteArray &dir, const QByteArray &rel) {
            DIR *d = ::opendir(dir.constData());
            if (!d) return;
            while (const dirent *e = ::readdir(d)) {
                if (std::strcmp(e->d_name, ".") == 0 || std::strcmp(e->d_name, "..") == 0) continue;
                const QByteArray r = rel.isEmpty() ? QByteArray(e->d_name) : rel + '/' + e->d_name;
                struct stat st{};
                if (::fstatat(::dirfd(d), e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0 || (p.rules.skip && p.rules.skip(r, S_ISDIR(st.st_mode)))) continue;
                if (S_ISDIR(st.st_mode)) {
                    look(dir + '/' + e->d_name, r);
                    continue;
                }
                if (!S_ISREG(st.st_mode)) continue;
                const auto it = then.constFind(r);
                if (it != then.constEnd() && it->size == qint64(st.st_size) && it->mtime == qint64(st.st_mtim.tv_sec) * 1000000000LL + st.st_mtim.tv_nsec) continue;
                if (p.rules.share && p.rules.share(r, qint64(st.st_size)) && qint64(st.st_mtim.tv_sec) <= now - p.rules.shareAge) continue;
                sum += qint64(st.st_blocks) * 512;
            }
            ::closedir(d);
        };
        look(QFile::encodeName(p.live), {});
    }
    return sum;
}

// ---- Putting back ---------------------------------------------------------------------

bool Ways::unfinished() const { return QFileInfo::exists(m_folder + QStringLiteral("/doing.json")); }

bool Ways::write(const Doing &d)
{
    if (!writeJson(m_folder + QStringLiteral("/doing.json"), d.toJson())) return false;
    syncFolder(m_folder);
    return true;
}

bool Ways::read(Doing *d) const
{
    const QJsonObject o = readJson(m_folder + QStringLiteral("/doing.json"));
    if (o.value(QLatin1String("v")).toInt() != 1) return false;
    d->way = o.value(QLatin1String("way")).toString();
    d->undo = o.value(QLatin1String("undo")).toString();
    d->step = o.value(QLatin1String("step")).toString();
    d->back = o.value(QLatin1String("back")).toBool();
    d->from = o.value(QLatin1String("from")).toObject();
    d->to = o.value(QLatin1String("to")).toObject();
    d->extra = o.value(QLatin1String("extra")).toObject();
    for (const QJsonValue &v : o.value(QLatin1String("parts")).toArray())
        d->parts << Doing::P{v[QLatin1String("name")].toString(), v[QLatin1String("live")].toString(), v[QLatin1String("ready")].toString().toULongLong()};
    return !d->step.isEmpty();
}

// Each part's two folders change places, unless they have already: the copy
// made ready is known by its folder's number
bool Ways::swap(Doing &d, bool back, QString *why)
{
    for (const Doing::P &p : std::as_const(d.parts)) {
        const QByteArray live = QFile::encodeName(p.live), other = ready(p.name);
        const bool inPlace = inodeOfFolder(live) == p.ready;
        if (inPlace != back) continue;
        here(back ? "swapping back" : "swapping");
        if (!exchange(live, other)) {
            *why = QStringLiteral("%1: %2").arg(p.live, QString::fromLocal8Bit(std::strerror(errno)));
            return false;
        }
        syncFolder(QFileInfo(p.live).path());
        syncFolder(m_folder + QStringLiteral("/ready"));
        here(back ? "swapped back" : "swapped");
    }
    return true;
}

// A way's part, copied in full to `to`. It has to be all there, as it was written down
bool Ways::copyOut(const Way &from, const QString &part, const QByteArray &to, QString *why)
{
    const QByteArray there = QFile::encodeName(pathOf(from, part));
    const QString way = m_folder + QStringLiteral("/way-") + from.id;
    const Index then = indexOf(way, part);
    TreeRules rules;
    rules.share = [&then](const QByteArray &path, qint64) { const auto it = then.constFind(path); return it != then.constEnd() && it->shared; };
    Index index;
    TreeDone done;
    bool whole = true;
    for (auto it = then.constBegin(); it != then.constEnd() && whole; ++it) {
        struct stat st{};
        const bool is = ::lstat((there + '/' + it.key()).constData(), &st) == 0;
        whole = is && (it->type != 'f' || (qint64(st.st_size) == it->size && qint64(st.st_mtim.tv_sec) * 1000000000LL + st.st_mtim.tv_nsec == it->mtime));
    }
    // A part it didn't have then (a settings folder made since): an empty one
    const bool none = !QFileInfo::exists(way + u'/' + part + QStringLiteral(".index"));
    if (none ? QDir().mkdir(QFile::decodeName(to)) : whole && copyTree(there, to, {}, nullptr, rules, &index, &done) && index.size() == then.size()) return true;
    *why = whole && !done.error.isEmpty() ? done.error : QStringLiteral("that day isn’t whole any more");
    return false;
}

// Changing back needs the other folder, and repairing a disk can lose one: it's
// made again from what was set aside, or the app would never open again
bool Ways::readyAgain(const Doing &d, QString *why)
{
    for (const Doing::P &p : std::as_const(d.parts)) {
        if (inodeOfFolder(QFile::encodeName(p.live)) != p.ready || QFileInfo::exists(QFile::decodeName(ready(p.name)))) continue;
        Way undo;
        const QByteArray making = ready(p.name) + ".again";
        removeTree(making);
        if (!find(d.undo, &undo) || undo.hurt || !QDir().mkpath(m_folder + QStringLiteral("/ready"))) {
            *why = QStringLiteral("what was set aside isn’t there any more");
            return false;
        }
        // (under another name until it's on the disk, whole)
        if (!copyOut(undo, p.name, making, why)) return false;
        if (!syncDisk(QFile::encodeName(m_folder)) || ::rename(making.constData(), ready(p.name).constData()) != 0) {
            *why = QStringLiteral("it couldn’t be written onto the disk");
            return false;
        }
    }
    return true;
}

void Ways::done()
{
    QFile::remove(m_folder + QStringLiteral("/doing.json"));
    syncFolder(m_folder);
    here("done");
    removeTree(QFile::encodeName(m_folder + QStringLiteral("/ready")));
}

bool Ways::putBack(Locker &locker, const QString &id, bool check, const QJsonObject &extra, QString *undo, QString *why, const Say &say)
{
    const auto tell = [&say](const char *step, double part = 0) { if (say) say(QString::fromLatin1(step), part); };
    Way to;
    if (!find(id, &to) || to.hurt) {
        *why = QStringLiteral("no such way back");
        return false;
    }
    tell("closing");
    if (!locker.close(why)) return false;
    if (unfinished()) {
        recover(locker);
        if (unfinished()) {   // its folders are still between two days: nothing new on top of that
            *why = QStringLiteral("an earlier putting back isn’t finished");
            return false;
        }
    }
    leftovers();
    const QList<Part> parts = locker.parts();

    // 1. What is there now is kept first, so this can be undone
    tell("aside");
    Way now;
    now.why = QStringLiteral("undo");
    now.state = locker.state();
    now.version = now.state.value(QLatin1String("version")).toString();
    if (!take(parts, &now, why)) return false;
    here("aside");

    // 2. The way, copied in full beside it
    tell("opening");
    Doing d;
    d.way = id;
    d.undo = now.id;
    d.from = now.state;
    d.to = to.state;
    d.extra = extra;
    if (!QDir().mkpath(m_folder + QStringLiteral("/ready"))) {
        *why = QStringLiteral("no folder to make it ready in");
        return false;
    }
    int n = 0;
    for (const Part &p : parts) {
        if (!copyOut(to, p.name, ready(p.name), why)) {
            drop(now.id);
            leftovers();
            return false;
        }
        if (!QFileInfo::exists(p.live) && !QDir().mkpath(p.live)) {
            *why = QStringLiteral("%1 isn’t there").arg(p.live);
            drop(now.id);
            leftovers();
            return false;
        }
        d.parts << Doing::P{p.name, p.live, inodeOfFolder(ready(p.name))};
        tell("opening", double(++n) / double(parts.size()));
    }
    here("ready");
    if (!syncDisk(QFile::encodeName(m_folder))) {
        *why = QStringLiteral("it couldn’t be written onto the disk");
        drop(now.id);
        leftovers();
        return false;
    }

    // 3. From here on, whatever happens, it's finished or taken back
    const auto giveUp = [&](const QString &reason) {
        tell("back");
        d.back = true;
        d.step = QStringLiteral("program");
        write(d);
        here("back");
        *why = reason;
        QString ignored;
        locker.program(d.from, &ignored);
        // A folder that can't change back is still in "ready", and it's the app's
        // own of today: both stay, with the note, until recover() gets it done
        if (QString stuck; !swap(d, true, &stuck)) {
            *why += QStringLiteral("; ") + stuck;
            return false;
        }
        locker.finish(d.from);
        done();
        drop(now.id);
        return false;
    };
    d.step = QStringLiteral("program");
    if (!write(d)) {
        *why = QStringLiteral("it couldn’t be written down");
        drop(now.id);
        leftovers();
        return false;
    }
    here("written down");
    tell("program");
    QString reason;
    locker.wishes(extra);
    if (!locker.program(d.to, &reason)) return giveUp(reason);
    here("program");
    d.step = QStringLiteral("swap");
    if (!write(d)) return giveUp(QStringLiteral("it couldn’t be written down"));
    if (!swap(d, false, &reason)) return giveUp(reason);
    d.step = QStringLiteral("finish");
    write(d);
    here("finish");
    locker.finish(d.to);
    if (check) {
        d.step = QStringLiteral("check");
        write(d);
        here("checking");
        tell("checking");
        if (!locker.starts(&reason)) {
            // Closed again whatever it's doing, then back to how it was
            QString ignored;
            locker.close(&ignored);
            return giveUp(reason);
        }
    }
    done();
    fewAside();
    if (undo) *undo = now.id;
    return true;
}

// Each putting back sets the present aside; after the third, trying one day
// after another, the oldest of those goes
void Ways::fewAside()
{
    QStringList aside;
    for (const Way &w : list())
        if (w.why == QLatin1String("undo")) aside << w.id;
    while (aside.size() > kMostAside) drop(aside.takeFirst());
}

bool Ways::mayOpen(Locker &locker, QString *did)
{
    const QString r = unfinished() ? recover(locker) : QString();
    if (did) *did = r;
    return !unfinished();
}

QString Ways::recover(Locker &locker)
{
    Doing d;
    if (!read(&d)) {
        QFile::remove(m_folder + QStringLiteral("/doing.json"));
        leftovers();
        return {};
    }
    QString why;
    if (!locker.close(&why)) return {};
    locker.wishes(d.extra);
    if (!d.back && (d.step == QLatin1String("program") || d.step == QLatin1String("swap"))) {
        // (the program's version may need the internet: then it's taken back)
        if (!locker.program(d.to, &why) || !swap(d, false, &why)) {
            d.back = true;
            write(d);
        }
    }
    if (d.back) {
        locker.program(d.from, &why);
        if (!readyAgain(d, &why) || !swap(d, true, &why)) return {};
        locker.finish(d.from);
        done();
        drop(d.undo);
        return QStringLiteral("undone");
    }
    locker.finish(d.to);
    done();
    fewAside();
    return QStringLiteral("done");
}
}
