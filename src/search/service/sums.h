#pragma once
// Sums and conversions in the search box, worked out on this computer as
// Calculator does (libqalculate): sums and percentages ("18% of 2450 + 120",
// "4,200 − 15%"), units ("5 ft 11 in in cm"), numbers ("0x1F in decimal"),
// time zones ("15:00 London in Tokyo") and dates ("days until 25 Dec").
// Currencies are refused: their rates change daily and would need the internet.
#include <QJsonObject>
#include <QString>

class Sums
{
  public:
    ~Sums();
    /** {} when it isn't a sum; else {expr, result, copy, kind} or {expr, refused} */
    QJsonObject calc(const QString &text);

  private:
    bool load();
    bool m_loaded = false;
    bool m_failed = false;
};
