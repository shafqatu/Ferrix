#pragma once
// One person's diary: what each app in a locker did, a file for each day
// (<folder>/2026-12-18.json, the service's own, CONTRACT.md "Day"). Plain
// counting and plain words; nothing here looks at what's in a file or a page.
#include "keys.h"

#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QSet>
#include <QString>

namespace diary
{
constexpr int kDaySeconds = 24 * 60 * 60;
constexpr int kMostFiles = 1500;      // of one app and day, by name; more are only counted
constexpr int kMostSites = 400;
constexpr int kMostTimes = 96;        // of one site and day: its moments, a quarter of an hour apart
constexpr int kMostMarks = 200;       // password questions, crashes, updates…

struct Span
{
    int from = 0, to = 0;   // seconds since midnight
    bool operator==(const Span &) const = default;
};
/** `s` put in, joined with what it touches (less than `gap` seconds apart); kept in order. */
void addSpan(QList<Span> *spans, Span s, int gap = 0);
int seconds(const QList<Span> &spans);

struct FileUse
{
    QString path;
    int first = 0, last = 0, n = 0;
    bool changed = false;
};
struct SiteUse
{
    QString host, why;      // why it was stopped: you | quiet | noanswer | list:… | ""
    qint64 bytes = 0, up = 0;   // both ways, and the part it sent
    int n = 0, stopped = 0;
    QList<int> at;
};
struct Asked
{
    int at = 0;
    QString what;           // the question's action, as polkit has it
    QString words;          // its message
    bool said = false;      // the password was given
};

/** What one app did on one day. */
struct AppDay
{
    QString name, icon;
    QList<Span> open, mic, camera;
    QMap<QString, FileUse> files;
    int moreFiles = 0;
    QMap<QString, SiteUse> sites;     // by host
    QList<Asked> passwords;
    QList<int> crashes;
    QJsonArray updates, putBack;      // [{at, from, to}], [{at, to, undo}]
    QSet<size_t> counted;             // files past kMostFiles, so one isn't counted twice (not kept)

    bool empty() const;
    int fileCount() const { return int(files.size()) + moreFiles; }
    int reached() const;              // sites it got through to
    int stopped() const;              // sites it was kept from
    qint64 bytes() const;
    QJsonObject sums() const;         // Week's numbers for a day
    QJsonObject toJson() const;
    static AppDay fromJson(const QJsonObject &o);
};

using Day = QHash<QString, AppDay>;   // key → what it did

struct Settings
{
    bool files = true, sites = true, devices = true, passwords = true;
    int days = 30, wayDays = 7;
    QStringList leftOut;
    QJsonObject toJson() const;
    static Settings fromJson(const QJsonObject &o);
    /** `next` keeps less than this: the person's password is asked for. */
    bool less(const Settings &next) const;
    /** Some of them, as a page sends them; "" or what's wrong. */
    QString apply(const QJsonObject &o);
    bool writes(const QString &key) const;   // not left out (a box left out takes its apps along)
};

class Book
{
  public:
    explicit Book(const QString &folder);

    const Settings &settings() const { return m_settings; }
    bool setSettings(const Settings &s);

    /** A day's record of an app, to write in; null when it's left out. `name` is kept if there's none yet. */
    AppDay *write(const QDateTime &at, const QString &key, const QString &name = {}, const QString &icon = {});
    /** A file opened (or changed) at that moment. */
    void file(const QDateTime &at, const QString &key, const QString &name, const QString &icon, const QString &path, bool changed);
    /** A stretch of time: what is open | mic | camera. One over midnight is split. */
    void span(const QDateTime &from, const QDateTime &to, const QString &key, const QString &name, const QString &icon, const QString &what);

    const Day &day(const QDate &d);
    QJsonObject appDay(const QString &key, const QDate &d);
    /** Every app over `days` days up to `today`, with what's out of the ordinary. */
    QJsonObject week(int days, const QDate &today);

    void clear(const QString &key);          // "" for all of it
    /** What names a file in these folders, to take along (travel mode): nothing is removed. */
    QJsonObject takeOut(const QStringList &folders);
    /** Those go for good, from the disk too. */
    void forget(const QStringList &folders);
    /** takeOut()'s, beside what's there since; from outside, so each field is looked at. */
    bool putBack(const QJsonObject &o, const QString &home, const QDate &today);
    /** Days older than the settings say go; how many went. */
    int tidy(const QDate &today);
    /** What changed since last time, onto the disk. */
    bool save();
    bool dirty() const { return !m_dirty.isEmpty(); }

  private:
    QString fileOf(const QDate &d) const;
    Day &load(const QDate &d);
    QList<QDate> dates() const;
    QJsonObject sums(const QString &key, const QDate &d);

    QString m_folder;
    Settings m_settings;
    QHash<QDate, Day> m_days;
    QSet<QDate> m_dirty;
};

/**
 * A program of a Windows app fell over and was gone at `gone` (src/windows/crash.h),
 * the app having been started at `run`. Did it close by itself for the person?
 * `first`: it was the program they started; `open`: the app has a window now; `closed`:
 * when its last window went, 0 if never. All in milliseconds. An app that stumbles on
 * its way out, after its window was closed, lost nothing; and nobody saw a helper go
 * while the app's window stayed.
 */
bool closedByItself(bool first, qint64 run, qint64 gone, bool open, qint64 closed);

/** More than ever before: `n` on a day, and the most on any of the days before it. */
bool outOfTheOrdinary(int n, const QList<int> &before);
}
