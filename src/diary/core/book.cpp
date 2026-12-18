#include "book.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace diary
{
namespace
{
int at(const QDateTime &t) { return qBound(0, int(t.time().msecsSinceStartOfDay() / 1000), kDaySeconds - 1); }

QJsonArray spansOut(const QList<Span> &spans)
{
    QJsonArray a;
    for (const Span &s : spans) a.append(QJsonArray{s.from, s.to});
    return a;
}

QList<Span> spansIn(const QJsonValue &v)
{
    QList<Span> out;
    for (const QJsonValue &x : v.toArray()) {
        const QJsonArray a = x.toArray();
        const Span s{qBound(0, a.at(0).toInt(), kDaySeconds), qBound(0, a.at(1).toInt(), kDaySeconds)};
        if (s.to >= s.from) addSpan(&out, s);
    }
    return out;
}

QJsonObject readJson(const QString &path, bool *there = nullptr)
{
    QFile f(path);
    const bool ok = f.open(QIODevice::ReadOnly);
    if (there) *there = ok;
    return ok ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

// Written over before it goes: these name people's files. (The disk is
// encrypted too; what a memory card or an SSD keeps aside isn't in reach.)
void wipe(const QString &path)
{
    const QByteArray name = QFile::encodeName(path);
    const int fd = ::open(name.constData(), O_RDWR | O_NOFOLLOW | O_CLOEXEC);
    struct stat st{};
    if (fd >= 0 && ::fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_nlink == 1) {
        static const QByteArray zeros(1 << 16, '\0');
        for (off_t at = 0; at < st.st_size;) {
            const ssize_t n = ::pwrite(fd, zeros.constData(), size_t(qMin<off_t>(zeros.size(), st.st_size - at)), at);
            if (n <= 0) break;
            at += n;
        }
        ::fdatasync(fd);
    }
    if (fd >= 0) ::close(fd);
    ::unlink(name.constData());
}

bool writeJson(const QString &path, const QJsonObject &o)
{
    // What was there keeps a name until it's written over (wipe): a power cut
    // in between leaves it to be found (sweep)
    const QByteArray was = QFile::encodeName(path), going = was + ".going";
    const bool old = ::link(was.constData(), going.constData()) == 0 || errno == EEXIST;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
    const bool ok = f.commit();
    if (old && ok) wipe(QFile::decodeName(going));
    else if (old) ::unlink(going.constData());
    return ok;
}

// One of the caller's folders holds this path
bool within(const QString &path, const QStringList &folders)
{
    for (const QString &f : folders)
        if (path == f || path.startsWith(f + u'/')) return true;
    return false;
}

// Absolute, clean, and not everything there is
QStringList cleanFolders(const QStringList &folders)
{
    QStringList out;
    for (const QString &f : folders.mid(0, 2000)) {
        const QString c = QDir::cleanPath(f);
        if (c.startsWith(u'/') && c.size() > 1 && c.size() < 4096) out << c;
    }
    return out;
}
}

void addSpan(QList<Span> *spans, Span s, int gap)
{
    for (qsizetype i = 0; i < spans->size();) {
        const Span &x = spans->at(i);
        if (x.to + gap < s.from || x.from > s.to + gap) {
            ++i;
            continue;
        }
        s.from = qMin(s.from, x.from);
        s.to = qMax(s.to, x.to);
        spans->removeAt(i);
    }
    const auto place = std::lower_bound(spans->begin(), spans->end(), s, [](const Span &a, const Span &b) { return a.from < b.from; });
    spans->insert(place, s);
}

int seconds(const QList<Span> &spans)
{
    int n = 0;
    for (const Span &s : spans) n += s.to - s.from;
    return n;
}

// ---- One app's day -----------------------------------------------------------

bool AppDay::empty() const
{
    return open.isEmpty() && mic.isEmpty() && camera.isEmpty() && files.isEmpty() && sites.isEmpty() && passwords.isEmpty() && crashes.isEmpty()
        && updates.isEmpty() && putBack.isEmpty() && moreFiles == 0;
}

int AppDay::reached() const
{
    int n = 0;
    for (const SiteUse &s : sites) n += s.n > s.stopped ? 1 : 0;
    return n;
}

int AppDay::stopped() const
{
    int n = 0;
    for (const SiteUse &s : sites) n += s.stopped > 0 && s.n <= s.stopped ? 1 : 0;
    return n;
}

qint64 AppDay::bytes() const
{
    qint64 n = 0;
    for (const SiteUse &s : sites) n += s.bytes;
    return n;
}

QJsonObject AppDay::sums() const
{
    const int open_ = seconds(open);
    return {{"minutes", open_ > 0 ? qMax(1, (open_ + 30) / 60) : 0}, {"files", fileCount()}, {"sites", reached()}, {"stopped", stopped()}, {"bytes", bytes()},
            {"mic", seconds(mic)}, {"camera", seconds(camera)}, {"passwords", int(passwords.size())}, {"crashes", int(crashes.size())}};
}

QJsonObject AppDay::toJson() const
{
    QJsonArray f, s, p, c;
    QList<FileUse> byTime = files.values();
    std::stable_sort(byTime.begin(), byTime.end(), [](const FileUse &a, const FileUse &b) { return a.first < b.first; });
    for (const FileUse &x : std::as_const(byTime)) f.append(QJsonObject{{"path", x.path}, {"first", x.first}, {"last", x.last}, {"n", x.n}, {"changed", x.changed}});
    for (const SiteUse &x : sites) {
        QJsonArray times;
        for (int t : x.at) times.append(t);
        s.append(QJsonObject{{"host", x.host}, {"bytes", x.bytes}, {"up", x.up}, {"n", x.n}, {"stopped", x.stopped}, {"why", x.why}, {"at", times}});
    }
    for (const Asked &x : passwords) p.append(QJsonObject{{"at", x.at}, {"what", x.what}, {"words", x.words}, {"said", x.said}});
    for (int t : crashes) c.append(QJsonObject{{"at", t}});
    return {{"name", name}, {"icon", icon}, {"open", spansOut(open)}, {"mic", spansOut(mic)}, {"camera", spansOut(camera)}, {"files", f}, {"moreFiles", moreFiles},
            {"sites", s}, {"passwords", p}, {"crashes", c}, {"updates", updates}, {"putBack", putBack}};
}

AppDay AppDay::fromJson(const QJsonObject &o)
{
    AppDay d;
    d.name = o.value(QLatin1String("name")).toString();
    d.icon = o.value(QLatin1String("icon")).toString();
    d.open = spansIn(o.value(QLatin1String("open")));
    d.mic = spansIn(o.value(QLatin1String("mic")));
    d.camera = spansIn(o.value(QLatin1String("camera")));
    for (const QJsonValue &v : o.value(QLatin1String("files")).toArray()) {
        const QJsonObject x = v.toObject();
        const QString path = x.value(QLatin1String("path")).toString();
        if (!path.isEmpty()) d.files.insert(path, {path, x.value(QLatin1String("first")).toInt(), x.value(QLatin1String("last")).toInt(),
                                                   x.value(QLatin1String("n")).toInt(), x.value(QLatin1String("changed")).toBool()});
    }
    d.moreFiles = o.value(QLatin1String("moreFiles")).toInt();
    for (const QJsonValue &v : o.value(QLatin1String("sites")).toArray()) {
        const QJsonObject x = v.toObject();
        SiteUse s{x.value(QLatin1String("host")).toString(), x.value(QLatin1String("why")).toString(), x.value(QLatin1String("bytes")).toInteger(),
                  x.value(QLatin1String("up")).toInteger(), x.value(QLatin1String("n")).toInt(), x.value(QLatin1String("stopped")).toInt(), {}};
        for (const QJsonValue &t : x.value(QLatin1String("at")).toArray()) s.at << t.toInt();
        if (!s.host.isEmpty()) d.sites.insert(s.host, s);
    }
    for (const QJsonValue &v : o.value(QLatin1String("passwords")).toArray()) {
        const QJsonObject x = v.toObject();
        d.passwords << Asked{x.value(QLatin1String("at")).toInt(), x.value(QLatin1String("what")).toString(), x.value(QLatin1String("words")).toString(),
                             x.value(QLatin1String("said")).toBool()};
    }
    for (const QJsonValue &v : o.value(QLatin1String("crashes")).toArray()) d.crashes << v.toObject().value(QLatin1String("at")).toInt();
    d.updates = o.value(QLatin1String("updates")).toArray();
    d.putBack = o.value(QLatin1String("putBack")).toArray();
    return d;
}

// ---- Settings ------------------------------------------------------------------

QJsonObject Settings::toJson() const
{
    return {{"files", files}, {"sites", sites}, {"devices", devices}, {"passwords", passwords}, {"days", days}, {"wayDays", wayDays},
            {"leftOut", QJsonArray::fromStringList(leftOut)}};
}

Settings Settings::fromJson(const QJsonObject &o)
{
    Settings s;
    s.apply(o);
    return s;
}

QString Settings::apply(const QJsonObject &o)
{
    Settings next = *this;
    const auto flag = [&o](const char *key, bool *to) { if (o.contains(QLatin1String(key))) *to = o.value(QLatin1String(key)).toBool(true); };
    flag("files", &next.files);
    flag("sites", &next.sites);
    flag("devices", &next.devices);
    flag("passwords", &next.passwords);
    if (o.contains(QLatin1String("days"))) {
        next.days = o.value(QLatin1String("days")).toInt();
        if (next.days != 7 && next.days != 30 && next.days != 90) return QStringLiteral("7, 30 or 90 days.");
    }
    if (o.contains(QLatin1String("wayDays"))) {
        next.wayDays = o.value(QLatin1String("wayDays")).toInt();
        if (next.wayDays != 3 && next.wayDays != 7 && next.wayDays != 14) return QStringLiteral("3, 7 or 14 days.");
    }
    if (o.contains(QLatin1String("leftOut"))) {
        next.leftOut.clear();
        for (const QJsonValue &v : o.value(QLatin1String("leftOut")).toArray()) {
            const Key k = parseKey(v.toString());
            if (!k.valid() || next.leftOut.size() >= 500) return QStringLiteral("Not an app in a locker.");
            if (!next.leftOut.contains(k.text())) next.leftOut << k.text();
        }
    }
    *this = next;
    return {};
}

bool Settings::less(const Settings &next) const
{
    if ((files && !next.files) || (sites && !next.sites) || (devices && !next.devices) || (passwords && !next.passwords)) return true;
    if (next.days < days || next.wayDays < wayDays) return true;
    for (const QString &k : next.leftOut)
        if (!leftOut.contains(k)) return true;
    return false;
}

bool Settings::writes(const QString &key) const
{
    if (leftOut.contains(key)) return false;
    const Key k = parseKey(key);
    return k.valid() && !leftOut.contains(k.locker());
}

// ---- The book -------------------------------------------------------------------

Book::Book(const QString &folder) : m_folder(folder)
{
    QDir().mkpath(folder);
    for (const QString &left : QDir(folder).entryList({QStringLiteral("*.going")}, QDir::Files | QDir::Hidden)) wipe(folder + u'/' + left);
    m_settings = Settings::fromJson(readJson(folder + QStringLiteral("/settings.json")));
}

bool Book::setSettings(const Settings &s)
{
    m_settings = s;
    // Left out means nothing is written down, and what was is forgotten
    for (const QString &k : s.leftOut) clear(k);
    return writeJson(m_folder + QStringLiteral("/settings.json"), s.toJson());
}

QString Book::fileOf(const QDate &d) const { return m_folder + u'/' + d.toString(Qt::ISODate) + QStringLiteral(".json"); }

QList<QDate> Book::dates() const
{
    QSet<QDate> all;
    for (const QString &f : QDir(m_folder).entryList({QStringLiteral("2*-*-*.json")}, QDir::Files)) {
        const QDate d = QDate::fromString(f.left(10), Qt::ISODate);
        if (d.isValid()) all.insert(d);
    }
    for (auto it = m_days.constBegin(); it != m_days.constEnd(); ++it)
        if (!it->isEmpty()) all.insert(it.key());
    QList<QDate> out(all.begin(), all.end());
    std::sort(out.begin(), out.end());
    return out;
}

Day &Book::load(const QDate &d)
{
    const auto it = m_days.find(d);
    if (it != m_days.end()) return *it;
    Day day;
    const QJsonObject apps = readJson(fileOf(d)).value(QLatin1String("apps")).toObject();
    for (auto a = apps.begin(); a != apps.end(); ++a)
        if (parseKey(a.key()).valid()) day.insert(a.key(), AppDay::fromJson(a.value().toObject()));
    return *m_days.insert(d, day);
}

const Day &Book::day(const QDate &d) { return load(d); }

AppDay *Book::write(const QDateTime &t, const QString &key, const QString &name, const QString &icon)
{
    if (!t.isValid() || !m_settings.writes(key)) return nullptr;
    AppDay &a = load(t.date())[key];
    if (!name.isEmpty()) a.name = name.left(200);
    if (!icon.isEmpty()) a.icon = icon.left(400);
    m_dirty.insert(t.date());
    return &a;
}

void Book::file(const QDateTime &t, const QString &key, const QString &name, const QString &icon, const QString &path, bool changed)
{
    if (!m_settings.files || path.isEmpty() || path.size() > 4096) return;
    AppDay *a = write(t, key, name, icon);
    if (!a) return;
    const int when = at(t);
    if (const auto it = a->files.find(path); it != a->files.end()) {
        if (when != it->last || changed != it->changed) it->n += 1;   // (its first look at a file is often several openings in a row)
        it->last = qMax(it->last, when);
        it->changed |= changed;
        return;
    }
    if (a->files.size() >= kMostFiles) {
        const size_t h = qHash(path);
        if (a->counted.contains(h)) return;
        if (a->counted.size() < 200000) a->counted.insert(h);
        ++a->moreFiles;
        return;
    }
    a->files.insert(path, {path, when, when, 1, changed});
}

void Book::span(const QDateTime &from, const QDateTime &to, const QString &key, const QString &name, const QString &icon, const QString &what)
{
    if (!from.isValid() || !to.isValid() || to < from || from.daysTo(to) > 3) return;
    const bool device = what == QLatin1String("mic") || what == QLatin1String("camera");
    if (device && !m_settings.devices) return;
    for (QDate d = from.date(); d <= to.date(); d = d.addDays(1)) {
        const Span s{d == from.date() ? at(from) : 0, d == to.date() ? at(to) : kDaySeconds};
        if (AppDay *a = write(QDateTime(d, QTime(0, 0)), key, name, icon))
            addSpan(what == QLatin1String("mic") ? &a->mic : what == QLatin1String("camera") ? &a->camera : &a->open, s, device ? 0 : 2);
    }
}

QJsonObject Book::appDay(const QString &key, const QDate &d)
{
    const Day &day = load(d);
    QJsonObject o = day.value(key).toJson();
    const QJsonObject sums = day.value(key).sums();
    for (auto it = sums.begin(); it != sums.end(); ++it)
        if (!o.contains(it.key())) o.insert(it.key(), it.value());
    o.insert(QLatin1String("key"), key);
    o.insert(QLatin1String("kind"), kindName(parseKey(key).kind));
    o.insert(QLatin1String("day"), d.toString(Qt::ISODate));
    // What its box reached: the apps of a box go online together
    const Key k = parseKey(key);
    if (k.kind == Kind::Box && !k.id.isEmpty()) {
        QJsonArray sites = o.value(QLatin1String("sites")).toArray();
        const QJsonArray shared = day.value(k.locker()).toJson().value(QLatin1String("sites")).toArray();
        for (const QJsonValue &v : shared) {
            QJsonObject s = v.toObject();
            s.insert(QLatin1String("box"), true);
            sites.append(s);
        }
        o.insert(QLatin1String("sites"), sites);
    }
    return o;
}

bool closedByItself(bool first, qint64 run, qint64 gone, bool open, qint64 closed)
{
    // A program that fell over keeps its window until it's gone (100 ms after it fell, on
    // a fast computer), and the desktop hears of that a moment later still. The two
    // clocks are the same one, read by two programs
    constexpr qint64 kApart = 25;
    const bool windowWent = closed >= run && !open, together = closed + kApart >= gone;
    return first ? !windowWent || together : windowWent && together;
}

bool outOfTheOrdinary(int n, const QList<int> &before)
{
    // Not in an app's first days, not for a handful, and well above its most
    if (before.size() < 3 || n < 30) return false;
    return n > 3 * *std::max_element(before.begin(), before.end());
}

QJsonObject Book::week(int days, const QDate &today)
{
    days = qBound(1, days, 90);
    const QDate first = today.addDays(1 - days);
    const QList<QDate> all = dates();

    QJsonArray names;
    for (QDate d = first; d <= today; d = d.addDays(1)) names.append(d.toString(Qt::ISODate));

    QStringList keys;
    for (const QDate &d : all) {
        if (d < first || d > today) continue;
        const Day &day = load(d);
        for (auto it = day.constBegin(); it != day.constEnd(); ++it)
            if (!it->empty() && !keys.contains(it.key())) keys << it.key();
    }

    static const QStringList sumKeys{"minutes", "files", "sites", "stopped", "bytes", "mic", "camera", "passwords", "crashes"};
    QJsonArray apps, unusual;
    for (const QString &key : std::as_const(keys)) {
        const Key k = parseKey(key);
        QString name, icon;
        QDate since;
        QList<int> before;                  // its files on the days before, for what's out of the ordinary
        QHash<QString, qint64> total;
        QJsonArray list;
        QDateTime update, old;              // the last update before its crashes; when it was last seen without it
        QList<QDateTime> crashes;
        QJsonObject found;
        QHash<QDate, QJsonObject> byDay;
        for (const QDate &d : all) {
            if (d > today) break;
            const auto it = load(d).constFind(key);
            if (it == load(d).constEnd() || it->empty()) continue;
            if (!since.isValid()) since = d;
            if (!it->name.isEmpty()) name = it->name;
            if (!it->icon.isEmpty()) icon = it->icon;
            QJsonObject s = it->sums();
            const int files = it->fileCount();
            const bool hot = outOfTheOrdinary(files, before);
            if (hot && d >= first)
                found = {{"kind", "files"}, {"key", key}, {"name", name}, {"day", d.toString(Qt::ISODate)}, {"n", files},
                         {"usual", *std::max_element(before.constBegin(), before.constEnd())}, {"online", it->reached() > 0}};
            before << files;
            for (const QJsonValue &u : it->updates) {
                const QDateTime t = QDateTime(d, QTime(0, 0)).addSecs(u.toObject().value(QLatin1String("at")).toInt());
                if (!update.isValid() || t > update) {
                    const qint64 after = u.toObject().value(QLatin1String("after")).toInteger();
                    update = t;
                    old = after > 0 && after < t.toSecsSinceEpoch() ? QDateTime::fromSecsSinceEpoch(after) : t;
                    crashes.removeIf([&old](const QDateTime &c) { return c <= old; });
                }
            }
            for (const QJsonValue &u : it->putBack) {   // put back: counted from there
                const QDateTime t = QDateTime(d, QTime(0, 0)).addSecs(u.toObject().value(QLatin1String("at")).toInt());
                crashes.removeIf([&t](const QDateTime &c) { return c <= t; });
                if (update.isValid() && t > update) update = {};
            }
            for (int c : it->crashes) {
                const QDateTime t = QDateTime(d, QTime(0, 0)).addSecs(c);
                const bool before_ = std::any_of(it->putBack.begin(), it->putBack.end(), [c](const QJsonValue &u) { return u.toObject().value(QLatin1String("at")).toInt() >= c; });
                if (!before_ && !(update.isValid() && t <= old)) crashes << t;
            }
            if (d < first) continue;
            s.insert(QLatin1String("hot"), hot);
            s.insert(QLatin1String("day"), d.toString(Qt::ISODate));
            byDay.insert(d, s);
            for (const QString &x : sumKeys) total[x] += s.value(x).toInteger();
        }
        for (QDate d = first; d <= today; d = d.addDays(1)) {
            QJsonObject s = byDay.value(d);
            if (s.isEmpty()) {
                s = AppDay().sums();
                s.insert(QLatin1String("hot"), false);
                s.insert(QLatin1String("day"), d.toString(Qt::ISODate));
            }
            list.append(s);
        }
        QJsonObject sum;
        for (const QString &x : sumKeys) sum.insert(x, total.value(x));
        // (files and sites over several days: each one once)
        QSet<QString> files, sites, stopped;
        int more = 0;
        for (QDate d = first; d <= today; d = d.addDays(1)) {
            const AppDay a = load(d).value(key);
            for (auto it = a.files.constBegin(); it != a.files.constEnd(); ++it) files.insert(it.key());
            for (const SiteUse &u : a.sites) (u.n > u.stopped ? sites : stopped).insert(u.host);
            more += a.moreFiles;
        }
        sum.insert(QLatin1String("files"), int(files.size()) + more);
        sum.insert(QLatin1String("sites"), int(sites.size()));
        sum.insert(QLatin1String("stopped"), int(stopped.size()));

        apps.append(QJsonObject{{"key", key}, {"name", name}, {"icon", icon}, {"kind", kindName(k.kind)}, {"box", k.box}, {"since", since.toString(Qt::ISODate)},
                                {"total", sum}, {"days", list}});
        if (!found.isEmpty()) unusual.append(found);
        const auto recent = [&](const QDateTime &t) { return t.date() >= first; };
        const int n = int(std::count_if(crashes.constBegin(), crashes.constEnd(), recent));
        if (n >= 3)
            unusual.append(QJsonObject{{"kind", "crashes"}, {"key", key}, {"name", name}, {"day", crashes.last().date().toString(Qt::ISODate)}, {"n", n},
                                       {"since", update.isValid() ? "update" : ""}, {"update", update.isValid() ? update.date().toString(Qt::ISODate) : QString()}});
    }
    // The newest first, as the page shows them; apps by how much they were used
    const auto sorted = [](const QJsonArray &a, auto less) {
        QList<QJsonValue> l(a.begin(), a.end());
        std::stable_sort(l.begin(), l.end(), less);
        QJsonArray out;
        for (const QJsonValue &v : std::as_const(l)) out.append(v);
        return out;
    };
    apps = sorted(apps, [](const QJsonValue &a, const QJsonValue &b) {
        return a[QLatin1String("total")][QLatin1String("minutes")].toInteger() > b[QLatin1String("total")][QLatin1String("minutes")].toInteger();
    });
    unusual = sorted(unusual, [](const QJsonValue &a, const QJsonValue &b) { return a[QLatin1String("day")].toString() > b[QLatin1String("day")].toString(); });
    return {{"today", today.toString(Qt::ISODate)}, {"days", names}, {"apps", apps}, {"unusual", unusual}};
}

void Book::clear(const QString &key)
{
    const QString box = parseKey(key).kind == Kind::Box && parseKey(key).id.isEmpty() ? key + u':' : QString();
    for (const QDate &d : dates()) {
        Day &day = load(d);
        const qsizetype was = day.size();
        if (key.isEmpty()) day.clear();
        else day.removeIf([&](Day::iterator it) { return it.key() == key || (!box.isEmpty() && it.key().startsWith(box)); });
        if (day.size() != was) m_dirty.insert(d);
    }
    save();
}

// ---- Travel mode (src/travel): folders packed away take their names along -------

QJsonObject Book::takeOut(const QStringList &asked)
{
    const QStringList folders = cleanFolders(asked);
    QJsonObject days;
    for (const QDate &d : dates()) {
        QJsonObject apps;
        const Day &day = load(d);
        for (auto it = day.constBegin(); it != day.constEnd(); ++it) {
            AppDay part;
            part.name = it->name;
            part.icon = it->icon;
            for (const FileUse &f : it->files)
                if (within(f.path, folders)) part.files.insert(f.path, f);
            for (const Asked &a : it->passwords)
                if (std::any_of(folders.begin(), folders.end(), [&a](const QString &f) { return a.words.contains(f); })) part.passwords << a;
            if (!part.empty()) apps.insert(it.key(), part.toJson());
        }
        if (!apps.isEmpty()) days.insert(d.toString(Qt::ISODate), apps);
    }
    return {{"v", 1}, {"days", days}};
}

void Book::forget(const QStringList &asked)
{
    const QStringList folders = cleanFolders(asked);
    if (folders.isEmpty()) return;
    for (const QDate &d : dates()) {
        Day &day = load(d);
        bool any = false;
        for (auto it = day.begin(); it != day.end(); ++it) {
            any = it->files.removeIf([&](QMap<QString, FileUse>::iterator f) { return within(f.key(), folders); }) > 0 || any;
            any = it->passwords.removeIf([&](const Asked &a) { return std::any_of(folders.begin(), folders.end(), [&a](const QString &f) { return a.words.contains(f); }); }) > 0 || any;
        }
        if (any) m_dirty.insert(d);
    }
    save();
}

bool Book::putBack(const QJsonObject &o, const QString &home, const QDate &today)
{
    const QJsonObject days = o.value(QLatin1String("days")).toObject();
    if (o.value(QLatin1String("v")).toInt() != 1 || days.size() > 100) return false;
    const auto line = [](const QString &s, int most) { return s.simplified().left(most); };
    for (auto d = days.begin(); d != days.end(); ++d) {
        const QDate date = QDate::fromString(d.key(), Qt::ISODate);
        if (!date.isValid() || date > today || date.daysTo(today) >= m_settings.days) continue;
        const QJsonObject apps = d.value().toObject();
        int n = 0;
        for (auto a = apps.begin(); a != apps.end() && ++n <= 1000; ++a) {
            const Key key = parseKey(a.key());
            if (!key.valid() || !m_settings.files) continue;
            // (its other fields are ignored: only what takeOut gives comes back)
            const AppDay part = AppDay::fromJson(a.value().toObject());
            AppDay *to = write(QDateTime(date, QTime(0, 0)), key.text());
            if (!to) continue;
            if (to->name.isEmpty()) to->name = line(part.name, 200);
            if (to->icon.isEmpty()) to->icon = line(part.icon, 400);
            for (FileUse f : part.files) {
                f.path = QDir::cleanPath(f.path);
                if (!f.path.startsWith(home + u'/') || f.path.contains(QLatin1String("/.")) || f.path.size() > 4096 || f.path.contains(u'\n')) continue;
                f.first = qBound(0, f.first, kDaySeconds - 1);
                f.last = qBound(f.first, f.last, kDaySeconds - 1);
                f.n = qBound(1, f.n, 1000000);
                const auto have = to->files.find(f.path);
                if (have != to->files.end()) {   // beside what's new; the same again changes nothing
                    have->first = qMin(have->first, f.first);
                    have->last = qMax(have->last, f.last);
                    have->n = qMax(have->n, f.n);
                    have->changed |= f.changed;
                } else if (to->files.size() < kMostFiles) {
                    to->files.insert(f.path, f);
                }
            }
            for (const Asked &p : part.passwords) {
                const Asked clean{qBound(0, p.at, kDaySeconds - 1), line(p.what, 300), line(p.words, 500), p.said};
                const bool have = std::any_of(to->passwords.begin(), to->passwords.end(), [&clean](const Asked &x) { return x.at == clean.at && x.what == clean.what; });
                if (!have && to->passwords.size() < kMostMarks) to->passwords << clean;
            }
        }
    }
    return save();
}

int Book::tidy(const QDate &today)
{
    int went = 0;
    const QDate oldest = today.addDays(1 - m_settings.days);
    for (const QDate &d : dates())
        if (d < oldest || d > today.addDays(2)) {   // (a clock that was wrong for a while)
            wipe(fileOf(d));
            m_days.remove(d);
            m_dirty.remove(d);
            ++went;
        }
    // Days that are done are read again when someone looks
    for (const QDate &d : m_days.keys())
        if (d < today.addDays(-1) && !m_dirty.contains(d)) m_days.remove(d);
    return went;
}

bool Book::save()
{
    bool ok = true;
    for (const QDate &d : QList<QDate>(m_dirty.constBegin(), m_dirty.constEnd())) {
        QJsonObject apps;
        const Day &day = load(d);
        for (auto it = day.constBegin(); it != day.constEnd(); ++it)
            if (!it->empty()) apps.insert(it.key(), it->toJson());
        if (apps.isEmpty()) wipe(fileOf(d));
        else if (!writeJson(fileOf(d), {{"v", 1}, {"apps", apps}})) {
            ok = false;
            continue;
        }
        m_dirty.remove(d);
    }
    return ok;
}
}
