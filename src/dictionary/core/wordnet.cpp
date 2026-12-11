#include "wordnet.h"

#include <QMap>

#include <cstring>

namespace dict
{

namespace
{
const char *const kNames[4] = {"noun", "verb", "adj", "adv"};

QString cleanWord(QByteArray w)
{
    // Adjectives can carry where they may stand: "(a)", "(p)", "(ip)"
    if (w.endsWith(')')) {
        const qsizetype p = w.lastIndexOf('(');
        if (p > 0) w.truncate(p);
    }
    QString s = QString::fromUtf8(w);
    s.replace(u'_', u' ');
    return s;
}

// "definition; more of it; \"an example\"; \"another\" - Someone"
void splitGloss(const QString &gloss, QString *definition, QStringList *examples)
{
    QStringList parts;
    QString cur;
    bool quoted = false;
    for (qsizetype i = 0; i < gloss.size(); ++i) {
        const QChar c = gloss[i];
        if (c == u'"') quoted = !quoted;
        if (c == u';' && !quoted) {
            parts.append(cur.trimmed());
            cur.clear();
            continue;
        }
        cur.append(c);
    }
    if (!cur.trimmed().isEmpty()) parts.append(cur.trimmed());
    QStringList defs;
    for (QString p : parts) {
        if (p.startsWith(u'"')) {
            // "text" or "text" - Author
            const qsizetype close = p.indexOf(u'"', 1);
            QString ex = close > 0 ? p.mid(1, close - 1) : p.mid(1);
            const QString after = close > 0 ? p.mid(close + 1).trimmed() : QString();
            if (after.startsWith(u'-')) ex += QStringLiteral(" — ") + after.mid(1).trimmed();
            if (!ex.trimmed().isEmpty()) examples->append(ex.trimmed());
        } else if (!p.isEmpty()) {
            defs.append(p);
        }
    }
    *definition = defs.join(QStringLiteral("; "));
}
}   // namespace

bool WordNet::Map::open(const QString &path)
{
    file.setFileName(path);
    if (!file.open(QIODevice::ReadOnly)) return false;
    size = file.size();
    data = reinterpret_cast<const char *>(file.map(0, size));
    if (!data) return false;
    // The licence comes first, each of its lines starting with spaces
    qint64 p = 0;
    while (p < size && data[p] == ' ') {
        const void *nl = std::memchr(data + p, '\n', size_t(size - p));
        if (!nl) break;
        p = static_cast<const char *>(nl) - data + 1;
    }
    bodyStart = p;
    return true;
}

int WordNet::posIndex(char pos)
{
    switch (pos) {
    case 'n': return 0;
    case 'v': return 1;
    case 'a': case 's': return 2;
    case 'r': return 3;
    default: return -1;
    }
}

QString WordNet::posName(char pos)
{
    switch (pos) {
    case 'n': return QStringLiteral("noun");
    case 'v': return QStringLiteral("verb");
    case 'a': case 's': return QStringLiteral("adjective");
    case 'r': return QStringLiteral("adverb");
    default: return QString();
    }
}

bool WordNet::open(const QString &dir)
{
    for (int i = 0; i < 4; ++i) {
        if (!m_index[i].open(dir + QStringLiteral("/index.") + QLatin1String(kNames[i]))) return false;
        if (!m_data[i].open(dir + QStringLiteral("/data.") + QLatin1String(kNames[i]))) return false;
        QFile exc(dir + u'/' + QLatin1String(kNames[i]) + QStringLiteral(".exc"));
        if (exc.open(QIODevice::ReadOnly)) {
            while (!exc.atEnd()) {
                const QList<QByteArray> f = exc.readLine().trimmed().split(' ');
                if (f.size() < 2) continue;
                QStringList bases;
                for (int k = 1; k < f.size(); ++k) bases.append(QString::fromUtf8(f[k]));
                m_exceptions[i].insert(QString::fromUtf8(f[0]), bases);
            }
        }
    }
    m_open = true;
    return true;
}

qint64 WordNet::lowerBound(const Map &m, const QByteArray &key) const
{
    qint64 lo = m.bodyStart, hi = m.size;
    while (lo < hi) {
        const qint64 mid = lo + (hi - lo) / 2;
        qint64 s = mid;
        while (s > lo && m.data[s - 1] != '\n') --s;
        qint64 e = s;
        while (e < m.size && m.data[e] != '\n') ++e;
        qint64 k = s;
        while (k < e && m.data[k] != ' ') ++k;
        const int n = int(qMin<qint64>(k - s, key.size()));
        int c = std::memcmp(m.data + s, key.constData(), size_t(n));
        if (c == 0) c = (k - s < key.size()) ? -1 : (k - s > key.size() ? 1 : 0);
        if (c < 0) lo = e + 1;
        else hi = s;
    }
    return lo;
}

QByteArray WordNet::indexLine(const QString &lemma, char pos) const
{
    const int pi = posIndex(pos);
    if (!m_open || pi < 0) return {};
    QString l = lemma.trimmed().toLower();
    l.replace(u' ', u'_');
    const QByteArray key = l.toUtf8();
    if (key.isEmpty()) return {};
    const Map &m = m_index[pi];
    const qint64 at = lowerBound(m, key);
    if (at >= m.size) return {};
    const char *nl = static_cast<const char *>(std::memchr(m.data + at, '\n', size_t(m.size - at)));
    const QByteArray line(m.data + at, nl ? nl - (m.data + at) : m.size - at);
    if (!line.startsWith(key + ' ')) return {};
    return line;
}

QList<quint32> WordNet::senses(const QString &lemma, char pos) const
{
    QList<quint32> out;
    const QList<QByteArray> f = indexLine(lemma, pos).split(' ');
    // lemma pos synset_cnt p_cnt [ptr_symbol…] sense_cnt tagsense_cnt offsets…
    if (f.size() < 6) return out;
    const int synsets = f[2].toInt();
    const int pointers = f[3].toInt();
    const int first = 4 + pointers + 2;
    for (int i = 0; i < synsets && first + i < f.size(); ++i) {
        bool ok = false;
        const quint32 o = f[first + i].toUInt(&ok);
        if (ok) out.append(o);
    }
    return out;
}

WordNet::Synset WordNet::synset(char pos, quint32 offset) const
{
    Synset s;
    const int pi = posIndex(pos);
    if (!m_open || pi < 0) return s;
    const Map &m = m_data[pi];
    if (qint64(offset) >= m.size) return s;
    const char *start = m.data + offset;
    const char *nl = static_cast<const char *>(std::memchr(start, '\n', size_t(m.size - offset)));
    const QByteArray line(start, nl ? nl - start : m.size - offset);
    const qsizetype bar = line.indexOf(" | ");
    const QList<QByteArray> f = (bar > 0 ? line.left(bar) : line).trimmed().split(' ');
    if (f.size() < 4 || f[0].toUInt() != offset) return s;
    s.offset = offset;
    s.pos = f[2].isEmpty() ? 0 : f[2][0];
    bool ok = false;
    const int words = f[3].toInt(&ok, 16);
    int i = 4;
    for (int w = 0; w < words && i + 1 < f.size(); ++w, i += 2) s.words.append(cleanWord(f[i]));
    if (i < f.size()) {
        const int pointers = f[i].toInt();
        ++i;
        for (int p = 0; p < pointers && i + 3 < f.size(); ++p, i += 4) {
            Pointer ptr;
            ptr.symbol = QString::fromLatin1(f[i]);
            ptr.offset = f[i + 1].toUInt();
            ptr.pos = f[i + 2].isEmpty() ? 0 : (f[i + 2][0] == 's' ? 'a' : f[i + 2][0]);
            const QByteArray st = f[i + 3];
            ptr.source = st.left(2).toInt(&ok, 16);
            ptr.target = st.mid(2, 2).toInt(&ok, 16);
            s.pointers.append(ptr);
        }
    }
    if (bar > 0) splitGloss(QString::fromUtf8(line.mid(bar + 3)).trimmed(), &s.definition, &s.examples);
    return s;
}

QStringList WordNet::baseForms(const QString &word, char pos) const
{
    QStringList out;
    const int pi = posIndex(pos);
    if (pi < 0) return out;
    QString w = word.trimmed().toLower();
    w.replace(u' ', u'_');
    if (w.isEmpty()) return out;
    auto add = [&](const QString &c) {
        if (!c.isEmpty() && !out.contains(c) && has(c, pos)) out.append(c);
    };
    add(w);
    for (const QString &b : m_exceptions[pi].value(w)) add(b);
    struct Rule { const char *suffix; const char *ending; };
    static const Rule noun[] = {{"s", ""}, {"ses", "s"}, {"xes", "x"}, {"zes", "z"}, {"ches", "ch"}, {"shes", "sh"}, {"men", "man"}, {"ies", "y"}};
    static const Rule verb[] = {{"s", ""}, {"ies", "y"}, {"es", "e"}, {"es", ""}, {"ed", "e"}, {"ed", ""}, {"ing", "e"}, {"ing", ""}};
    static const Rule adj[] = {{"er", ""}, {"est", ""}, {"er", "e"}, {"est", "e"}};
    const Rule *rules = nullptr;
    int count = 0;
    if (pi == 0) { rules = noun; count = int(std::size(noun)); }
    if (pi == 1) { rules = verb; count = int(std::size(verb)); }
    if (pi == 2) { rules = adj; count = int(std::size(adj)); }
    for (int r = 0; r < count; ++r) {
        const QLatin1String suffix(rules[r].suffix);
        if (w.size() > suffix.size() && w.endsWith(suffix)) add(w.left(w.size() - suffix.size()) + QLatin1String(rules[r].ending));
    }
    // Doubled consonants: "running" → "run", "stopped" → "stop", "bigger" → "big"
    for (const char *suffix : {"ing", "ed", "er", "est"}) {
        const QLatin1String sf(suffix);
        if (w.size() > sf.size() + 2 && w.endsWith(sf)) {
            const QString stem = w.left(w.size() - sf.size());
            if (stem.size() >= 2 && stem[stem.size() - 1] == stem[stem.size() - 2]) add(stem.left(stem.size() - 1));
        }
    }
    return out;
}

QList<QPair<QString, QString>> WordNet::startingWith(const QString &prefix, int limit) const
{
    QList<QPair<QString, QString>> out;
    QString p = prefix.trimmed().toLower();
    p.replace(u' ', u'_');
    const QByteArray key = p.toUtf8();
    if (!m_open || key.isEmpty()) return out;
    QMap<QByteArray, QStringList> found;
    static const char posChar[4] = {'n', 'v', 'a', 'r'};
    for (int i = 0; i < 4; ++i) {
        const Map &m = m_index[i];
        qint64 at = lowerBound(m, key);
        int taken = 0;
        while (at < m.size && taken < limit) {
            const char *nl = static_cast<const char *>(std::memchr(m.data + at, '\n', size_t(m.size - at)));
            const qint64 end = nl ? nl - m.data : m.size;
            const char *sp = static_cast<const char *>(std::memchr(m.data + at, ' ', size_t(end - at)));
            const QByteArray lemma(m.data + at, (sp ? sp - m.data : end) - at);
            if (!lemma.startsWith(key)) break;
            found[lemma].append(posName(posChar[i]));
            ++taken;
            at = end + 1;
        }
    }
    for (auto it = found.cbegin(); it != found.cend() && out.size() < limit; ++it) {
        QString w = QString::fromUtf8(it.key());
        w.replace(u'_', u' ');
        out.append({w, it.value().join(QStringLiteral(", "))});
    }
    return out;
}

}   // namespace dict
