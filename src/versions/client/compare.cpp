#include "compare.h"

#include <QHash>

#include <algorithm>
#include <vector>

namespace versions
{
namespace
{
using Pairs = QList<std::pair<int, int>>;
constexpr qint64 kTableMost = 4000000;   // places in the table for the exact answer

// The longest common run of places, exactly (small parts only)
void exact(const QList<int> &a, int a0, int a1, const QList<int> &b, int b0, int b1, Pairs &out)
{
    const int n = a1 - a0, m = b1 - b0;
    std::vector<quint32> best(size_t(n + 1) * size_t(m + 1), 0);
    const auto at = [&](int x, int y) -> quint32 & { return best[size_t(x) * size_t(m + 1) + size_t(y)]; };
    for (int x = n - 1; x >= 0; --x)
        for (int y = m - 1; y >= 0; --y) at(x, y) = a.at(a0 + x) == b.at(b0 + y) ? at(x + 1, y + 1) + 1 : std::max(at(x + 1, y), at(x, y + 1));
    for (int x = 0, y = 0; x < n && y < m;) {
        if (a.at(a0 + x) == b.at(b0 + y)) out += {a0 + x++, b0 + y++};
        else if (at(x + 1, y) >= at(x, y + 1)) ++x;
        else ++y;
    }
}

// Big parts: what's there exactly once on both sides holds the rest in place
void match(const QList<int> &a, int a0, int a1, const QList<int> &b, int b0, int b1, Pairs &out)
{
    while (a0 < a1 && b0 < b1 && a.at(a0) == b.at(b0)) out += {a0++, b0++};
    Pairs end;
    while (a0 < a1 && b0 < b1 && a.at(a1 - 1) == b.at(b1 - 1)) end += {--a1, --b1};
    if (a0 < a1 && b0 < b1) {
        if (qint64(a1 - a0 + 1) * (b1 - b0 + 1) <= kTableMost) {
            exact(a, a0, a1, b, b0, b1, out);
        } else {
            QHash<int, std::pair<int, int>> seenA, seenB;   // value → how many, where
            for (int i = a0; i < a1; ++i) { auto &s = seenA[a.at(i)]; ++s.first; s.second = i; }
            for (int i = b0; i < b1; ++i) { auto &s = seenB[b.at(i)]; ++s.first; s.second = i; }
            Pairs once;   // in a's order
            for (int i = a0; i < a1; ++i)
                if (seenA.value(a.at(i)).first == 1 && seenB.value(a.at(i)).first == 1) once += {i, seenB.value(a.at(i)).second};
            // The longest run of them that's in b's order too
            std::vector<int> tails, back(size_t(once.size()), -1);
            for (int i = 0; i < once.size(); ++i) {
                const auto it = std::lower_bound(tails.begin(), tails.end(), once.at(i).second, [&](int k, int v) { return once.at(k).second < v; });
                if (it != tails.begin()) back[size_t(i)] = *(it - 1);
                if (it == tails.end()) tails.push_back(i);
                else *it = i;
            }
            Pairs held;
            for (int i = tails.empty() ? -1 : tails.back(); i >= 0; i = back[size_t(i)]) held.prepend(once.at(i));
            for (const auto &[x, y] : std::as_const(held)) {
                match(a, a0, x, b, b0, y, out);
                out += {x, y};
                a0 = x + 1;
                b0 = y + 1;
            }
            if (!held.isEmpty()) match(a, a0, a1, b, b0, b1, out);
        }
    }
    for (auto it = end.crbegin(); it != end.crend(); ++it) out += *it;
}

struct Word
{
    QString text;
    QString before;   // the white space before it
    bool changed = true;
};

// Writing without spaces between words: each character counts as one
bool aWordItself(QChar c)
{
    switch (c.script()) {
    case QChar::Script_Han: case QChar::Script_Hiragana: case QChar::Script_Katakana: case QChar::Script_Thai: case QChar::Script_Lao:
    case QChar::Script_Khmer: case QChar::Script_Myanmar: return !c.isPunct();
    default: return false;
    }
}

QList<Word> wordsOf(const QString &text)
{
    QList<Word> out;
    QString space;
    for (qsizetype i = 0; i < text.size();) {
        if (text.at(i).isSpace()) {
            space += text.at(i++);
            continue;
        }
        const qsizetype from = i;
        if (aWordItself(text.at(i))) ++i;
        else
            while (i < text.size() && !text.at(i).isSpace() && !aWordItself(text.at(i))) ++i;
        out += {text.mid(from, i - from), space, true};
        space.clear();
    }
    return out;
}

struct Numbers   // the same text, the same number
{
    QHash<QString, int> known;
    int of(const QString &text)
    {
        const auto at = known.constFind(text);
        if (at != known.cend()) return *at;
        const int n = int(known.size());
        known.insert(text, n);
        return n;
    }
};

QString html(const QList<Word> &words, bool exactSpaces)
{
    QString out;
    bool open = false;
    for (qsizetype i = 0; i < words.size(); ++i) {
        const Word &w = words.at(i);
        QString space = w.before;
        if (exactSpaces) {
            space.replace(u'\t', QStringLiteral("    "));
            space.replace(u' ', QChar(0xa0));
            if (i > 0 && space.size() == 1) space = QStringLiteral(" ");   // (may break the line there)
        } else {
            space = i > 0 && !space.isEmpty() ? QStringLiteral(" ") : QString();
        }
        if (open && !w.changed) {
            out += QLatin1String("</span>");
            open = false;
        }
        const bool opens = w.changed && !open;
        if (opens) out += space + QLatin1String("<span class=\"x\">") + w.text.toHtmlEscaped();
        else out += space + w.text.toHtmlEscaped();
        open = w.changed;
    }
    if (open) out += QLatin1String("</span>");
    return out;
}
}

QList<std::pair<int, int>> matching(const QList<int> &a, const QList<int> &b)
{
    Pairs out;
    match(a, 0, int(a.size()), b, 0, int(b.size()), out);
    return out;
}

TextChange compareText(const QList<Block> &then, const QList<Block> &now)
{
    // Whole paragraphs first, then word by word between the ones that stayed
    Numbers blocks;
    QList<int> a, b;
    for (const Block &x : then) a += blocks.of(x.kind + u'\n' + x.text);
    for (const Block &x : now) b += blocks.of(x.kind + u'\n' + x.text);
    Pairs same = matching(a, b);
    same += {int(then.size()), int(now.size())};

    QList<QList<Word>> thenWords, nowWords;
    for (const Block &x : then) thenWords += wordsOf(x.text);
    for (const Block &x : now) nowWords += wordsOf(x.text);
    int x = 0, y = 0;
    for (const auto &[toX, toY] : std::as_const(same)) {
        Numbers words;
        QList<int> left, right;
        QList<Word *> leftWords, rightWords;
        for (int i = x; i < toX; ++i)
            for (Word &w : thenWords[i]) { left += words.of(w.text); leftWords += &w; }
        for (int i = y; i < toY; ++i)
            for (Word &w : nowWords[i]) { right += words.of(w.text); rightWords += &w; }
        const Pairs stayed = matching(left, right);
        for (const auto &[i, j] : stayed) leftWords.at(i)->changed = rightWords.at(j)->changed = false;
        // A lone "the" or "a" left between changes says nothing: it goes with them
        const auto alone = [](const QList<Word *> &words, qsizetype from, qsizetype to) {
            return from > 0 && to + 1 < words.size() && words.at(from - 1)->changed && words.at(to + 1)->changed;
        };
        for (qsizetype from = 0; from < stayed.size();) {
            qsizetype to = from, letters = leftWords.at(stayed.at(from).first)->text.size();
            while (to + 1 < stayed.size() && stayed.at(to + 1).first == stayed.at(to).first + 1 && stayed.at(to + 1).second == stayed.at(to).second + 1)
                letters += leftWords.at(stayed.at(++to).first)->text.size();
            if (letters <= 4 && alone(leftWords, stayed.at(from).first, stayed.at(to).first) && alone(rightWords, stayed.at(from).second, stayed.at(to).second))
                for (qsizetype k = from; k <= to; ++k) leftWords.at(stayed.at(k).first)->changed = rightWords.at(stayed.at(k).second)->changed = true;
            from = to + 1;
        }
        if (toX < then.size())
            for (Word &w : thenWords[toX]) w.changed = false;
        if (toY < now.size())
            for (Word &w : nowWords[toY]) w.changed = false;
        x = toX + 1;
        y = toY + 1;
    }

    TextChange out;
    const auto show = [](const QList<Block> &from, const QList<QList<Word>> &words, QList<Shown> &to, int &count, int &first) {
        for (qsizetype i = 0; i < from.size(); ++i) {
            const Block &b = from.at(i);
            const int changed = int(std::count_if(words.at(i).cbegin(), words.at(i).cend(), [](const Word &w) { return w.changed; }));
            to += {b.kind, b.level, html(words.at(i), b.kind == QLatin1String("line")), changed > 0};
            count += changed;
            if (changed && first < 0) first = int(i);
        }
    };
    show(then, thenWords, out.then, out.gone, out.firstThen);
    show(now, nowWords, out.now, out.came, out.firstNow);
    return out;
}

QList<SheetChange> compareSheets(const QList<Sheet> &then, const QList<Sheet> &now)
{
    QList<SheetChange> out;
    const auto one = [](const Sheet &a, const Sheet &b) {
        SheetChange c;
        c.name = b.name.isEmpty() ? a.name : b.name;
        const auto cells = [&](const QList<QStringList> &rows) {
            QList<QList<Cell>> list;
            for (const QStringList &row : rows) {
                QList<Cell> line;
                for (qsizetype i = 0; i < row.size(); ++i) {
                    line += {row.at(i), false};
                    while (c.widths.size() <= i) c.widths += 0;
                    c.widths[i] = std::max(c.widths.at(i), int(row.at(i).size()));
                }
                list += line;
            }
            return list;
        };
        c.then = cells(a.rows);
        c.now = cells(b.rows);
        // A row that differs: cell by cell (one that's only on one side differs whole)
        const auto differ = [&](int x, int y) {
            const qsizetype wide = std::max(x < 0 ? 0 : c.then.at(x).size(), y < 0 ? 0 : c.now.at(y).size());
            for (qsizetype i = 0; i < wide; ++i) {
                const QString left = x < 0 ? QString() : i < c.then.at(x).size() ? c.then.at(x).at(i).text : QString();
                const QString right = y < 0 ? QString() : i < c.now.at(y).size() ? c.now.at(y).at(i).text : QString();
                if (left == right) continue;
                ++c.changed;
                if (x >= 0) {
                    while (c.then.at(x).size() <= i) c.then[x] += Cell{};
                    c.then[x][i].changed = true;
                    if (c.firstThen < 0) c.firstThen = x;
                }
                if (y >= 0) {
                    while (c.now.at(y).size() <= i) c.now[y] += Cell{};
                    c.now[y][i].changed = true;
                    if (c.firstNow < 0) c.firstNow = y;
                }
            }
        };
        Numbers rows, heads;
        QList<int> ra, rb, ha, hb;
        for (const QStringList &r : a.rows) { ra += rows.of(r.join(QChar(1))); ha += heads.of(r.value(0)); }
        for (const QStringList &r : b.rows) { rb += rows.of(r.join(QChar(1))); hb += heads.of(r.value(0)); }
        Pairs same = matching(ra, rb);
        same += {int(a.rows.size()), int(b.rows.size())};
        int x = 0, y = 0;
        for (const auto &[toX, toY] : std::as_const(same)) {
            // Between rows that stayed: rows with the same first cell go together, then by their order
            Pairs named = matching(ha.mid(x, toX - x), hb.mid(y, toY - y));
            named += {toX - x, toY - y};
            int i = 0, j = 0;
            for (const auto &[toI, toJ] : std::as_const(named)) {
                for (; i < toI || j < toJ; ++i, ++j) differ(i < toI ? x + i : -1, j < toJ ? y + j : -1);
                if (x + toI < toX && y + toJ < toY) differ(x + toI, y + toJ);
                i = toI + 1;
                j = toJ + 1;
            }
            x = toX + 1;
            y = toY + 1;
        }
        return c;
    };
    QList<bool> used(then.size(), false);
    for (const Sheet &b : now) {
        qsizetype at = -1;
        for (qsizetype i = 0; i < then.size() && at < 0; ++i)
            if (!used.at(i) && then.at(i).name == b.name) at = i;
        if (at < 0 && then.size() == 1 && now.size() == 1) at = 0;   // (the only one, by another name)
        if (at >= 0) used[at] = true;
        out += one(at >= 0 ? then.at(at) : Sheet{b.name, {}}, b);
    }
    for (qsizetype i = 0; i < then.size(); ++i)
        if (!used.at(i)) out += one(then.at(i), Sheet{then.at(i).name, {}});
    return out;
}

QList<Block> linesOf(const QString &text)
{
    QList<Block> out;
    for (QStringView line : QStringView(text).split(u'\n')) {
        if (line.endsWith(u'\r')) line.chop(1);
        out += {QStringLiteral("line"), 1, line.toString()};
    }
    while (!out.isEmpty() && out.last().text.isEmpty()) out.removeLast();
    return out;
}

Sheet sheetOf(const QString &text, QChar between)
{
    Sheet s;
    QStringList row;
    QString cell;
    bool quoted = false;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        if (quoted) {
            if (ch != u'"') cell += ch;
            else if (i + 1 < text.size() && text.at(i + 1) == u'"') cell += text.at(++i);
            else quoted = false;
        } else if (ch == u'"' && cell.isEmpty()) {
            quoted = true;
        } else if (ch == between) {
            row += cell;
            cell.clear();
        } else if (ch == u'\n') {
            row += cell;
            cell.clear();
            s.rows += row;
            row.clear();
        } else if (ch != u'\r') {
            cell += ch;
        }
    }
    if (!cell.isEmpty() || !row.isEmpty()) {
        row += cell;
        s.rows += row;
    }
    return s;
}
}
