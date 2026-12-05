#include "holidays.h"

#include <QCalendar>
#include <QLocale>
#include <QObject>
#include <QTimeZone>

#include <algorithm>
#include <cmath>

namespace pim::holidays
{
namespace
{
// F fixed (month a, day b); E Easter + a days; O Orthodox Easter + a days;
// N the c-th weekday b (1 Monday … 7 Sunday; -1 the last) of month a;
// A weekday c on or after month a, day b; B weekday c on or before month a, day b;
// I Islamic month a, day b (tabular; "expected"); J Japan's equinoxes (a: 3 or 9);
// S special rules (by name)
struct Rule
{
    char kind;
    int a, b, c;
    const char *name;
};

enum class Weekend { None, NextWeekday, Observed, NextMonday, Japan };

struct Country
{
    const char *code, *name;
    Weekend weekend;
    std::vector<Rule> rules;
};

const std::vector<Country> &all()
{
    static const std::vector<Country> list{
        {"AT", "Austria", Weekend::None, {{'F', 1, 1, 0, "New Year's Day"}, {'F', 1, 6, 0, "Epiphany"}, {'E', 1, 0, 0, "Easter Monday"},
                                         {'F', 5, 1, 0, "Labour Day"}, {'E', 39, 0, 0, "Ascension Day"}, {'E', 50, 0, 0, "Whit Monday"},
                                         {'E', 60, 0, 0, "Corpus Christi"}, {'F', 8, 15, 0, "Assumption Day"}, {'F', 10, 26, 0, "National Day"},
                                         {'F', 11, 1, 0, "All Saints' Day"}, {'F', 12, 8, 0, "Immaculate Conception"},
                                         {'F', 12, 25, 0, "Christmas Day"}, {'F', 12, 26, 0, "St Stephen's Day"}}},
        {"AU", "Australia", Weekend::NextWeekday, {{'F', 1, 1, 0, "New Year's Day"}, {'F', 1, 26, 0, "Australia Day"}, {'E', -2, 0, 0, "Good Friday"},
                                                   {'E', 1, 0, 0, "Easter Monday"}, {'F', 4, 25, 0, "Anzac Day"}, {'N', 6, 1, 2, "King's Birthday"},
                                                   {'F', 12, 25, 0, "Christmas Day"}, {'F', 12, 26, 0, "Boxing Day"}}},
        {"BE", "Belgium", Weekend::None, {{'F', 1, 1, 0, "New Year's Day"}, {'E', 1, 0, 0, "Easter Monday"}, {'F', 5, 1, 0, "Labour Day"},
                                         {'E', 39, 0, 0, "Ascension Day"}, {'E', 50, 0, 0, "Whit Monday"}, {'F', 7, 21, 0, "National Day"},
                                         {'F', 8, 15, 0, "Assumption Day"}, {'F', 11, 1, 0, "All Saints' Day"}, {'F', 11, 11, 0, "Armistice Day"},
                                         {'F', 12, 25, 0, "Christmas Day"}}},
        {"BR", "Brazil", Weekend::None, {{'F', 1, 1, 0, "New Year's Day"}, {'E', -48, 0, 0, "Carnival"}, {'E', -47, 0, 0, "Carnival"},
                                        {'E', -2, 0, 0, "Good Friday"}, {'F', 4, 21, 0, "Tiradentes"}, {'F', 5, 1, 0, "Labour Day"},
                                        {'E', 60, 0, 0, "Corpus Christi"}, {'F', 9, 7, 0, "Independence Day"}, {'F', 10, 12, 0, "Our Lady of Aparecida"},
                                        {'F', 11, 2, 0, "All Souls' Day"}, {'F', 11, 15, 0, "Republic Day"}, {'F', 11, 20, 0, "Black Consciousness Day"},
                                        {'F', 12, 25, 0, "Christmas Day"}}},
        {"CA", "Canada", Weekend::NextWeekday, {{'F', 1, 1, 0, "New Year's Day"}, {'E', -2, 0, 0, "Good Friday"}, {'B', 5, 24, 1, "Victoria Day"},
                                                {'F', 7, 1, 0, "Canada Day"}, {'N', 9, 1, 1, "Labour Day"}, {'F', 9, 30, 0, "National Day for Truth and Reconciliation"},
                                                {'N', 10, 1, 2, "Thanksgiving"}, {'F', 11, 11, 0, "Remembrance Day"},
                                                {'F', 12, 25, 0, "Christmas Day"}, {'F', 12, 26, 0, "Boxing Day"}}},
        {"CH", "Switzerland", Weekend::None, {{'F', 1, 1, 0, "New Year's Day"}, {'F', 1, 2, 0, "Berchtold's Day"}, {'E', -2, 0, 0, "Good Friday"},
                                             {'E', 1, 0, 0, "Easter Monday"}, {'E', 39, 0, 0, "Ascension Day"}, {'E', 50, 0, 0, "Whit Monday"},
                                             {'F', 8, 1, 0, "Swiss National Day"}, {'F', 12, 25, 0, "Christmas Day"}, {'F', 12, 26, 0, "St Stephen's Day"}}},
        {"DE", "Germany", Weekend::None, {{'F', 1, 1, 0, "New Year's Day"}, {'E', -2, 0, 0, "Good Friday"}, {'E', 1, 0, 0, "Easter Monday"},
                                         {'F', 5, 1, 0, "Labour Day"}, {'E', 39, 0, 0, "Ascension Day"}, {'E', 50, 0, 0, "Whit Monday"},
                                         {'F', 10, 3, 0, "German Unity Day"}, {'F', 12, 25, 0, "Christmas Day"}, {'F', 12, 26, 0, "Second Day of Christmas"}}},
        {"DK", "Denmark", Weekend::None, {{'F', 1, 1, 0, "New Year's Day"}, {'E', -3, 0, 0, "Maundy Thursday"}, {'E', -2, 0, 0, "Good Friday"},
                                         {'E', 1, 0, 0, "Easter Monday"}, {'E', 39, 0, 0, "Ascension Day"}, {'E', 50, 0, 0, "Whit Monday"},
                                         {'F', 6, 5, 0, "Constitution Day"}, {'F', 12, 24, 0, "Christmas Eve"}, {'F', 12, 25, 0, "Christmas Day"},
                                         {'F', 12, 26, 0, "Second Day of Christmas"}}},
        {"ES", "Spain", Weekend::None, {{'F', 1, 1, 0, "New Year's Day"}, {'F', 1, 6, 0, "Epiphany"}, {'E', -2, 0, 0, "Good Friday"},
                                       {'F', 5, 1, 0, "Labour Day"}, {'F', 8, 15, 0, "Assumption Day"}, {'F', 10, 12, 0, "National Day"},
                                       {'F', 11, 1, 0, "All Saints' Day"}, {'F', 12, 6, 0, "Constitution Day"}, {'F', 12, 8, 0, "Immaculate Conception"},
                                       {'F', 12, 25, 0, "Christmas Day"}}},
        {"FI", "Finland", Weekend::None, {{'F', 1, 1, 0, "New Year's Day"}, {'F', 1, 6, 0, "Epiphany"}, {'E', -2, 0, 0, "Good Friday"},
                                         {'E', 1, 0, 0, "Easter Monday"}, {'F', 5, 1, 0, "May Day"}, {'E', 39, 0, 0, "Ascension Day"},
                                         {'A', 6, 19, 5, "Midsummer Eve"}, {'A', 6, 20, 6, "Midsummer Day"}, {'A', 10, 31, 6, "All Saints' Day"},
                                         {'F', 12, 6, 0, "Independence Day"}, {'F', 12, 24, 0, "Christmas Eve"}, {'F', 12, 25, 0, "Christmas Day"},
                                         {'F', 12, 26, 0, "St Stephen's Day"}}},
        {"FR", "France", Weekend::None, {{'F', 1, 1, 0, "New Year's Day"}, {'E', 1, 0, 0, "Easter Monday"}, {'F', 5, 1, 0, "Labour Day"},
                                        {'F', 5, 8, 0, "Victory in Europe Day"}, {'E', 39, 0, 0, "Ascension Day"}, {'E', 50, 0, 0, "Whit Monday"},
                                        {'F', 7, 14, 0, "Bastille Day"}, {'F', 8, 15, 0, "Assumption Day"}, {'F', 11, 1, 0, "All Saints' Day"},
                                        {'F', 11, 11, 0, "Armistice Day"}, {'F', 12, 25, 0, "Christmas Day"}}},
        {"GB", "United Kingdom (England and Wales)", Weekend::NextWeekday,
         {{'F', 1, 1, 0, "New Year's Day"}, {'E', -2, 0, 0, "Good Friday"}, {'E', 1, 0, 0, "Easter Monday"}, {'N', 5, 1, 1, "Early May bank holiday"},
          {'N', 5, 1, -1, "Spring bank holiday"}, {'N', 8, 1, -1, "Summer bank holiday"}, {'F', 12, 25, 0, "Christmas Day"}, {'F', 12, 26, 0, "Boxing Day"}}},
        {"GR", "Greece", Weekend::None, {{'F', 1, 1, 0, "New Year's Day"}, {'F', 1, 6, 0, "Epiphany"}, {'O', -48, 0, 0, "Clean Monday"},
                                        {'F', 3, 25, 0, "Independence Day"}, {'O', -2, 0, 0, "Good Friday"}, {'O', 1, 0, 0, "Easter Monday"},
                                        {'F', 5, 1, 0, "Labour Day"}, {'O', 50, 0, 0, "Whit Monday"}, {'F', 8, 15, 0, "Assumption Day"},
                                        {'F', 10, 28, 0, "Ochi Day"}, {'F', 12, 25, 0, "Christmas Day"}, {'F', 12, 26, 0, "Synaxis of the Mother of God"}}},
        {"IE", "Ireland", Weekend::NextWeekday, {{'F', 1, 1, 0, "New Year's Day"}, {'S', 2, 1, 0, "St Brigid's Day"}, {'F', 3, 17, 0, "St Patrick's Day"},
                                                {'E', 1, 0, 0, "Easter Monday"}, {'N', 5, 1, 1, "May Day"}, {'N', 6, 1, 1, "June bank holiday"},
                                                {'N', 8, 1, 1, "August bank holiday"}, {'N', 10, 1, -1, "October bank holiday"},
                                                {'F', 12, 25, 0, "Christmas Day"}, {'F', 12, 26, 0, "St Stephen's Day"}}},
        {"IN", "India (national holidays)", Weekend::None, {{'F', 1, 26, 0, "Republic Day"}, {'F', 8, 15, 0, "Independence Day"}, {'F', 10, 2, 0, "Gandhi Jayanti"}}},
        {"IT", "Italy", Weekend::None, {{'F', 1, 1, 0, "New Year's Day"}, {'F', 1, 6, 0, "Epiphany"}, {'E', 1, 0, 0, "Easter Monday"},
                                       {'F', 4, 25, 0, "Liberation Day"}, {'F', 5, 1, 0, "Labour Day"}, {'F', 6, 2, 0, "Republic Day"},
                                       {'F', 8, 15, 0, "Ferragosto"}, {'F', 11, 1, 0, "All Saints' Day"}, {'F', 12, 8, 0, "Immaculate Conception"},
                                       {'F', 12, 25, 0, "Christmas Day"}, {'F', 12, 26, 0, "St Stephen's Day"}}},
        {"JP", "Japan", Weekend::Japan, {{'F', 1, 1, 0, "New Year's Day"}, {'N', 1, 1, 2, "Coming of Age Day"}, {'F', 2, 11, 0, "National Foundation Day"},
                                        {'F', 2, 23, 0, "The Emperor's Birthday"}, {'J', 3, 0, 0, "Vernal Equinox Day"}, {'F', 4, 29, 0, "Shōwa Day"},
                                        {'F', 5, 3, 0, "Constitution Memorial Day"}, {'F', 5, 4, 0, "Greenery Day"}, {'F', 5, 5, 0, "Children's Day"},
                                        {'N', 7, 1, 3, "Marine Day"}, {'F', 8, 11, 0, "Mountain Day"}, {'N', 9, 1, 3, "Respect for the Aged Day"},
                                        {'J', 9, 0, 0, "Autumnal Equinox Day"}, {'N', 10, 1, 2, "Sports Day"}, {'F', 11, 3, 0, "Culture Day"},
                                        {'F', 11, 23, 0, "Labour Thanksgiving Day"}}},
        {"MX", "Mexico", Weekend::None, {{'F', 1, 1, 0, "New Year's Day"}, {'N', 2, 1, 1, "Constitution Day"}, {'N', 3, 1, 3, "Benito Juárez's Birthday"},
                                        {'F', 5, 1, 0, "Labour Day"}, {'F', 9, 16, 0, "Independence Day"}, {'N', 11, 1, 3, "Revolution Day"},
                                        {'F', 12, 25, 0, "Christmas Day"}}},
        {"NL", "Netherlands", Weekend::None, {{'F', 1, 1, 0, "New Year's Day"}, {'E', 1, 0, 0, "Easter Monday"}, {'S', 4, 27, 0, "King's Day"},
                                             {'F', 5, 5, 0, "Liberation Day"}, {'E', 39, 0, 0, "Ascension Day"}, {'E', 50, 0, 0, "Whit Monday"},
                                             {'F', 12, 25, 0, "Christmas Day"}, {'F', 12, 26, 0, "Second Day of Christmas"}}},
        {"NO", "Norway", Weekend::None, {{'F', 1, 1, 0, "New Year's Day"}, {'E', -3, 0, 0, "Maundy Thursday"}, {'E', -2, 0, 0, "Good Friday"},
                                        {'E', 1, 0, 0, "Easter Monday"}, {'F', 5, 1, 0, "Labour Day"}, {'F', 5, 17, 0, "Constitution Day"},
                                        {'E', 39, 0, 0, "Ascension Day"}, {'E', 50, 0, 0, "Whit Monday"}, {'F', 12, 25, 0, "Christmas Day"},
                                        {'F', 12, 26, 0, "St Stephen's Day"}}},
        {"NZ", "New Zealand", Weekend::NextWeekday, {{'F', 1, 1, 0, "New Year's Day"}, {'F', 1, 2, 0, "Day after New Year's Day"},
                                                    {'F', 2, 6, 0, "Waitangi Day"}, {'E', -2, 0, 0, "Good Friday"}, {'E', 1, 0, 0, "Easter Monday"},
                                                    {'F', 4, 25, 0, "Anzac Day"}, {'N', 6, 1, 1, "King's Birthday"}, {'N', 10, 1, 4, "Labour Day"},
                                                    {'F', 12, 25, 0, "Christmas Day"}, {'F', 12, 26, 0, "Boxing Day"}}},
        {"PK", "Pakistan", Weekend::None, {{'F', 2, 5, 0, "Kashmir Solidarity Day"}, {'F', 3, 23, 0, "Pakistan Day"}, {'F', 5, 1, 0, "Labour Day"},
                                          {'F', 5, 28, 0, "Youm-e-Takbeer"}, {'F', 8, 14, 0, "Independence Day"}, {'F', 11, 9, 0, "Iqbal Day"},
                                          {'F', 12, 25, 0, "Quaid-e-Azam Day"}, {'I', 10, 1, 0, "Eid al-Fitr"}, {'I', 10, 2, 0, "Eid al-Fitr"},
                                          {'I', 10, 3, 0, "Eid al-Fitr"}, {'I', 12, 10, 0, "Eid al-Adha"}, {'I', 12, 11, 0, "Eid al-Adha"},
                                          {'I', 1, 9, 0, "Ashura"}, {'I', 1, 10, 0, "Ashura"}, {'I', 3, 12, 0, "Eid Milad-un-Nabi"}}},
        {"PL", "Poland", Weekend::None, {{'F', 1, 1, 0, "New Year's Day"}, {'F', 1, 6, 0, "Epiphany"}, {'E', 1, 0, 0, "Easter Monday"},
                                        {'F', 5, 1, 0, "Labour Day"}, {'F', 5, 3, 0, "Constitution Day"}, {'E', 60, 0, 0, "Corpus Christi"},
                                        {'F', 8, 15, 0, "Assumption Day"}, {'F', 11, 1, 0, "All Saints' Day"}, {'F', 11, 11, 0, "Independence Day"},
                                        {'S', 12, 24, 0, "Christmas Eve"}, {'F', 12, 25, 0, "Christmas Day"}, {'F', 12, 26, 0, "Second Day of Christmas"}}},
        {"PT", "Portugal", Weekend::None, {{'F', 1, 1, 0, "New Year's Day"}, {'E', -2, 0, 0, "Good Friday"}, {'F', 4, 25, 0, "Freedom Day"},
                                          {'F', 5, 1, 0, "Labour Day"}, {'E', 60, 0, 0, "Corpus Christi"}, {'F', 6, 10, 0, "Portugal Day"},
                                          {'F', 8, 15, 0, "Assumption Day"}, {'F', 10, 5, 0, "Republic Day"}, {'F', 11, 1, 0, "All Saints' Day"},
                                          {'F', 12, 1, 0, "Restoration of Independence"}, {'F', 12, 8, 0, "Immaculate Conception"},
                                          {'F', 12, 25, 0, "Christmas Day"}}},
        {"SA", "Saudi Arabia", Weekend::None, {{'F', 2, 22, 0, "Founding Day"}, {'F', 9, 23, 0, "National Day"}, {'I', 10, 1, 0, "Eid al-Fitr"},
                                              {'I', 10, 2, 0, "Eid al-Fitr"}, {'I', 10, 3, 0, "Eid al-Fitr"}, {'I', 12, 9, 0, "Arafat Day"},
                                              {'I', 12, 10, 0, "Eid al-Adha"}, {'I', 12, 11, 0, "Eid al-Adha"}, {'I', 12, 12, 0, "Eid al-Adha"}}},
        {"SE", "Sweden", Weekend::None, {{'F', 1, 1, 0, "New Year's Day"}, {'F', 1, 6, 0, "Epiphany"}, {'E', -2, 0, 0, "Good Friday"},
                                        {'E', 1, 0, 0, "Easter Monday"}, {'F', 5, 1, 0, "May Day"}, {'E', 39, 0, 0, "Ascension Day"},
                                        {'F', 6, 6, 0, "National Day"}, {'A', 6, 19, 5, "Midsummer Eve"}, {'A', 6, 20, 6, "Midsummer Day"},
                                        {'A', 10, 31, 6, "All Saints' Day"}, {'F', 12, 24, 0, "Christmas Eve"}, {'F', 12, 25, 0, "Christmas Day"},
                                        {'F', 12, 26, 0, "Second Day of Christmas"}, {'F', 12, 31, 0, "New Year's Eve"}}},
        {"TR", "Türkiye", Weekend::None, {{'F', 1, 1, 0, "New Year's Day"}, {'F', 4, 23, 0, "National Sovereignty and Children's Day"},
                                         {'F', 5, 1, 0, "Labour Day"}, {'F', 5, 19, 0, "Youth and Sports Day"}, {'F', 7, 15, 0, "Democracy Day"},
                                         {'F', 8, 30, 0, "Victory Day"}, {'F', 10, 29, 0, "Republic Day"}, {'I', 10, 1, 0, "Ramadan Feast"},
                                         {'I', 10, 2, 0, "Ramadan Feast"}, {'I', 10, 3, 0, "Ramadan Feast"}, {'I', 12, 10, 0, "Sacrifice Feast"},
                                         {'I', 12, 11, 0, "Sacrifice Feast"}, {'I', 12, 12, 0, "Sacrifice Feast"}, {'I', 12, 13, 0, "Sacrifice Feast"}}},
        {"AE", "United Arab Emirates", Weekend::None, {{'F', 1, 1, 0, "New Year's Day"}, {'I', 10, 1, 0, "Eid al-Fitr"}, {'I', 10, 2, 0, "Eid al-Fitr"},
                                                      {'I', 10, 3, 0, "Eid al-Fitr"}, {'I', 12, 9, 0, "Arafat Day"}, {'I', 12, 10, 0, "Eid al-Adha"},
                                                      {'I', 12, 11, 0, "Eid al-Adha"}, {'I', 12, 12, 0, "Eid al-Adha"}, {'I', 1, 1, 0, "Islamic New Year"},
                                                      {'I', 3, 12, 0, "Prophet's Birthday"}, {'F', 12, 1, 0, "Commemoration Day"},
                                                      {'F', 12, 2, 0, "National Day"}, {'F', 12, 3, 0, "National Day"}}},
        {"US", "United States", Weekend::Observed, {{'F', 1, 1, 0, "New Year's Day"}, {'N', 1, 1, 3, "Martin Luther King Jr. Day"},
                                                   {'N', 2, 1, 3, "Washington's Birthday"}, {'N', 5, 1, -1, "Memorial Day"},
                                                   {'F', 6, 19, 0, "Juneteenth"}, {'F', 7, 4, 0, "Independence Day"}, {'N', 9, 1, 1, "Labor Day"},
                                                   {'N', 10, 1, 2, "Columbus Day"}, {'F', 11, 11, 0, "Veterans Day"}, {'N', 11, 4, 4, "Thanksgiving"},
                                                   {'F', 12, 25, 0, "Christmas Day"}}},
        {"ZA", "South Africa", Weekend::NextMonday, {{'F', 1, 1, 0, "New Year's Day"}, {'F', 3, 21, 0, "Human Rights Day"}, {'E', -2, 0, 0, "Good Friday"},
                                                    {'E', 1, 0, 0, "Family Day"}, {'F', 4, 27, 0, "Freedom Day"}, {'F', 5, 1, 0, "Workers' Day"},
                                                    {'F', 6, 16, 0, "Youth Day"}, {'F', 8, 9, 0, "National Women's Day"}, {'F', 9, 24, 0, "Heritage Day"},
                                                    {'F', 12, 16, 0, "Day of Reconciliation"}, {'F', 12, 25, 0, "Christmas Day"}, {'F', 12, 26, 0, "Day of Goodwill"}}},
    };
    return list;
}

QDate easter(int y)
{
    const int a = y % 19, b = y / 100, c = y % 100, d = b / 4, e = b % 4, f = (b + 8) / 25, g = (b - f + 1) / 3;
    const int h = (19 * a + b - d - g + 15) % 30, i = c / 4, k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7;
    const int m = (a + 11 * h + 22 * l) / 451;
    const int month = (h + l - 7 * m + 114) / 31, day = (h + l - 7 * m + 114) % 31 + 1;
    return QDate(y, month, day);
}

QDate orthodoxEaster(int y)
{
    // Meeus' Julian computus, then to the Gregorian calendar (+13 days, 1900–2099)
    const int a = y % 4, b = y % 7, c = y % 19, d = (19 * c + 15) % 30, e = (2 * a + 4 * b - d + 34) % 7;
    const int month = (d + e + 114) / 31, day = (d + e + 114) % 31 + 1;
    return QDate(y, month, day).addDays(13);
}

QDate nthWeekday(int y, int month, int weekday, int n)
{
    if (n > 0) {
        QDate d(y, month, 1);
        while (d.dayOfWeek() != weekday) d = d.addDays(1);
        return d.addDays(7 * (n - 1));
    }
    QDate d(y, month, QDate(y, month, 1).daysInMonth());
    while (d.dayOfWeek() != weekday) d = d.addDays(-1);
    return d;
}

QList<QDate> islamic(int gregorianYear, int month, int day)
{
    QList<QDate> out;
    const QCalendar cal(QCalendar::System::IslamicCivil);
    if (!cal.isValid()) return out;
    // The Islamic year is shorter, so a Gregorian year can hold one or two of the same day
    const QCalendar::YearMonthDay start = cal.partsFromDate(QDate(gregorianYear, 1, 1));
    for (int hy = start.year - 1; hy <= start.year + 1; ++hy) {
        const QDate d = cal.dateFromParts(hy, month, day);
        if (d.isValid() && d.year() == gregorianYear) out << d;
    }
    return out;
}

QDate japanEquinox(int y, int month)
{
    const double base = month == 3 ? 20.8431 : 23.2488;
    const int day = int(std::floor(base + 0.242194 * (y - 1980) - std::floor((y - 1980) / 4.0)));
    return QDate(y, month, day);
}

const Country *find(const QString &code)
{
    for (const Country &c : all())
        if (code.compare(QLatin1String(c.code), Qt::CaseInsensitive) == 0) return &c;
    return nullptr;
}
}

QList<Day> forYear(const QString &code, int year)
{
    QList<Day> out;
    const Country *c = find(code);
    if (!c || year < 1900 || year > 2200) return out;
    for (const Rule &r : c->rules) {
        const QString name = QObject::tr(r.name);
        switch (r.kind) {
        case 'F': out << Day{QDate(year, r.a, r.b), name}; break;
        case 'E': out << Day{easter(year).addDays(r.a), name}; break;
        case 'O': out << Day{orthodoxEaster(year).addDays(r.a), name}; break;
        case 'N': out << Day{nthWeekday(year, r.a, r.b, r.c), name}; break;
        case 'A': {
            QDate d(year, r.a, r.b);
            while (d.dayOfWeek() != r.c) d = d.addDays(1);
            out << Day{d, name};
            break;
        }
        case 'B': {
            QDate d(year, r.a, r.b);
            while (d.dayOfWeek() != r.c) d = d.addDays(-1);
            out << Day{d, name};
            break;
        }
        case 'I':
            for (const QDate &d : islamic(year, r.a, r.b)) out << Day{d, name, false, true};
            break;
        case 'J': out << Day{japanEquinox(year, r.a), name}; break;
        case 'S':
            if (QLatin1String(c->code) == "IE") {
                // The first Monday in February, or 1 February when that's a Friday (from 2023)
                if (year < 2023) break;
                const QDate first(year, 2, 1);
                out << Day{first.dayOfWeek() == 5 ? first : nthWeekday(year, 2, 1, 1), name};
            } else if (QLatin1String(c->code) == "NL") {
                // King's Day moves to the 26th when the 27th is a Sunday
                const QDate d(year, 4, 27);
                out << Day{d.dayOfWeek() == 7 ? d.addDays(-1) : d, name};
            } else if (QLatin1String(c->code) == "PL") {
                if (year >= 2025) out << Day{QDate(year, r.a, r.b), name};
            }
            break;
        }
    }
    std::sort(out.begin(), out.end(), [](const Day &a, const Day &b) { return a.date < b.date; });
    // Weekend rules
    auto taken = [&out](const QDate &d) {
        for (const Day &x : out)
            if (x.date == d) return true;
        return false;
    };
    QList<Day> extra;
    for (const Day &d : out) {
        const int dow = d.date.dayOfWeek();
        if (dow < 6 || d.expected) continue;
        switch (c->weekend) {
        case Weekend::NextWeekday: {
            QDate s = d.date.addDays(1);
            auto busy = [&](const QDate &x) {
                if (x.dayOfWeek() >= 6 || taken(x)) return true;
                for (const Day &e : extra) if (e.date == x) return true;
                return false;
            };
            while (busy(s)) s = s.addDays(1);
            extra << Day{s, QLatin1String(c->code) == "GB" ? QObject::tr("Bank holiday") : QObject::tr("%1 (observed)").arg(d.name), true};
            break;
        }
        case Weekend::Observed: {
            const QDate s = dow == 6 ? d.date.addDays(-1) : d.date.addDays(1);
            if (!taken(s)) extra << Day{s, QObject::tr("%1 (observed)").arg(d.name), true};
            break;
        }
        case Weekend::NextMonday:
            if (dow == 7 && !taken(d.date.addDays(1))) extra << Day{d.date.addDays(1), QObject::tr("%1 (observed)").arg(d.name), true};
            break;
        case Weekend::Japan:
            if (dow == 7) {
                QDate s = d.date.addDays(1);
                while (taken(s)) s = s.addDays(1);
                extra << Day{s, QObject::tr("Substitute holiday"), true};
            }
            break;
        case Weekend::None: break;
        }
    }
    out += extra;
    std::sort(out.begin(), out.end(), [](const Day &a, const Day &b) { return a.date < b.date; });
    return out;
}

QList<Day> between(const QString &country, const QDate &from, const QDate &to)
{
    QList<Day> out;
    if (!from.isValid() || !to.isValid() || to <= from) return out;
    for (int y = from.year(); y <= to.year() && y <= from.year() + 30; ++y)
        for (const Day &d : forYear(country, y))
            if (d.date >= from && d.date < to) out << d;
    return out;
}

QList<QPair<QString, QString>> countries()
{
    QList<QPair<QString, QString>> out;
    for (const Country &c : all()) out << qMakePair(QString::fromLatin1(c.code), QObject::tr(c.name));
    std::sort(out.begin(), out.end(), [](const auto &a, const auto &b) { return a.second < b.second; });
    return out;
}

QString countryName(const QString &code)
{
    const Country *c = find(code);
    return c ? QObject::tr(c->name) : code;
}

QString guessCountry()
{
    const QLocale::Territory t = QTimeZone::systemTimeZone().territory();
    QString code = t == QLocale::AnyTerritory ? QString() : QLocale::territoryToCode(t);
    if (!find(code)) code = QLocale::territoryToCode(QLocale::system().territory());
    return find(code) ? code.toUpper() : QString();
}
}
