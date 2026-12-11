#pragma once
// WordNet 3.0's database, read directly from its files (Debian's wordnet-base,
// copied into the image): index.POS (each word and the meanings it has, most
// used first), data.POS (each meaning: its words, its links to other
// meanings and its definition with examples) and POS.exc (irregular forms:
// "mice" is "mouse"). No WordNet library; the files are memory-mapped and
// searched in place (they're sorted by byte), so a lookup reads a few pages.
//
// POS: n noun, v verb, a adjective (s: a "satellite" adjective, one that
// leans on a head adjective for its opposites), r adverb.
#include <QFile>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace dict
{

class WordNet
{
public:
    struct Pointer {
        QString symbol;     // "!" opposite, "&" similar, "@" kind of, "~" kinds, "+" related form, "\\" pertains to …
        char pos = 0;       // the target's part of speech (n v a r; s is read as a)
        quint32 offset = 0; // the target's place in data.POS
        int source = 0;     // 0: the whole meaning; else which word of this meaning
        int target = 0;     // 0: the whole meaning; else which word of the target
    };
    struct Synset {
        quint32 offset = 0;
        char pos = 0;       // n v a s r
        QStringList words;  // with spaces, not underscores; adjectives' markers dropped
        QList<Pointer> pointers;
        QString definition;
        QStringList examples;
        bool valid() const { return pos != 0; }
    };

    bool open(const QString &dir);
    bool isOpen() const { return m_open; }

    /** The meanings' places for a word exactly as WordNet lists it, most used first */
    QList<quint32> senses(const QString &lemma, char pos) const;
    /** One meaning */
    Synset synset(char pos, quint32 offset) const;
    /** The forms WordNet lists a word under (mice → mouse, ran → run, better → good) */
    QStringList baseForms(const QString &word, char pos) const;
    /** Words starting with prefix (lower case, spaces), with their parts of speech, at most limit */
    QList<QPair<QString, QString>> startingWith(const QString &prefix, int limit) const;
    /** True when WordNet lists this exact lemma for pos */
    bool has(const QString &lemma, char pos) const { return !indexLine(lemma, pos).isEmpty(); }

    static QString posName(char pos);

private:
    struct Map {
        QFile file;
        const char *data = nullptr;
        qint64 size = 0;
        qint64 bodyStart = 0;   // after the licence's lines (they start with spaces)
        bool open(const QString &path);
    };
    static int posIndex(char pos);
    QByteArray indexLine(const QString &lemma, char pos) const;
    qint64 lowerBound(const Map &m, const QByteArray &key) const;

    bool m_open = false;
    Map m_index[4];
    Map m_data[4];
    QHash<QString, QStringList> m_exceptions[4];
};

}   // namespace dict
