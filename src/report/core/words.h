// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The professor's words: ready sentences picked by fixed rules from a week's
// counts (weekly.h). No AI writes any of it. Made when a report is shown, in
// the language the program speaks then; the files keep only the counts.
#include "weekly.h"

#include <QCoreApplication>
#include <QVariantList>
#include <QVariantMap>

namespace weekly
{
class Words
{
    Q_DECLARE_TR_FUNCTIONS(WeeklyReport)
public:
    /** Monday's card: {hello, title, sub, rows: [{icon, text}], foot}. At most four lines. */
    static QVariantMap card(const Week &w, const QJsonObject &week, const QJsonObject &fine, const QDateTime &now);
    /** The whole report, ready to draw (window/ReportPage.qml, QuietPage.qml say how). */
    static QVariantMap report(const Week &w, const QJsonObject &week, const QJsonObject &fine);
    /** "Tiny Tasks goes to 11 new places": the page about one app, or {} . */
    static QVariantMap look(const Week &w, const QJsonObject &week, const QString &id);
    /** One notebook on the shelf: {key, number, year, dates, title, bytes, size, marked}. */
    static QVariantMap notebook(const Week &w, const QJsonObject &week);
    /** Its card under the shelf: three facts [{icon, title, text}]. */
    static QVariantList facts(const Week &w, const QJsonObject &week);
    /** What the AI gets to answer from, and nothing else: [{from, text}], at most five. */
    static QVariantList forAi(const Week &w, const QJsonObject &week, const QJsonObject &fine);

    static QString title(const Week &w);                  // "Week 52"
    static QString dates(const Week &w, bool year = false);   // "21 to 27 December", with the year when it isn't this one's
    static QString size(double bytes);                    // "14.2 GB"
    static QString number(qint64 n);
    static QString minutes(qint64 secs);                  // "48 minutes", "1 h 10 min"
    static QString inCountry(const QString &code);        // "in Germany"
    static QString country(const QString &code);          // "Germany"
    static QString dayName(const QDate &d);               // "Friday"
    /** A program's own name → the app's, as the person knows it ("firefox-esr" → "Firefox"). */
    static QString programName(const QString &program);
};
}
