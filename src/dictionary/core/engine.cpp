#include "engine.h"

#include "gcide.h"

#include <QDir>
#include <QFileInfo>
#include <QMap>
#include <QRegularExpression>
#include <QSet>

namespace dict
{

namespace
{
QString spaced(QString lemma)
{
    return lemma.replace(u'_', u' ');
}

void addOnce(QStringList &list, const QString &w, const QString &not1 = QString())
{
    if (w.isEmpty() || w.compare(not1, Qt::CaseInsensitive) == 0) return;
    for (const QString &x : list)
        if (x.compare(w, Qt::CaseInsensitive) == 0) return;
    list.append(w);
}

QVariantMap blockMap(const GcideBlock &b)
{
    QVariantList senses;
    for (const GcideBlock::Sense &s : b.senses)
        senses.append(QVariantMap{{"number", s.number}, {"html", s.html}, {"label", s.label}});
    return {{"headword", b.headword}, {"syllables", b.syllables}, {"pronunciation", b.pronunciation}, {"pos", b.pos},
            {"origin", b.origin}, {"senses", senses}, {"phrases", b.phrases}, {"notes", b.notes}, {"synonyms", b.synonyms}};
}
}   // namespace

QString Engine::defaultRoot()
{
    const QString env = qEnvironmentVariable("FERRIX_DICTIONARY_DATA");
    return env.isEmpty() ? QStringLiteral("/usr/share/ferrix/dictionary") : env;
}

Engine::Engine(const QString &root) : m_root(root)
{
    m_wordnet.open(root + QStringLiteral("/wordnet"));
    m_gcide.open(root + QStringLiteral("/gcide"));
}

QString Engine::languageName(const QString &code)
{
    static const QHash<QString, QString> names{
        {"eng", "English"}, {"spa", "Spanish"}, {"fra", "French"}, {"deu", "German"}, {"ita", "Italian"}, {"por", "Portuguese"},
        {"nld", "Dutch"}, {"swe", "Swedish"}, {"pol", "Polish"}, {"rus", "Russian"}, {"tur", "Turkish"}, {"ara", "Arabic"},
        {"hin", "Hindi"}, {"zho", "Chinese"}, {"jpn", "Japanese"}, {"ell", "Greek"}, {"fin", "Finnish"}, {"ces", "Czech"},
        {"dan", "Danish"}, {"hun", "Hungarian"}, {"hrv", "Croatian"}, {"srp", "Serbian"}, {"bul", "Bulgarian"},
        {"cat", "Catalan"}, {"cym", "Welsh"}, {"gle", "Irish"}, {"lat", "Latin"}, {"lit", "Lithuanian"}, {"nor", "Norwegian"},
        {"rom", "Romani"}, {"swh", "Swahili"}, {"afr", "Afrikaans"}, {"ind", "Indonesian"}, {"epo", "Esperanto"},
        {"isl", "Icelandic"}, {"kha", "Khasi"}, {"kur", "Kurdish"}, {"slk", "Slovak"}, {"slv", "Slovenian"},
    };
    return names.value(code, code);
}

// ---- The word list ----------------------------------------------------------------

QVariantList Engine::list(const QString &prefix, int limit)
{
    QMap<std::string, QVariantMap> merged;
    for (const auto &[w, pos] : m_wordnet.startingWith(prefix, limit))
        merged.insert(foldKey(w), QVariantMap{{"word", w}, {"pos", pos}, {"from", QStringLiteral("wordnet")}});
    for (const QString &h : m_gcide.startingWith(prefix, limit)) {
        const std::string k = foldKey(h);
        if (k.empty() || merged.contains(k)) continue;
        QString shown = h;
        if (shown.size() > 1 && shown[0].isUpper() && shown.mid(1) == shown.mid(1).toLower()) shown[0] = shown[0].toLower();
        merged.insert(k, QVariantMap{{"word", shown}, {"pos", QString()}, {"from", QStringLiteral("gcide")}});
    }
    QVariantList out;
    for (auto it = merged.cbegin(); it != merged.cend() && out.size() < limit; ++it) out.append(it.value());
    return out;
}

// ---- One word ---------------------------------------------------------------------
//
// {query, word, found, shownFor (the word as typed, when it's a form of word),
//  syllables, origin (rich text), sources: [names],
//  groups: [{pos, senses: [{definition, examples, synonyms, opposites, similar, kindOf}]}],
//  similar, opposites: [words], family: [{word, pos}],
//  webster: [{headword, syllables, pronunciation, pos, origin, senses: [{number, html, label}],
//             phrases, notes, synonyms}],
//  suggestions: [words] (when nothing was found)}

QVariantMap Engine::entry(const QString &word)
{
    const QString q = word.trimmed().simplified();
    QVariantMap out{{"query", q}, {"word", q}};
    if (q.isEmpty()) return out;

    QVariantList groups, family;
    QStringList similar, opposites, lemmas;
    QSet<QString> familySeen;
    QString head;
    static const char order[] = {'n', 'v', 'a', 'r'};
    for (const char pos : order) {
        QVariantList senses;
        for (const QString &lemma : m_wordnet.baseForms(q, pos)) {
            const QString lemmaWords = spaced(lemma);
            addOnce(lemmas, lemmaWords);
            for (const quint32 off : m_wordnet.senses(lemma, pos)) {
                const WordNet::Synset s = m_wordnet.synset(pos, off);
                if (!s.valid()) continue;
                int mine = 0;
                for (int i = 0; i < s.words.size(); ++i)
                    if (s.words[i].compare(lemmaWords, Qt::CaseInsensitive) == 0) { mine = i + 1; break; }
                if (head.isEmpty() && mine) head = s.words[mine - 1];
                QStringList syn, opp, like;
                QString kindOf;
                for (const QString &w : s.words) addOnce(syn, w, lemmaWords);
                for (const WordNet::Pointer &p : s.pointers) {
                    const bool ours = p.source == 0 || p.source == mine;
                    if (p.symbol == QLatin1String("!") && ours) {
                        const WordNet::Synset t = m_wordnet.synset(p.pos, p.offset);
                        addOnce(opp, t.words.value(p.target > 0 ? p.target - 1 : 0));
                    } else if (p.symbol == QLatin1String("&") && like.size() < 4) {
                        const WordNet::Synset t = m_wordnet.synset(p.pos, p.offset);
                        addOnce(like, t.words.value(0), lemmaWords);
                        // A satellite adjective's opposites are its head's
                        if (s.pos == 's' && opp.isEmpty())
                            for (const WordNet::Pointer &hp : t.pointers)
                                if (hp.symbol == QLatin1String("!")) {
                                    const WordNet::Synset a = m_wordnet.synset(hp.pos, hp.offset);
                                    addOnce(opp, a.words.value(hp.target > 0 ? hp.target - 1 : 0));
                                }
                    } else if ((p.symbol == QLatin1String("@") || p.symbol == QLatin1String("@i")) && kindOf.isEmpty()) {
                        kindOf = m_wordnet.synset(p.pos, p.offset).words.value(0);
                    } else if ((p.symbol == QLatin1String("+") || p.symbol == QLatin1String("\\") || p.symbol == QLatin1String("<")) && ours) {
                        const WordNet::Synset t = m_wordnet.synset(p.pos, p.offset);
                        const QString w = t.words.value(p.target > 0 ? p.target - 1 : 0);
                        const QString pn = WordNet::posName(t.pos);
                        const QString key = w.toLower() + u'|' + pn;
                        if (!w.isEmpty() && w.compare(lemmaWords, Qt::CaseInsensitive) != 0 && !familySeen.contains(key) && family.size() < 24) {
                            familySeen.insert(key);
                            family.append(QVariantMap{{"word", w}, {"pos", pn}});
                        }
                    }
                }
                for (const QString &w : syn) addOnce(similar, w, lemmaWords);
                for (const QString &w : like) addOnce(similar, w, lemmaWords);
                for (const QString &w : opp) addOnce(opposites, w);
                senses.append(QVariantMap{{"definition", s.definition}, {"examples", s.examples}, {"synonyms", syn.mid(0, 8)},
                                          {"opposites", opp}, {"similar", like}, {"kindOf", kindOf}});
            }
            // An adjective's adverb ("steadfast" → "steadfastly") lists the
            // adjective, not the other way round: look for it
            if (pos == 'a') {
                QStringList cands{lemma + QStringLiteral("ly")};
                if (lemma.endsWith(u'y')) cands << lemma.left(lemma.size() - 1) + QStringLiteral("ily");
                if (lemma.endsWith(QLatin1String("le"))) cands << lemma.left(lemma.size() - 1) + u'y';
                if (lemma.endsWith(QLatin1String("ic"))) cands << lemma + QStringLiteral("ally");
                for (const QString &c : cands) {
                    if (!m_wordnet.has(c, 'r')) continue;
                    bool back = false;
                    for (const quint32 off : m_wordnet.senses(c, 'r')) {
                        const WordNet::Synset rs = m_wordnet.synset('r', off);
                        for (const WordNet::Pointer &p : rs.pointers)
                            if (p.symbol == QLatin1String("\\") && m_wordnet.synset(p.pos, p.offset).words.contains(lemmaWords, Qt::CaseInsensitive)) back = true;
                        if (back) break;
                    }
                    const QString key = spaced(c) + QStringLiteral("|adverb");
                    if (back && !familySeen.contains(key)) {
                        familySeen.insert(key);
                        family.append(QVariantMap{{"word", spaced(c)}, {"pos", QStringLiteral("adverb")}});
                    }
                }
            }
        }
        if (!senses.isEmpty()) groups.append(QVariantMap{{"pos", WordNet::posName(pos)}, {"senses", senses}});
    }

    // Webster's 1913 (GCIDE): the word, and the forms WordNet found
    QVariantList webster;
    QSet<QString> blockSeen;
    QString syllables, origin;
    QStringList keys = lemmas;
    addOnce(keys, q);
    for (const QString &k : keys) {
        for (const QString &text : m_gcide.texts(k)) {
            for (const GcideBlock &b : parseGcide(text)) {
                const QString id = b.headword.toLower() + u'|' + b.pos + u'|' + (b.senses.isEmpty() ? QString() : b.senses.first().html.left(60));
                if (blockSeen.contains(id) || webster.size() >= 12) continue;
                blockSeen.insert(id);
                webster.append(blockMap(b));
                const bool same = b.headword.compare(head.isEmpty() ? k : head, Qt::CaseInsensitive) == 0;
                if (same && syllables.isEmpty() && !b.syllables.isEmpty()) syllables = b.syllables;
                if (same && origin.isEmpty() && !b.origin.isEmpty()) origin = b.origin;
            }
        }
    }
    if (head.isEmpty() && !webster.isEmpty()) {
        head = webster.first().toMap().value("headword").toString();
        if (head.size() > 1 && head[0].isUpper() && head.mid(1) == head.mid(1).toLower()) head[0] = head[0].toLower();
    }

    const bool found = !groups.isEmpty() || !webster.isEmpty();
    out.insert("found", found);
    if (!head.isEmpty()) out.insert("word", head);
    if (found && head.compare(q, Qt::CaseInsensitive) != 0 && !head.isEmpty()) out.insert("shownFor", q);
    out.insert("syllables", syllables);
    out.insert("origin", origin);
    out.insert("groups", groups);
    out.insert("similar", similar.mid(0, 40));
    out.insert("opposites", opposites.mid(0, 20));
    out.insert("family", family);
    out.insert("webster", webster);
    QStringList sources;
    if (!groups.isEmpty()) sources << QStringLiteral("WordNet 3.0");
    if (!webster.isEmpty()) sources << QStringLiteral("GCIDE (Webster’s 1913)");
    out.insert("sources", sources);
    if (!found) out.insert("suggestions", suggestions(q));
    return out;
}

QVariantMap Engine::card(const QString &word)
{
    const QVariantMap e = entry(word);
    QVariantList senses;
    int total = 0;
    for (const QVariant &g : e.value("groups").toList()) {
        const QVariantMap gm = g.toMap();
        for (const QVariant &s : gm.value("senses").toList()) {
            ++total;
            if (senses.size() < 3)
                senses.append(QVariantMap{{"pos", gm.value("pos")}, {"text", s.toMap().value("definition")},
                                          {"example", s.toMap().value("examples").toStringList().value(0)}});
        }
    }
    if (senses.isEmpty()) {
        for (const QVariant &b : e.value("webster").toList()) {
            const QVariantMap bm = b.toMap();
            for (const QVariant &s : bm.value("senses").toList()) {
                ++total;
                if (senses.size() < 2) senses.append(QVariantMap{{"pos", bm.value("pos")}, {"text", plainText(s.toMap().value("html").toString())}});
            }
        }
    }
    return {{"found", e.value("found")}, {"word", e.value("word")}, {"query", e.value("query")}, {"shownFor", e.value("shownFor")},
            {"syllables", e.value("syllables")}, {"senses", senses}, {"total", total},
            {"similar", e.value("similar").toStringList().mid(0, 6)}, {"suggestions", e.value("suggestions")}};
}

QStringList Engine::suggestions(const QString &word, int limit)
{
    QStringList out;
    const QString w = word.trimmed().toLower();
    if (w.size() < 2 || w.size() > 40) return out;
    auto known = [&](const QString &c) {
        for (const char p : {'n', 'v', 'a', 'r'})
            if (m_wordnet.has(c, p)) return true;
        return !m_gcide.find(c).isEmpty();
    };
    auto add = [&](const QString &c) {
        if (out.size() < limit && c != w && !out.contains(c) && known(c)) out.append(c);
    };
    // One letter swapped, left out, wrong or extra
    for (int i = 0; i + 1 < w.size(); ++i) {
        QString c = w;
        std::swap(c[i], c[i + 1]);
        add(c);
    }
    for (int i = 0; i < w.size(); ++i) add(QString(w).remove(i, 1));
    for (int i = 0; i < w.size(); ++i)
        for (char ch = 'a'; ch <= 'z'; ++ch) {
            QString c = w;
            c[i] = QLatin1Char(ch);
            add(c);
        }
    for (int i = 0; i <= w.size(); ++i)
        for (char ch = 'a'; ch <= 'z'; ++ch) add(QString(w).insert(i, QLatin1Char(ch)));
    // Inflected forms WordNet knows ("runing" → "run" is too far; "steadfastnes" isn't)
    if (out.isEmpty() && w.size() > 4)
        for (const QVariant &v : list(w.left(w.size() - 2), limit)) add(v.toMap().value("word").toString().toLower());
    return out;
}

// ---- Other languages (FreeDict add-ons) -----------------------------------------

QVariantList Engine::languages()
{
    QVariantList out;
    const QDir dir(m_root + QStringLiteral("/freedict"));
    for (const QFileInfo &fi : dir.entryInfoList({QStringLiteral("*.index")}, QDir::Files, QDir::Name)) {
        const QString id = fi.completeBaseName();                 // freedict-eng-spa
        const QStringList codes = id.section(u'-', -2).split(u'-');  // eng, spa
        if (codes.size() != 2) continue;
        const QString from = languageName(codes[0]), to = languageName(codes[1]);
        out.append(QVariantMap{{"id", id}, {"from", from}, {"to", to}, {"fromCode", codes[0]}, {"toCode", codes[1]},
                               {"title", from + QStringLiteral(" → ") + to}});
    }
    return out;
}

Dictd *Engine::freedict(const QString &id)
{
    static const QRegularExpression ok(QStringLiteral("^freedict-[a-z]{3}-[a-z]{3}$"));
    if (!ok.match(id).hasMatch()) return nullptr;
    if (auto it = m_freedict.constFind(id); it != m_freedict.cend()) return it->get();
    auto d = std::make_shared<Dictd>();
    if (!d->open(m_root + QStringLiteral("/freedict/") + id)) return nullptr;
    m_freedict.insert(id, d);
    return d.get();
}

QVariantList Engine::listIn(const QString &id, const QString &prefix, int limit)
{
    QVariantList out;
    Dictd *d = freedict(id);
    if (!d) return out;
    for (const QString &w : d->startingWith(prefix, limit)) out.append(QVariantMap{{"word", w}, {"pos", QString()}, {"from", id}});
    return out;
}

// {found, word, title, source, blocks: [{head, pron, pos, lines: [text]}], suggestions}
QVariantMap Engine::entryIn(const QString &id, const QString &word)
{
    QVariantMap out{{"query", word}, {"word", word}, {"found", false}};
    Dictd *d = freedict(id);
    if (!d) return out;
    const QStringList codes = id.section(u'-', -2).split(u'-');
    out.insert("title", languageName(codes.value(0)) + QStringLiteral(" → ") + languageName(codes.value(1)));
    out.insert("source", d->shortName());
    QVariantList blocks;
    static const QRegularExpression pron(QStringLiteral("/+([^/]+)/+"));
    static const QRegularExpression posTag(QStringLiteral("<([^>]+)>"));
    for (const QString &t : d->texts(word)) {
        QStringList lines = t.split(u'\n');
        const QString first = lines.isEmpty() ? QString() : lines.takeFirst();
        QStringList prons;
        for (auto it = pron.globalMatch(first); it.hasNext();) prons << it.next().captured(1).trimmed();
        const auto pm = posTag.match(first);
        QString head = first;
        head.remove(pron).remove(posTag);
        QStringList body;
        for (const QString &l : lines) {
            const QString s = l.trimmed();
            if (!s.isEmpty()) body << s;
        }
        blocks.append(QVariantMap{{"head", head.simplified()}, {"pron", prons.mid(0, 2).join(QStringLiteral(", "))},
                                  {"pos", pm.hasMatch() ? pm.captured(1) : QString()}, {"lines", body}});
    }
    out.insert("found", !blocks.isEmpty());
    out.insert("blocks", blocks);
    if (blocks.isEmpty()) {
        QStringList near;
        for (const QString &w : d->startingWith(word.left(qMax(2, int(word.size()) - 2)), 6)) near << w;
        out.insert("suggestions", near);
    }
    return out;
}

}   // namespace dict
