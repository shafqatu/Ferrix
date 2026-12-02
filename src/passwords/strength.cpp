#include "strength.h"

#include <QSet>

#include <cmath>

namespace passwords
{
namespace
{
const QString kSymbols = QStringLiteral("!#$%&()*+,-./:;<=>?@[]^_{|}~");

// The passwords people pick most, which any attacker tries first (the
// keyring's list, src/keyring/generator.cpp). Matching is case-insensitive.
const char *const kCommon[] = {
    "123456", "password", "12345678", "qwerty", "123456789", "12345", "1234", "111111", "1234567", "dragon",
    "123123", "baseball", "abc123", "football", "monkey", "letmein", "696969", "shadow", "master", "666666",
    "qwertyuiop", "123321", "mustang", "1234567890", "michael", "654321", "superman", "1qaz2wsx", "7777777",
    "121212", "000000", "qazwsx", "123qwe", "killer", "trustno1", "jordan", "jennifer", "zxcvbnm", "asdfgh",
    "hunter", "buster", "soccer", "harley", "batman", "andrew", "tigger", "sunshine", "iloveyou", "2000",
    "charlie", "robert", "thomas", "hockey", "ranger", "daniel", "starwars", "klaster", "112233", "george",
    "computer", "michelle", "jessica", "pepper", "1111", "zxcvbn", "555555", "11111111", "131313", "freedom",
    "777777", "pass", "maggie", "159753", "aaaaaa", "ginger", "princess", "joshua", "cheese", "amanda", "summer",
    "love", "ashley", "nicole", "chelsea", "biteme", "matthew", "access", "yankees", "987654321", "dallas",
    "austin", "thunder", "taylor", "matrix", "welcome", "admin", "login", "passw0rd", "p@ssw0rd", "qwerty123",
    "password1", "changeme", "secret", "default", "guest", "root", "toor", "test", "azerty", "solo", "flower"};

bool isCommon(const QString &password)
{
    static const QSet<QString> common = [] {
        QSet<QString> s;
        for (const char *p : kCommon) s.insert(QString::fromLatin1(p));
        return s;
    }();
    QString p = password.toLower();
    if (common.contains(p)) return true;
    // "password123!", "Monkey2024": a common word with digits or a symbol tacked on
    while (!p.isEmpty() && (p.back().isDigit() || kSymbols.contains(p.back()))) p.chop(1);
    return p.size() >= 3 && common.contains(p);
}

bool neighbours(QChar a, QChar b)
{
    static const QString rows[] = {QStringLiteral("qwertyuiop"), QStringLiteral("asdfghjkl"), QStringLiteral("zxcvbnm"),
                                   QStringLiteral("1234567890")};
    const QChar x = a.toLower(), y = b.toLower();
    if (std::abs(x.unicode() - y.unicode()) == 1 && (x.isLetterOrNumber() && y.isLetterOrNumber())) return true;
    for (const QString &row : rows) {
        const int i = int(row.indexOf(x)), j = int(row.indexOf(y));
        if (i >= 0 && j >= 0 && std::abs(i - j) == 1) return true;
    }
    return false;
}
}

Strength strength(const QString &password)
{
    Strength s;
    if (password.isEmpty()) return s;
    bool lower = false, upper = false, digit = false, symbol = false, other = false;
    for (QChar c : password) {
        if (c.unicode() < 128) {
            if (c.isLower()) lower = true;
            else if (c.isUpper()) upper = true;
            else if (c.isDigit()) digit = true;
            else symbol = true;
        } else {
            other = true;
        }
    }
    const int pool = (lower ? 26 : 0) + (upper ? 26 : 0) + (digit ? 10 : 0) + (symbol ? 33 : 0) + (other ? 100 : 0);
    const double perChar = std::log2(double(qMax(pool, 2)));
    // Repeats and runs add almost nothing for an attacker who tries them.
    double bits = perChar;
    for (int i = 1; i < password.size(); ++i) {
        const QChar a = password.at(i - 1), b = password.at(i);
        bits += (a == b || neighbours(a, b)) ? 1.0 : perChar;
    }
    s.common = isCommon(password);
    if (s.common) bits = qMin(bits, 10.0);
    s.bits = bits;
    s.score = bits < 28 ? 0 : bits < 36 ? 1 : bits < 50 ? 2 : bits < 70 ? 3 : 4;
    s.weak = bits < 50 || s.common || password.size() < 8;
    return s;
}
}
