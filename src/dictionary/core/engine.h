#pragma once
// Ferrix Dictionary's words, from the files on this computer: WordNet 3.0
// (meanings, examples, similar words, opposites, word families) and GCIDE
// (Webster's 1913 with additions: older meanings, syllables, origins), both
// in the image under /usr/share/ferrix/dictionary; FreeDict's language
// dictionaries come as add-ons into its freedict/ folder. Nothing here goes
// online (Wiktionary is asked by ferrix-dictionary-fetch, behind its walls).
//
// FERRIX_DICTIONARY_DATA=DIR reads another folder (tests).
#include "dictd.h"
#include "wordnet.h"

#include <QHash>
#include <QVariantList>
#include <QVariantMap>

#include <memory>

namespace dict
{

class Engine
{
public:
    explicit Engine(const QString &root = defaultRoot());
    static QString defaultRoot();

    bool hasWordNet() const { return m_wordnet.isOpen(); }
    bool hasGcide() const { return m_gcide.isOpen(); }

    /** The word list beside the entry: [{word, pos, from}] in order, at most limit.
        pos: "noun, verb"; from: "wordnet" or "gcide" (only in Webster's) */
    QVariantList list(const QString &prefix, int limit = 200);
    /** Everything about a word (see engine.cpp for the fields) */
    QVariantMap entry(const QString &word);
    /** The shell's card: the first meanings, short */
    QVariantMap card(const QString &word);
    /** Words a mistyped word might have been */
    QStringList suggestions(const QString &word, int limit = 8);

    /** FreeDict's dictionaries on this computer: [{id, from, to, name, title}] */
    QVariantList languages();
    QVariantList listIn(const QString &id, const QString &prefix, int limit = 200);
    QVariantMap entryIn(const QString &id, const QString &word);

    /** English name of an ISO 639-3 code (FreeDict's file names) */
    static QString languageName(const QString &code);

private:
    Dictd *freedict(const QString &id);

    QString m_root;
    WordNet m_wordnet;
    Dictd m_gcide;
    QHash<QString, std::shared_ptr<Dictd>> m_freedict;
};

}   // namespace dict
