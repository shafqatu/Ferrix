#include "gcide.h"

#include <QHash>
#include <QRegularExpression>

namespace dict
{

namespace
{
QChar mark(QChar c)
{
    switch (c.unicode()) {
    case '=': return QChar(0x0304);    // macron: ā
    case '^': return QChar(0x0302);    // circumflex (before the letter): â
    case '\'': return QChar(0x0301);   // acute: é
    case '`': return QChar(0x0300);    // grave: è
    case '"': return QChar(0x0308);    // diaeresis: ö
    case '~': return QChar(0x0303);    // tilde: ñ, ẽ
    case '.': return QChar(0x0307);    // dot above: ȧ
    case ',': return QChar(0x0327);    // cedilla: ç
    case '-': return QChar(0x0331);    // macron below
    default: return QChar();
    }
}

QString escape(QString s)
{
    s.replace(u'&', QStringLiteral("&amp;"));
    s.replace(u'<', QStringLiteral("&lt;"));
    s.replace(u'>', QStringLiteral("&gt;"));
    return s;
}

QString collapse(const QString &s)
{
    static const QRegularExpression ws(QStringLiteral("\\s+"));
    return QString(s).replace(ws, QStringLiteral(" ")).trimmed();
}

// Plain GCIDE text → rich text: {Word} links, “quotes”, — authors
QString richText(const QString &text, bool firstBold = false)
{
    QString s = escape(collapse(text));
    static const QRegularExpression ref(QStringLiteral("\\{([^{}]+)\\}"));
    bool first = firstBold;
    QString out;
    qsizetype at = 0;
    for (auto it = ref.globalMatch(s); it.hasNext();) {
        const auto m = it.next();
        out += s.mid(at, m.capturedStart() - at);
        const QString w = m.captured(1);
        if (first) {
            out += QStringLiteral("<b>") + w + QStringLiteral("</b>");
            first = false;
        } else {
            QString target = w;
            target.replace(u'"', QString()).replace(u'*', QString()).replace(u'`', QString());
            out += QStringLiteral("<a href=\"") + target.toHtmlEscaped() + QStringLiteral("\">") + w + QStringLiteral("</a>");
        }
        at = m.capturedEnd();
    }
    out += s.mid(at);
    // "quoted" → “quoted”; --Author → — Author
    QString q;
    bool open = true;
    bool inTag = false;
    for (const QChar c : out) {
        if (c == u'<') inTag = true;
        if (c == u'>') inTag = false;
        if (c == u'"' && !inTag) {
            q += open ? QChar(0x201C) : QChar(0x201D);
            open = !open;
        } else {
            q += c;
        }
    }
    q.replace(QStringLiteral(" --"), QStringLiteral(" — "));
    q.replace(QStringLiteral("--"), QStringLiteral("—"));
    return q;
}

QString expandOrigin(QString s)
{
    struct A { const char *abbr; const char *word; };
    static const A list[] = {
        {"OHG.", "Old High German"}, {"MHG.", "Middle High German"}, {"AS.", "Old English"}, {"OE.", "Middle English"},
        {"OF.", "Old French"}, {"LL.", "Late Latin"}, {"NL.", "New Latin"}, {"ML.", "Medieval Latin"}, {"LGr.", "Late Greek"},
        {"Gr.", "Greek"}, {"L.", "Latin"}, {"F.", "French"}, {"G.", "German"}, {"D.", "Dutch"}, {"It.", "Italian"},
        {"Sp.", "Spanish"}, {"Pg.", "Portuguese"}, {"Icel.", "Icelandic"}, {"Dan.", "Danish"}, {"Sw.", "Swedish"},
        {"Goth.", "Gothic"}, {"Skr.", "Sanskrit"}, {"Heb.", "Hebrew"}, {"Ar.", "Arabic"}, {"Per.", "Persian"},
        {"Russ.", "Russian"}, {"Ir.", "Irish"}, {"W.", "Welsh"}, {"Gael.", "Gaelic"}, {"Lith.", "Lithuanian"},
        {"Prov.", "Provençal"}, {"Pr.", "Provençal"}, {"Hind.", "Hindi"}, {"Turk.", "Turkish"}, {"Chin.", "Chinese"},
        {"Jap.", "Japanese"}, {"Malay.", "Malay"}, {"Arm.", "Armenian"}, {"Armor.", "Breton"}, {"Fries.", "Frisian"},
        {"LG.", "Low German"}, {"OS.", "Old Saxon"}, {"Cf.", "compare"}, {"cf.", "compare"}, {"fr.", "from"},
        {"dim.", "diminutive of"}, {"p. p.", "past participle"}, {"pr. p.", "present participle"},
    };
    for (const A &a : list) {
        const QRegularExpression re(QStringLiteral("(?<![A-Za-z])") + QRegularExpression::escape(QString::fromUtf8(a.abbr)));
        s.replace(re, QString::fromUtf8(a.word));
    }
    return s;
}

struct PosName { const char *abbr; const char *word; };
QString posWords(const QString &raw)
{
    static const PosName list[] = {
        {"v. t. & i.", "verb"}, {"v. i. & t.", "verb"}, {"v. t.", "verb (with an object)"}, {"v. i.", "verb (without an object)"},
        {"n. pl.", "plural noun"}, {"n.", "noun"}, {"a.", "adjective"}, {"adv.", "adverb"}, {"prep.", "preposition"},
        {"conj.", "conjunction"}, {"interj.", "interjection"}, {"pron.", "pronoun"}, {"p. p.", "past participle"},
        {"imp.", "past tense"}, {"p. pr.", "present participle"}, {"p. a.", "adjective"}, {"vb. n.", "verbal noun"},
        {"pl.", "plural"}, {"v.", "verb"}, {"prefix", "prefix"}, {"suffix", "suffix"}, {"superl.", "superlative"},
        {"compar.", "comparative"}, {"adj.", "adjective"},
    };
    const QString r = collapse(raw);
    for (const PosName &p : list)
        if (r.startsWith(QLatin1String(p.abbr))) return QString::fromUtf8(p.word);
    return QString();
}

QString labelWords(const QString &inside)
{
    static const QHash<QString, QString> labels{
        {"Obs.", "old"}, {"Obs", "old"}, {"R.", "rare"}, {"Colloq.", "informal"}, {"Archaic", "old-fashioned"},
        {"Slang", "slang"}, {"Poetic", "poetic"}, {"Scot.", "Scottish"}, {"U.S.", "US"}, {"Prov. Eng.", "regional"},
        {"Eng.", "British"}, {"Low", "vulgar"}, {"Cant", "cant"}, {"Rare", "rare"}, {"Vulgar", "vulgar"},
    };
    return labels.value(inside.trimmed());
}
}   // namespace

QString gcideLetters(const QString &text)
{
    static const QHash<QString, QString> named{
        {"imac", "ī"}, {"add", "ä"}, {"aum", "ä"}, {"udd", "ṳ"}, {"ae", "æ"}, {"AE", "Æ"}, {"oe", "œ"}, {"OE", "Œ"},
        {"=ae", "ǣ"}, {"=oo", "o͞o"}, {"oo^", "o͝o"}, {"eth", "ð"}, {"thorn", "þ"}, {"yogh", "ȝ"}, {"ng", "ŋ"},
        {"th", "th"}, {"asl", "a"}, {"dsdot", "ḍ"}, {"root", "√"}, {"deg", "°"}, {"sect", "§"}, {"bar", "|"},
        {"prime", "′"}, {"bprime", "″"}, {"pounds", "£"}, {"middot", "·"}, {"rarr", "→"}, {"nbsp", " "},
        {"ldqo", "“"}, {"rdqo", "”"}, {"times", "×"}, {"divby", "÷"}, {"div", "÷"}, {"flat", "♭"}, {"sharp", "♯"},
        {"dagger", "†"}, {"dag", "†"}, {"hand", "☞"}, {"para", "¶"}, {"min", "′"}, {"sec", "″"}, {"colret", ""},
        {"alpha", "α"}, {"beta", "β"}, {"gamma", "γ"}, {"Gamma", "Γ"}, {"delta", "δ"}, {"Delta", "Δ"}, {"epsilon", "ε"},
        {"zeta", "ζ"}, {"eta", "η"}, {"theta", "θ"}, {"iota", "ι"}, {"kappa", "κ"}, {"lambda", "λ"}, {"Lambda", "Λ"},
        {"mu", "μ"}, {"nu", "ν"}, {"xi", "ξ"}, {"omicron", "ο"}, {"pi", "π"}, {"rho", "ρ"}, {"sigma", "σ"}, {"tau", "τ"},
        {"upsilon", "υ"}, {"Upsilon", "Υ"}, {"phi", "φ"}, {"chi", "χ"}, {"Chi", "Χ"}, {"psi", "ψ"}, {"omega", "ω"},
        {"digamma", "ϝ"}, {"asper", "ʽ"}, {"zdot", "ż"}, {"break", ""},
    };
    static const QRegularExpression code(QStringLiteral("\\[([^\\[\\]\\s]{1,7})\\]"));
    static const QString dotBelow = QStringLiteral("rnthmsdlzk");
    QString out;
    out.reserve(text.size());
    qsizetype at = 0;
    for (auto it = code.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        out += text.mid(at, m.capturedStart() - at);
        at = m.capturedEnd();
        const QString c = m.captured(1);
        if (const auto n = named.constFind(c); n != named.cend()) {
            out += *n;
            continue;
        }
        if (c.size() == 2 && c[1].isLetter() && c[0] == u'*') { out += c[1]; continue; }
        if (c.size() == 2 && c[1].isLetter() && !mark(c[0]).isNull()) {
            QChar mk = mark(c[0]);
            if (c[0] == u'.' && dotBelow.contains(c[1])) mk = QChar(0x0323);
            out += c[1];
            out += mk;
            continue;
        }
        if (c.size() == 2 && c[0].isLetter() && c[1] == u'^') { out += c[0]; out += QChar(0x0306); continue; }   // breve: ĕ
        out += m.captured(0);   // a label ([Obs.]) or something else: kept
    }
    out += text.mid(at);
    return out.normalized(QString::NormalizationForm_C);
}

QString plainText(const QString &html)
{
    static const QRegularExpression tag(QStringLiteral("<[^>]*>"));
    QString s = QString(html).remove(tag);
    s.replace(QStringLiteral("&lt;"), QStringLiteral("<")).replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    s.replace(QStringLiteral("&quot;"), QStringLiteral("\"")).replace(QStringLiteral("&#39;"), QStringLiteral("'"));
    s.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    return s;
}

QList<GcideBlock> parseGcide(const QString &raw)
{
    QList<GcideBlock> blocks;
    QString text = gcideLetters(raw);
    text.remove(u'\r');
    // The sources' tags: [1913 Webster], [PJC], [WordNet 1.5] …
    static const QRegularExpression tags(QStringLiteral(
        "\\[[^\\[\\]]*(?:Webster|PJC|WordNet|Century|Chambers|Rehder|RDH|MW10|Bouvier|Black's|Feb\\. 1998|Stedman|Mead|Hutton|Johnson|Ure)[^\\[\\]]*\\]"));
    text.remove(tags);
    const QStringList lines = text.split(u'\n');
    static const QRegularExpression headLine(QStringLiteral("^\\S[^\\\\]*\\\\[^\\\\]+\\\\"));
    static const QRegularExpression numbered(QStringLiteral("^\\s{1,8}(\\d+)\\.\\s+(.*)$"));

    enum Kind { Header, Sense, Quote, Phrase, Note, Syn };
    GcideBlock *b = nullptr;
    Kind kind = Header;
    QString cur, number;
    bool blank = false;
    auto finish = [&] {
        if (!b) return;
        const QString t = cur.trimmed();
        cur.clear();
        if (t.isEmpty() && kind != Header) return;
        if (kind == Header) {
            QString h = collapse(t);
            const qsizetype b1 = h.indexOf(u'\\'), b2 = b1 >= 0 ? h.indexOf(u'\\', b1 + 1) : -1;
            if (b1 < 0 || b2 < 0) return;
            b->headword = h.left(b1).trimmed();
            QString syl = h.mid(b1 + 1, b2 - b1 - 1);
            for (QChar c : {QChar(u'"'), QChar(u'*'), QChar(u'`'), QChar(u'\'')}) syl.replace(c, QChar(0x00B7));
            while (syl.contains(QStringLiteral("··"))) syl.replace(QStringLiteral("··"), QStringLiteral("·"));
            syl = syl.trimmed();
            while (syl.startsWith(QChar(0x00B7))) syl.remove(0, 1);
            while (syl.endsWith(QChar(0x00B7))) syl.chop(1);
            if (syl.size() > 1 && syl[0].isUpper() && syl.mid(1) == syl.mid(1).toLower()) syl[0] = syl[0].toLower();
            b->syllables = syl.contains(u',') ? syl.section(u',', 0, 0).trimmed() : syl;
            QString rest = h.mid(b2 + 1).trimmed();
            if (rest.startsWith(u'(')) {
                int depth = 0;
                qsizetype i = 0;
                for (; i < rest.size(); ++i) {
                    if (rest[i] == u'(') ++depth;
                    if (rest[i] == u')' && --depth == 0) break;
                }
                QString pron = rest.mid(1, i - 1);
                pron.replace(u'"', QChar(0x2032)).replace(u'`', QChar(0x2033)).replace(u'*', QChar(0x00B7));
                b->pronunciation = pron.trimmed();
                rest = rest.mid(i + 1).trimmed();
            }
            while (rest.startsWith(u',')) rest = rest.mid(1).trimmed();
            // The part of speech: up to the first , ; or [
            qsizetype end = rest.size();
            for (QChar c : {QChar(u','), QChar(u';'), QChar(u'[')}) {
                const qsizetype p = rest.indexOf(c);
                if (p >= 0 && p < end) end = p;
            }
            const QString posRaw = rest.left(end).trimmed();
            static const QRegularExpression posOnly(QStringLiteral("^[a-zA-Z. &]{1,24}$"));
            if (posOnly.match(posRaw).hasMatch() && !posWords(posRaw).isEmpty()) {
                b->pos = posWords(posRaw);
                rest = rest.mid(end).trimmed();
            }
            // Bracketed groups: the origin, forms ([imp. & p. p. …]) and labels ([Obs.])
            QString left;
            QString label;
            int depth = 0;
            QString group;
            for (const QChar c : rest) {
                if (c == u'[') {
                    if (depth++ == 0) { group.clear(); continue; }
                }
                if (c == u']' && depth > 0) {
                    if (--depth == 0) {
                        const QString g = group.trimmed();
                        if (const QString l = labelWords(g); !l.isEmpty()) label = l;
                        else if (g.startsWith(QLatin1String("imp.")) || g.startsWith(QLatin1String("p. p.")) || g.startsWith(QLatin1String("pl."))
                                 || g.startsWith(QLatin1String("Written also")) || g.startsWith(QLatin1String("Also")))
                            ;
                        else if (b->origin.isEmpty())
                            b->origin = richText(expandOrigin(g));
                        continue;
                    }
                }
                if (depth > 0) group += c;
                else left += c;
            }
            left = collapse(left);
            while (!left.isEmpty() && (left[0] == u',' || left[0] == u';' || left[0] == u'.')) left = left.mid(1).trimmed();
            static const QRegularExpression forms(QStringLiteral("^(?:pl\\.|imp\\.|p\\. ?p\\.|p\\. ?pr\\.|superl\\.|compar\\.)\\s*\\{[^}]*\\}[^.;]*[.;]?\\s*"));
            left.remove(forms);
            if (left.size() > 2 && left.contains(QRegularExpression(QStringLiteral("[A-Za-z]{2}"))))
                b->senses.append({QString(), richText(left), label});
            return;
        }
        if (kind == Sense) {
            QString label;
            static const QRegularExpression lab(QStringLiteral("\\[(Obs\\.|R\\.|Colloq\\.|Archaic|Slang|Poetic|Scot\\.|U\\.S\\.|Prov\\. Eng\\.|Rare|Low)\\]"));
            QString body = t;
            if (const auto m = lab.match(body); m.hasMatch()) {
                label = labelWords(m.captured(1));
                body.remove(m.capturedStart(), m.capturedLength());
            }
            b->senses.append({number, richText(body), label});
        } else if (kind == Quote) {
            if (!b->senses.isEmpty()) b->senses.last().html += QStringLiteral("<br><i>") + richText(t) + QStringLiteral("</i>");
        } else if (kind == Phrase) {
            b->phrases.append(richText(t, true));
        } else if (kind == Note) {
            b->notes.append(richText(t.mid(t.indexOf(u':') + 1)));
        } else if (kind == Syn) {
            QString list = collapse(t.mid(t.indexOf(u':') + 1));
            list.remove(QStringLiteral("--"));
            for (QString s : list.split(QRegularExpression(QStringLiteral("[;,]")), Qt::SkipEmptyParts)) {
                s = s.trimmed();
                while (s.endsWith(u'.')) s.chop(1);
                s.remove(u'{').remove(u'}');
                if (!s.isEmpty() && s.size() < 40 && !b->synonyms.contains(s, Qt::CaseInsensitive)) b->synonyms.append(s);
            }
        }
    };

    for (const QString &line : lines) {
        if (headLine.match(line).hasMatch()) {
            finish();
            blocks.append(GcideBlock());
            b = &blocks.last();
            kind = Header;
            cur = line;
            blank = false;
            continue;
        }
        if (!b) continue;
        if (line.trimmed().isEmpty()) {
            blank = true;
            continue;
        }
        const auto num = numbered.match(line);
        if (num.hasMatch()) {
            finish();
            kind = Sense;
            number = num.captured(1);
            cur = num.captured(2);
            blank = false;
            continue;
        }
        const QString t = line.trimmed();
        if (blank) {
            const int indent = int(line.size() - QString(line).remove(QRegularExpression(QStringLiteral("^\\s+"))).size());
            if (indent >= 8 && (kind == Sense || kind == Quote)) {
                // A quotation under the last meaning
                finish();
                if (!b->senses.isEmpty()) {
                    kind = Quote;
                    cur = t;
                    blank = false;
                    continue;
                }
            }
            finish();
            if (t.startsWith(u'{')) { kind = Phrase; number.clear(); }
            else if (t.startsWith(QLatin1String("Note:"))) kind = Note;
            else if (t.startsWith(QLatin1String("Syn:")) || t.startsWith(QLatin1String("Syn."))) kind = Syn;
            else { kind = Sense; number.clear(); }
            cur = t;
            blank = false;
            continue;
        }
        cur += u' ' + t;
    }
    finish();
    // Blocks that didn't parse
    for (qsizetype i = blocks.size() - 1; i >= 0; --i)
        if (blocks[i].headword.isEmpty()) blocks.removeAt(i);
    return blocks;
}

}   // namespace dict
