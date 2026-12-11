#pragma once
// GCIDE's entries (Webster's 1913 with later additions, in dictd's text
// form) made tidy for showing: its letter codes turned into letters ("[=a]" →
// "ā", "[e^]" → "ĕ"), the headword's syllables, the part of speech in words,
// the origin with its abbreviations spelled out, the numbered meanings as
// rich text whose {cross references} are links, and the sources' tags
// ("[1913 Webster]") dropped.
#include <QList>
#include <QString>
#include <QStringList>

namespace dict
{

struct GcideBlock {
    QString headword;        // "Steadfast"
    QString syllables;       // "stead·fast"
    QString pronunciation;   // Webster's own marks: "stĕd′făst", may be empty or partial
    QString pos;             // "adjective", "verb (with an object)" …
    QString origin;          // "Old English stedefæst" …
    struct Sense {
        QString number;      // "1", "2" or "" for an entry with one meaning
        QString html;        // rich text, links as <a href="word">
        QString label;       // "old", "rare" …
    };
    QList<Sense> senses;
    QStringList phrases;     // rich text: "<b>Mouse bird</b> (Zool.), a coly."
    QStringList notes;       // rich text
    QStringList synonyms;
};

/** GCIDE's letter codes as letters */
QString gcideLetters(const QString &text);
/** One dictd entry's text (it may hold more than one headword) */
QList<GcideBlock> parseGcide(const QString &text);
/** Rich text to plain (for the shell's card) */
QString plainText(const QString &html);

}   // namespace dict
