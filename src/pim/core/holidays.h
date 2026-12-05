#pragma once
// Public holidays, worked out on this computer (nothing fetched): fixed days,
// days counted from Easter, "the first Monday in May" and the like, and each
// country's rule for a holiday that falls on a weekend (the UK's substitute
// bank holidays, the US's observed days). Islamic holidays follow the
// tabular Islamic calendar and are marked "expected": the real day depends
// on the moon and may be a day either side.
#include <QDate>
#include <QList>
#include <QPair>
#include <QString>

namespace pim::holidays
{
struct Day
{
    QDate date;
    QString name;
    bool substitute = false;   // a weekday off in place of a weekend holiday
    bool expected = false;     // by the moon: may move a day
};

/** The country's holidays in `year`, in date order. */
QList<Day> forYear(const QString &country, int year);
/** Holidays between two dates (from inclusive, to exclusive). */
QList<Day> between(const QString &country, const QDate &from, const QDate &to);
/** [code, name] of every country with a list here, by name. */
QList<QPair<QString, QString>> countries();
QString countryName(const QString &code);
/** The country this computer's region or time zone suggests ("GB"), or "". */
QString guessCountry();
}
