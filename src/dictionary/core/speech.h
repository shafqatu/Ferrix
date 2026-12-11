#pragma once
// Saying words aloud and writing how they're said (IPA), with eSpeak NG:
// not in the image, it comes with the "speech" add-on (asked for the first
// time someone presses a speaker) or with the screen reader's add-on. The
// word goes to eSpeak on its standard input, never on its command line.
#include <QString>

namespace dict
{

struct Speech {
    static QString program();     // /usr/bin/espeak-ng, or "" when it isn't here
    static bool available() { return !program().isEmpty(); }
    /** "/stˈɛdfæst/", or "" */
    static QString ipa(const QString &word, const QString &voice = QStringLiteral("en-us"));
    /** Say it and wait (at most 10 s) */
    static bool say(const QString &word, const QString &voice = QStringLiteral("en-us"));
};

}   // namespace dict
