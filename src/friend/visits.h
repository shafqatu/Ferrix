// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// What happened while a friend was there (CONTRACT.md, "Files"): written by
// the desktop, shown afterwards by the window and for 30 days by Security
// Center. What was opened, changed and sent; never what was seen or typed.
#include <QCoreApplication>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace friendhelp
{
struct VisitRow {
    qint64 at = 0;                 // seconds since 1970
    bool friends = false;          // the friend did it, with the mouse they were lent
    // opened [app]  set [setting, before, after]  printed [title]  file [name]
    QString what;
    QStringList words;
    QJsonObject back;              // how to change it back (friendhelp.cpp), if it can be
    bool covered = false, wasBack = false;
};

struct VisitPart {                 // from here on: see | point | use | pause
    QString kind;
    qint64 from = 0;
};

struct VisitMark {                 // in | use | mine | pause | on, and one that ends it: stop | left | lost | crash
    qint64 at = 0;
    QString what;
};

struct Visit {
    Q_DECLARE_TR_FUNCTIONS(FriendVisits)
public:
    QString id, name;
    qint64 start = 0, end = 0;
    bool near = false;             // on the same network
    QString window;                // only this one was shown; "": the whole screen
    QList<VisitPart> parts;
    QList<VisitMark> marks;
    QList<VisitRow> rows;

    void part(const QString &kind, qint64 at);
    void mark(const QString &what, qint64 at);
    void row(const VisitRow &r);
    bool over() const;             // it says how it ended
    int files() const;
    int changes() const;

    QJsonObject json() const;
    static bool read(const QJsonObject &o, Visit *v);   // false: not a visit of ours
    /** As the windows show it (src/friend/window/askedapp.h, "after"). */
    QVariantMap view() const;
    QString rowText(const VisitRow &r) const;
    static QString settingName(const QString &key);
    static QString valueName(const QString &key, const QString &value);
};

class VisitBook
{
public:
    static QString path();
    /** Newest first, none older than 30 days. */
    static QList<Visit> load(qint64 now);
    static bool save(const Visit &v, qint64 now);   // adds it, or puts it in the place of the one with its id
    /** Visits the desktop went down in say so, at the time they were last written down. */
    static void finish(qint64 now);
};
}
