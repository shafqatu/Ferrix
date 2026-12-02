#pragma once
// How hard a password or passphrase is to guess, worked out on this computer
// (never by asking a breach service). The same estimate as the keyring's
// (src/keyring/generator.cpp), so the chip in the New password sheet agrees
// with what the keyring stores and the Security group shows; the keyring's
// interface has no call to rate a password that isn't saved yet.
#include <QString>

namespace passwords
{
struct Strength
{
    int score = 0;       // 0 (very weak) … 4 (strong), as the keyring's Entry.strength
    double bits = 0;     // a rough estimate of the guesses needed, in bits
    bool weak = true;    // weak below 50 bits, when common, or under 8 characters
    bool common = false; // one of the passwords people pick most
};

Strength strength(const QString &password);
}
