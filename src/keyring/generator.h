#pragma once
// Password generator and the on-device strength check (no network, ever).
#include <QString>
#include <QVariantMap>

namespace keyring::generator
{
/**
 * A strong password like the ones macOS suggests: three groups of six,
 * "kofmuz-vyqwep-bin2Ta", with one capital and one digit (about 80 bits).
 * Confusable letters (l, o, 0, 1) are left out.
 */
QString strong();

struct Options
{
    int length = 20;
    bool lower = true, upper = true, digits = true, symbols = false;
    /** Characters never to use (a site's banned list). */
    QString exclude;
};
/** At least one character from each chosen class; length 4–128. "" when nothing is chosen. */
QString custom(const Options &options);
/** From D-Bus options: {style: "strong"|"custom", length, lower, upper, digits, symbols, exclude}. */
QString fromOptions(const QVariantMap &options);

struct Strength
{
    int score = 0;       // 0 (very weak) … 4 (strong)
    double bits = 0;     // a rough estimate of the guesses needed, in bits
    bool weak = false;
    bool common = false; // on the list of most-used passwords
};
/**
 * A simple estimate: the character classes and length, less for repeats,
 * runs (abcd, 1234, qwerty) and for well-known passwords. Weak below 50 bits
 * or when common.
 */
Strength strength(const QString &password);
}
