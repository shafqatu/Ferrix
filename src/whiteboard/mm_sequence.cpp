// Mermaid readers: Sequence, ZenUML, git graph, class and entity relationship diagrams.
#include "graphlayout.h"
#include "mermaid.h"

#include <QHash>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QStringView>
#include <algorithm>
#include <cmath>
#include <functional>

namespace Wb::Mermaid
{
namespace
{
using Layout::Direction;

constexpr int kMaxPeople = 300;     // sequence participants
constexpr int kMaxEvents = 1500;    // messages, notes and blocks
constexpr int kMaxCommits = 1200;
constexpr int kMaxBranches = 100;
constexpr int kMaxBoxes = 400;      // classes, entities, notes
constexpr int kMaxLinks = 800;      // relations
constexpr int kMaxDepth = 60;       // blocks inside blocks
constexpr qreal kWords = 18;        // message, member and attribute words

QColor muted() { return QColor(0x64, 0x74, 0x8B); }
QColor noteFill() { return QColor(0xFD, 0xE6, 0x8A); }
QColor paper() { return QColor(Qt::white); }

Diagnostic warning(int line, int col, int len, const QString &m) { return Diagnostic{line, std::max(0, col), std::max(0, len), false, m}; }
Diagnostic mistake(int line, int col, int len, const QString &m) { return Diagnostic{line, std::max(0, col), std::max(0, len), true, m}; }
QString linksSkipped() { return QObject::tr("Skipped: links and click actions never run on the board."); }

// At most 200 notes about the text: the first ones say enough
void capDiagnostics(Result &r)
{
    if (r.diagnostics.size() <= 200) return;
    const int more = int(r.diagnostics.size()) - 200;
    const QList<Diagnostic> dropped = r.diagnostics.mid(200);
    r.diagnostics = r.diagnostics.mid(0, 200);
    // A mistake is never hidden: it keeps the last drawing
    if (r.ok())
        for (const Diagnostic &d : dropped)
            if (d.error) { r.diagnostics << d; break; }
    r.diagnostics << Diagnostic{r.diagnostics.last().line, 0, 0, false, QObject::tr("…and %1 more lines like these.").arg(more)};
}

QString counted(int n, const QString &one, const QString &many) { return QStringLiteral("%1 %2").arg(n).arg(n == 1 ? one : many); }

int indentOf(const QString &l)
{
    int i = 0;
    while (i < l.size() && l[i].isSpace()) ++i;
    return i;
}

int skipSpaces(const QString &t, int from)
{
    from = std::max(0, from);
    while (from < t.size() && t[from].isSpace()) ++from;
    return from;
}

int trimEnd(const QString &t, int to)
{
    to = std::min<int>(to, int(t.size()));
    while (to > 0 && t[to - 1].isSpace()) --to;
    return to;
}

// The first word (up to a space)
QString head(const QString &t)
{
    int i = 0;
    while (i < t.size() && !t[i].isSpace()) ++i;
    return t.left(i);
}

bool at(const QString &t, int i, QLatin1String tok) { return i >= 0 && i <= t.size() && QStringView(t).mid(i).startsWith(tok); }

// Index of ch in t outside "quotes" (from `from`), or -1
int findOutside(const QString &t, QChar ch, int from = 0)
{
    bool q = false;
    for (int i = std::max(0, from); i < t.size(); ++i) {
        if (t[i] == QLatin1Char('"')) q = !q;
        else if (!q && t[i] == ch) return i;
    }
    return -1;
}

// A statement: a line's words without the indent and the closing ;
struct Line {
    QString t;
    int col = 0;     // where t starts in the line
    int line = 0;    // 1-based
};

Line lineAt(const Source &s, int i)
{
    const QString &l = s.code[i];
    Line out;
    out.line = i + 1;
    out.col = indentOf(l);
    int end = trimEnd(l, int(l.size()));
    if (end > out.col && l[end - 1] == QLatin1Char(';')) end = trimEnd(l, end - 1);
    out.t = end > out.col ? l.mid(out.col, end - out.col) : QString();
    return out;
}

// accTitle / accDescr (one line or { … }): read quietly. True when line i was one (i moves past a block).
bool skipAccessibility(const Source &s, int &i, const QString &t)
{
    if (!t.startsWith(QLatin1String("accTitle"), Qt::CaseInsensitive) && !t.startsWith(QLatin1String("accDescr"), Qt::CaseInsensitive)) return false;
    if (t.contains(QLatin1Char('{')) && !t.contains(QLatin1Char('}')))
        while (i + 1 < s.count() && !s.code[i].contains(QLatin1Char('}')) ) ++i;
    return true;
}

// A colour from CSS, with rgba()'s see-through blended onto white paper
QColor paintColour(const QString &cssIn, bool *transparent = nullptr)
{
    const QString css = cssIn.trimmed();
    if (css.compare(QLatin1String("transparent"), Qt::CaseInsensitive) == 0 || css.compare(QLatin1String("none"), Qt::CaseInsensitive) == 0) {
        if (transparent) *transparent = true;
        return {};
    }
    if (css.size() > 60) return {};
    QColor c = colourFrom(css);
    if (!c.isValid()) return c;
    if (css.startsWith(QLatin1String("rgba"), Qt::CaseInsensitive)) {
        const int comma = int(css.lastIndexOf(QLatin1Char(','))), close = int(css.lastIndexOf(QLatin1Char(')')));
        bool ok = false;
        const double a = css.mid(comma + 1, (close < 0 ? int(css.size()) : close) - comma - 1).trimmed().toDouble(&ok);
        if (ok && a >= 0 && a < 1)
            c = QColor::fromRgbF(float(1 - a + a * c.redF()), float(1 - a + a * c.greenF()), float(1 - a + a * c.blueF()));
    }
    return c;
}

// CSS-like styles from style / classDef lines
struct Css {
    QColor fill, stroke;
    qreal width = -1;
    bool dashed = false;
    bool any = false;
    QStringList unknown;
    void merge(const Css &o)
    {
        if (o.fill.isValid()) fill = o.fill;
        if (o.stroke.isValid()) stroke = o.stroke;
        if (o.width > 0) width = o.width;
        dashed = dashed || o.dashed;
        any = any || o.any;
    }
};

Css readCss(const QString &text)
{
    Css c;
    QStringList parts;
    int depth = 0, start = 0;
    for (int i = 0; i <= text.size(); ++i) {
        if (i == text.size() || (text[i] == QLatin1Char(',') && depth == 0)) {
            parts << text.mid(start, i - start);
            start = i + 1;
            continue;
        }
        if (text[i] == QLatin1Char('(')) ++depth;
        else if (text[i] == QLatin1Char(')')) depth = std::max(0, depth - 1);
    }
    for (QString p : std::as_const(parts)) {
        p = p.trimmed();
        if (p.endsWith(QLatin1Char(';'))) p.chop(1);
        const int colon = int(p.indexOf(QLatin1Char(':')));
        if (colon <= 0) continue;
        const QString k = p.left(colon).trimmed().toLower();
        QString v = p.mid(colon + 1).trimmed();
        v.remove(QLatin1String("!important"));
        v = v.trimmed();
        if (k == QLatin1String("fill")) {
            const QColor col = paintColour(v);
            if (col.isValid()) { c.fill = col; c.any = true; }
        } else if (k == QLatin1String("stroke")) {
            const QColor col = paintColour(v);
            if (col.isValid()) { c.stroke = col; c.any = true; }
        } else if (k == QLatin1String("stroke-width")) {
            v.remove(QLatin1String("px"));
            bool ok = false;
            const double w = v.toDouble(&ok);
            if (ok && std::isfinite(w)) { c.width = std::clamp(w, 0.5, 12.0); c.any = true; }
        } else if (k == QLatin1String("stroke-dasharray")) {
            c.dashed = true;
            c.any = true;
        } else {
            c.unknown << k;
        }
    }
    return c;
}

void applyCss(Item &it, const Css &c)
{
    if (c.fill.isValid()) { it.e.fill = c.fill; it.e.fillKind = Fill::Solid; }
    if (c.stroke.isValid()) it.e.stroke = c.stroke;
    if (c.width > 0) it.e.width = c.width;
    if (c.dashed) it.e.dash = Dash::Dashed;
    if (c.any) it.styled = true;
}

QRectF drawnBounds(const QList<Item> &items)
{
    QRectF b;
    for (const Item &it : items) {
        if (isLinear(it.e.type) && (!it.joinFrom.isEmpty() || !it.joinTo.isEmpty())) continue;
        const QRectF ib = isBoxType(it.e.type) ? it.e.box : QPolygonF(it.e.points).boundingRect();
        b = b.isNull() ? ib : b.united(ib);
    }
    return b;
}

// The title above the drawing: from a `title` line, or else from front matter
void addTitle(Result &r, const Source &s, const QString &title, int line, int from, int to, const Options &o)
{
    QString t = title;
    int ln = line, f = from, e = to;
    if (t.isEmpty() && !s.title.isEmpty()) {
        t = s.title;
        ln = f = e = -1;
        for (int i = 0; i < std::max(0, s.header) && i < s.lines.size(); ++i) {
            const QString &l = s.lines[i];
            const int c = indentOf(l);
            if (QStringView(l).mid(c).startsWith(QLatin1String("title:"))) {
                ln = i + 1;
                f = skipSpaces(l, c + 6);
                e = trimEnd(l, int(l.size()));
                break;
            }
        }
    }
    if (t.isEmpty()) return;
    r.title = t;
    const QRectF b = drawnBounds(r.items);
    const QSizeF ts = textSize(t, kTitle, o);
    Item it = words(QStringLiteral("title"), QPointF(b.isNull() ? 0 : b.left(), (b.isNull() ? 0 : b.top()) - ts.height() - 22), t, o, kTitle);
    if (ln > 0) {
        it.line = ln;
        it.lines << ln;
        if (f >= 0 && e > f) { it.labelFrom = f; it.labelTo = e; }
    }
    r.items.prepend(it);
}

// ============================== Sequence (and ZenUML, drawn the same way) ==============================

struct Person {
    QString id, label;
    QString kind = QStringLiteral("participant");   // actor boundary control entity database collections queue server cloud
    QString stereotype;
    int line = -1, labelFrom = -1, labelTo = -1;
    QList<int> lines;
    int box = -1;
    bool declared = false;
    bool create = false;      // drawn where it's made, part way down
    bool hidden = false;      // ZenUML's starter: calls come from there, nothing is drawn
    bool used = false;
    QColor fill;
};

struct Event {
    enum Type { Message, Note, Open, Else, Close, Activate, Deactivate, Destroy };
    Type type = Message;
    int line = -1;
    int from = -1, to = -1;
    QString text;
    int textFrom = -1, textTo = -1;
    bool dashed = false;
    QString headStart, headEnd;
    bool activate = false, deactivate = false;
    int number = 0;
    QString side;             // notes: left, right, over
    QString kind;             // blocks: loop alt opt par critical break rect try …
    QColor colour;
    int block = -1;
};

struct SeqBox {
    QString title;
    QColor colour;
    int line = -1, titleFrom = -1, titleTo = -1;
};

struct Sequence {
    QList<Person> people;
    QHash<QString, int> byId;
    QList<Event> events;
    QList<SeqBox> boxes;
    QString title;
    int titleLine = -1, titleFrom = -1, titleTo = -1;
    int blocks = 0;
    bool full = false;

    int person(const QString &id, int line)
    {
        const auto it = byId.constFind(id);
        if (it != byId.constEnd()) {
            Person &p = people[*it];
            if (p.lines.isEmpty() || p.lines.last() != line) p.lines << line;
            p.used = true;
            return *it;
        }
        if (people.size() >= kMaxPeople) { full = true; return -1; }
        Person p;
        p.id = id;
        p.label = id;
        p.line = line;
        p.lines << line;
        p.used = true;
        byId.insert(id, int(people.size()));
        people << p;
        return int(people.size()) - 1;
    }
};

bool figureKind(const QString &k)
{
    return k == QLatin1String("actor") || k == QLatin1String("boundary") || k == QLatin1String("control") || k == QLatin1String("entity");
}

QString headLabel(const Person &p)
{
    return p.stereotype.isEmpty() ? p.label : QStringLiteral("«%1»\n%2").arg(p.stereotype, p.label);
}

QSizeF headSize(const Person &p, const Options &o)
{
    if (p.hidden) return {12, 0};
    const QString label = headLabel(p);
    const QSizeF t = textSize(label, kLabel, o, 200);
    if (figureKind(p.kind)) {
        const qreal fig = p.kind == QLatin1String("actor") ? 58 : 42;
        return {std::max<qreal>(64, t.width() + 6), fig + 6 + t.height()};
    }
    if (p.kind == QLatin1String("server")) return {std::max<qreal>(72, t.width() + 6), 56 + 6 + t.height()};
    if (p.kind == QLatin1String("database") || p.kind == QLatin1String("cloud"))
        return {std::max<qreal>(110, (t.width() + 18) / 0.72), std::max<qreal>(80, (t.height() + 10) / 0.66)};
    QSizeF b = fitLabel(label, o, kLabel, QSizeF(110, 48), 200);
    if (p.kind == QLatin1String("collections")) b += QSizeF(8, 8);
    if (p.kind == QLatin1String("queue")) b.rwidth() += 20;
    return b;
}

// A participant's head (at the top, where it's made, or repeated at the bottom)
void drawHead(QList<Item> &out, const Person &p, const QString &key, qreal cx, qreal top, const QSizeF &hs, const Options &o)
{
    if (p.hidden) return;
    const QString label = headLabel(p);
    auto finish = [&](Item &it) {
        it.key = key;
        it.groupKey = key;
        it.line = p.line;
        it.lines = p.lines;
        it.labelFrom = p.labelFrom;
        it.labelTo = p.labelTo;
    };
    auto part = [&](Item it, const QString &name) {
        it.key = key + QLatin1Char('/') + name;
        it.groupKey = key;
        out << it;
    };
    auto filled = [&](Item &it) {
        if (p.fill.isValid()) {
            it.e.fill = p.fill;
            it.e.fillKind = Fill::Solid;
            it.styled = true;
        }
    };
    if (figureKind(p.kind)) {
        const qreal fig = p.kind == QLatin1String("actor") ? 58 : 42;
        if (p.kind == QLatin1String("actor")) {
            Item h = box(Type::Ellipse, QString(), QRectF(cx - 10, top, 20, 20));
            filled(h);
            part(h, QStringLiteral("head"));
            part(line(QString(), {cx, top + 20}, {cx, top + 40}), QStringLiteral("body"));
            part(line(QString(), {cx - 16, top + 28}, {cx + 16, top + 28}), QStringLiteral("arms"));
            part(line(QString(), {cx, top + 40}, {cx - 12, top + 56}), QStringLiteral("leg1"));
            part(line(QString(), {cx, top + 40}, {cx + 12, top + 56}), QStringLiteral("leg2"));
        } else if (p.kind == QLatin1String("boundary")) {
            Item c = box(Type::Ellipse, QString(), QRectF(cx - 12, top + 3, 34, 34));
            filled(c);
            part(c, QStringLiteral("icon"));
            part(line(QString(), {cx - 26, top + 6}, {cx - 26, top + 34}), QStringLiteral("bar"));
            part(line(QString(), {cx - 26, top + 20}, {cx - 12, top + 20}), QStringLiteral("arm"));
        } else if (p.kind == QLatin1String("control")) {
            Item c = box(Type::Ellipse, QString(), QRectF(cx - 17, top + 5, 34, 34));
            filled(c);
            part(c, QStringLiteral("icon"));
            part(line(QString(), {cx + 1, top + 5}, {cx + 9, top - 1}), QStringLiteral("tip1"));
            part(line(QString(), {cx + 1, top + 5}, {cx + 9, top + 11}), QStringLiteral("tip2"));
        } else {
            Item c = box(Type::Ellipse, QString(), QRectF(cx - 17, top, 34, 34));
            filled(c);
            part(c, QStringLiteral("icon"));
            part(line(QString(), {cx - 18, top + 39}, {cx + 18, top + 39}), QStringLiteral("base"));
        }
        const QSizeF t = textSize(label, kLabel, o, 200);
        Item name = words(key, QPointF(cx - t.width() / 2, top + fig + 4), label, o, kLabel);
        finish(name);
        out << name;
        return;
    }
    const QRectF rect(cx - hs.width() / 2, top, hs.width(), hs.height());
    if (p.kind == QLatin1String("server")) {
        Item it = box(Type::Symbol, key, QRectF(cx - 24, top, 48, 56), label);
        it.e.symbol = QStringLiteral("server");
        filled(it);
        finish(it);
        out << it;
        return;
    }
    if (p.kind == QLatin1String("database") || p.kind == QLatin1String("cloud")) {
        Item it = box(Type::Symbol, key, rect, label);
        it.e.symbol = p.kind;
        filled(it);
        finish(it);
        out << it;
        return;
    }
    if (p.kind == QLatin1String("collections")) {
        Item back = box(Type::Rect, QString(), QRectF(rect.left() + 8, rect.top(), rect.width() - 8, rect.height() - 8));
        back.e.fillKind = Fill::Solid;
        back.e.fill = paper();
        filled(back);
        part(back, QStringLiteral("back"));
        Item it = box(Type::Rect, key, QRectF(rect.left(), rect.top() + 8, rect.width() - 8, rect.height() - 8), label);
        it.e.fillKind = Fill::Solid;
        it.e.fill = paper();
        filled(it);
        finish(it);
        out << it;
        return;
    }
    Item it = box(Type::Rect, key, rect, label);
    if (p.kind == QLatin1String("queue")) it.e.round = true;
    filled(it);
    finish(it);
    out << it;
}

void drawSequence(const Sequence &m, const Options &o, Result &r)
{
    QList<int> cols;
    QHash<int, int> colOf;
    for (int i = 0; i < m.people.size(); ++i) {
        if (m.people[i].hidden && !m.people[i].used) continue;
        colOf.insert(i, int(cols.size()));
        cols << i;
    }
    const int n = std::clamp(int(cols.size()), 0, kMaxPeople);
    if (n == 0) return;
    QList<QSizeF> hs;
    for (int c : std::as_const(cols)) hs << headSize(m.people[c], o);

    // ---- columns: far enough apart for the words between them ----
    QList<qreal> gap;
    for (int i = 0; i + 1 < n; ++i) gap << hs[i].width() / 2 + 40 + hs[i + 1].width() / 2;
    struct Need { int a, b; qreal d; };
    QList<Need> needs;
    auto noteSize = [&](const QString &t) { return fitLabel(t, o, kWords, QSizeF(100, 40), 240); };
    for (const Event &e : m.events) {
        if (e.type == Event::Message && colOf.contains(e.from) && colOf.contains(e.to)) {
            const int a = colOf.value(e.from), b = colOf.value(e.to);
            const qreal tw = e.text.isEmpty() ? 0 : textSize(e.text, kWords, o).width();
            const qreal num = e.number != 0 ? 30 : 0;
            if (a == b) {
                if (a + 1 < n) needs << Need{a, a + 1, tw + 60};
            } else {
                needs << Need{std::min(a, b), std::max(a, b), tw + 40 + num};
            }
        } else if (e.type == Event::Note && colOf.contains(e.from)) {
            const int a = colOf.value(e.from);
            const qreal nw = noteSize(e.text).width();
            if (e.side == QLatin1String("right") && a + 1 < n) needs << Need{a, a + 1, nw + 40};
            if (e.side == QLatin1String("left") && a > 0) needs << Need{a - 1, a, nw + 40};
        }
    }
    std::stable_sort(needs.begin(), needs.end(), [](const Need &x, const Need &y) { return x.b - x.a < y.b - y.a; });
    for (const Need &nd : std::as_const(needs)) {
        qreal have = 0;
        for (int k = nd.a; k < nd.b; ++k) have += gap[k];
        if (have >= nd.d) continue;
        const qreal add = (nd.d - have) / (nd.b - nd.a);
        for (int k = nd.a; k < nd.b; ++k) gap[k] += add;
    }
    QList<qreal> x(n, 0);
    for (int i = 1; i < n; ++i) x[i] = x[i - 1] + gap[i - 1];
    qreal headH = 0;
    for (int i = 0; i < n; ++i)
        if (!m.people[cols[i]].create) headH = std::max(headH, hs[i].height());
    if (headH <= 0) headH = 48;

    // ---- top to bottom ----
    QList<Item> lifelines, bars, front;
    QMap<int, QList<Item>> frames;   // by block, in the order they open (outer under inner)
    struct Else { qreal y; QString label; int line, from, to; };
    struct Frame {
        int block = -1;
        QString kind, label;
        int line = -1, labelFrom = -1, labelTo = -1;
        QList<int> lines;
        qreal top = 0, lo = 1e18, hi = -1e18;
        QColor colour;
        QList<Else> elses;
    };
    QList<Frame> open;
    struct Act { qreal y; int line; };
    QList<QList<Act>> active(n);
    QList<qreal> lifeTop(n, 0), lifeEnd(n, 0);
    QList<bool> placed(n, false), destroyed(n, false), dying(n, false);
    qreal y = headH + 30;
    qreal lastLine = y;
    bool afterMessage = false;
    QHash<QString, int> pairCount;
    QHash<int, int> barCount;
    int noteCount = 0, messages = 0, notes = 0;

    auto widen = [&](qreal lo, qreal hi) {
        for (Frame &f : open) {
            f.lo = std::min(f.lo, lo);
            f.hi = std::max(f.hi, hi);
        }
    };
    auto offsetOf = [&](int c) { const qsizetype d = active[c].size(); return d > 0 ? 6.0 + qreal(d - 1) * 5.0 : 0.0; };
    auto placeHead = [&](int c, qreal centreY) {
        const qreal top = centreY - hs[c].height() / 2;
        drawHead(front, m.people[cols[c]], QStringLiteral("n:") + m.people[cols[c]].id, x[c], top, hs[c], o);
        lifeTop[c] = top + hs[c].height();
        placed[c] = true;
        return top;
    };
    // Heads at the top share one baseline
    for (int c = 0; c < n; ++c)
        if (!m.people[cols[c]].create) placeHead(c, headH - hs[c].height() / 2);
    auto closeBar = [&](int c, qreal endY, int endLine) {
        if (active[c].isEmpty()) return;
        const Act a = active[c].takeLast();
        const qreal depth = qreal(active[c].size());
        const qreal y1 = std::max(endY, a.y + 16);
        const Person &p = m.people[cols[c]];
        Item bar = box(Type::Rect, QStringLiteral("n:%1/act%2").arg(p.id).arg(barCount[c]++), QRectF(x[c] - 6 + depth * 5, a.y, 12, y1 - a.y));
        bar.e.fillKind = Fill::Solid;
        bar.e.fill = QColor(0xE2, 0xE8, 0xF0);
        bar.e.width = 1.5;
        if (a.line > 0) {
            bar.line = a.line;
            bar.lines << a.line;
            if (endLine > 0) bar.lines << endLine;
        }
        bars << bar;
        y = std::max(y, y1 + 4);
    };
    auto cross = [&](int c, qreal at) {
        const QString key = QStringLiteral("n:%1/end").arg(m.people[cols[c]].id);
        Item a = line(key, {x[c] - 9, at - 9}, {x[c] + 9, at + 9});
        Item b = line(key + QStringLiteral("/2"), {x[c] - 9, at + 9}, {x[c] + 9, at - 9});
        a.e.width = b.e.width = 2.5;
        a.groupKey = b.groupKey = key;
        front << a << b;
        lifeEnd[c] = at;
        destroyed[c] = true;
        dying[c] = false;
    };
    auto buildFrame = [&](const Frame &f, qreal bottom) {
        QList<Item> out;
        qreal lo = f.lo, hi = f.hi;
        if (lo > hi) {
            lo = x.first() - 50;
            hi = x.last() + 50;
        }
        lo -= 22;
        hi += 22;
        const QString key = QStringLiteral("block:%1").arg(f.block);
        if (f.kind == QLatin1String("rect")) {
            Item it = box(Type::Rect, key, QRectF(lo, f.top, hi - lo, bottom - f.top));
            it.e.fillKind = Fill::Solid;
            it.e.fill = f.colour.isValid() ? f.colour : QColor(0xE2, 0xE8, 0xF0);
            it.e.stroke = it.e.fill.darker(112);
            it.e.width = 1;
            it.styled = f.colour.isValid();
            it.line = f.line;
            it.lines = f.lines;
            it.groupKey = key;
            out << it;
            return out;
        }
        const QSizeF tab = textSize(f.kind, kSmall, o) + QSizeF(28, 10);
        const QSizeF cs = f.label.isEmpty() ? QSizeF() : textSize(f.label, kSmall, o);
        hi = std::max(hi, lo + tab.width() + cs.width() + 34);
        Item frame = box(Type::Rect, key, QRectF(lo, f.top, hi - lo, bottom - f.top));
        frame.e.width = 1.5;
        frame.line = f.line;
        frame.lines = f.lines;
        frame.groupKey = key;
        out << frame;
        Item t = box(Type::Polygon, key + QStringLiteral("/tab"), QRectF(lo, f.top, tab.width(), tab.height()), f.kind, kSmall);
        t.e.points = {QPointF(0, 0), QPointF(1, 0), QPointF(1, 0.62), QPointF(0.86, 1), QPointF(0, 1)};
        t.e.width = 1.5;
        t.e.fillKind = Fill::Solid;
        t.e.fill = paper();
        t.groupKey = key;
        t.line = f.line;
        t.lines = f.lines;
        out << t;
        if (!f.label.isEmpty()) {
            Item c = words(key + QStringLiteral("/label"), QPointF(lo + tab.width() + 10, f.top + (tab.height() - cs.height()) / 2), f.label, o, kSmall);
            c.groupKey = key;
            c.line = f.line;
            c.lines << f.line;
            c.labelFrom = f.labelFrom;
            c.labelTo = f.labelTo;
            out << c;
        }
        for (int j = 0; j < f.elses.size(); ++j) {
            const Else &el = f.elses[j];
            const QString ek = key + QStringLiteral("/else%1").arg(j);
            Item sep = line(ek, {lo, el.y}, {hi, el.y}, Dash::Dashed);
            sep.e.width = 1.4;
            sep.groupKey = key;
            sep.line = el.line;
            sep.lines << el.line;
            out << sep;
            if (!el.label.isEmpty()) {
                Item c = words(ek + QStringLiteral("/label"), QPointF(lo + 12, el.y + 4), el.label, o, kSmall);
                c.groupKey = key;
                c.line = el.line;
                c.lines << el.line;
                c.labelFrom = el.from;
                c.labelTo = el.to;
                out << c;
            }
        }
        return out;
    };
    auto closeFrame = [&]() {
        Frame f = open.takeLast();
        y += 8;
        frames[f.block] = buildFrame(f, y);
        const QRectF fb = drawnBounds(frames[f.block]);
        widen(fb.left(), fb.right());
        y += 14;
        afterMessage = false;
    };

    for (const Event &e : m.events) {
        switch (e.type) {
        case Event::Message: {
            if (!colOf.contains(e.from) || !colOf.contains(e.to)) break;
            const int a = colOf.value(e.from), b = colOf.value(e.to);
            const Person &pa = m.people[e.from], &pb = m.people[e.to];
            const QString pair = pa.id + QLatin1Char('>') + pb.id;
            const QString key = QStringLiteral("e:%1#%2").arg(pair).arg(pairCount[pair]++);
            const QSizeF ts = e.text.isEmpty() ? QSizeF(0, 0) : textSize(e.text, kWords, o);
            const qreal lineY = y + ts.height() + 6;
            const bool self = a == b;
            const int dir = self || x[b] >= x[a] ? 1 : -1;
            qreal x1 = x[a] + dir * offsetOf(a);
            if (e.activate) active[b] << Act{lineY, -1};
            qreal x2 = x[b] - dir * offsetOf(b);
            qreal next = 0;
            if (!placed[b]) {
                const qreal top = placeHead(b, lineY);
                x2 = x[b] - dir * hs[b].width() / 2;
                next = top + hs[b].height() + 16;
            }
            if (!placed[a]) {
                const qreal top = placeHead(a, lineY);
                x1 = x[a] + dir * hs[a].width() / 2;
                next = std::max(next, top + hs[a].height() + 16);
            }
            Item ar;
            QPointF labelAt;
            if (self) {
                ar = line(key, {x1, lineY}, {x1, lineY + 26}, e.dashed ? Dash::Dashed : Dash::Solid);
                ar.e.bend = -34;
                labelAt = QPointF(x1 + 10, lineY - ts.height() - 2);
                y = lineY + 26 + 18;
                widen(x[a] - 12, x1 + std::max<qreal>(44, ts.width() + 14));
            } else {
                ar = line(key, {x1, lineY}, {x2, lineY}, e.dashed ? Dash::Dashed : Dash::Solid);
                labelAt = QPointF((x1 + x2) / 2 - ts.width() / 2, lineY - ts.height() - 2);
                y = lineY + 22;
                widen(std::min(x1, x2) - 10, std::max(x1, x2) + 10);
            }
            y = std::max(y, next);
            if (!e.headEnd.isEmpty() || !e.headStart.isEmpty()) {
                ar.e.type = Type::Arrow;
                ar.e.ends = Ends::End;
                ar.e.headEnd = e.headEnd.isEmpty() ? QStringLiteral("none") : e.headEnd;
                ar.e.headStart = e.headStart.isEmpty() ? QStringLiteral("none") : e.headStart;
            }
            ar.groupKey = key;
            ar.line = e.line;
            ar.lines << e.line;
            ar.labelFrom = e.textFrom;
            ar.labelTo = e.textTo;
            front << ar;
            if (!e.text.isEmpty()) {
                Item lab = words(key + QStringLiteral("/label"), labelAt, e.text, o, kWords);
                lab.groupKey = key;
                lab.line = e.line;
                lab.lines << e.line;
                lab.labelFrom = e.textFrom;
                lab.labelTo = e.textTo;
                front << lab;
            }
            if (e.number != 0) {
                const QString num = QString::number(e.number);
                const qreal w = std::max<qreal>(26, textSize(num, 14, o).width() + 12);
                Item c = box(Type::Ellipse, key + QStringLiteral("/n"), QRectF(x1 - w / 2, lineY - 13, w, 26), num, 14);
                c.e.fillKind = Fill::Solid;
                c.e.fill = paper();
                c.e.width = 1.5;
                c.groupKey = key;
                c.line = e.line;
                c.lines << e.line;
                front << c;
            }
            for (int c : {a, b})
                if (dying[c]) cross(c, lineY);
            if (e.deactivate) closeBar(a, lineY, -1);
            lastLine = lineY;
            afterMessage = true;
            ++messages;
            break;
        }
        case Event::Note: {
            if (!colOf.contains(e.from)) break;
            const int a = colOf.value(e.from), b = colOf.value(e.to, a);
            const QSizeF ns = noteSize(e.text);
            const qreal top = y + 2;
            QRectF rect;
            if (e.side == QLatin1String("right")) rect = QRectF(x[a] + 14 + offsetOf(a), top, ns.width(), ns.height());
            else if (e.side == QLatin1String("left")) rect = QRectF(x[a] - 14 - offsetOf(a) - ns.width(), top, ns.width(), ns.height());
            else {
                const qreal lo = std::min(x[a], x[b]) - (a == b ? 0 : 30), hi = std::max(x[a], x[b]) + (a == b ? 0 : 30);
                const qreal w = std::max(ns.width(), hi - lo);
                rect = QRectF((lo + hi) / 2 - w / 2, top, w, ns.height());
            }
            Item it = box(Type::Rect, QStringLiteral("note:%1").arg(noteCount++), rect, e.text, kWords);
            it.e.fillKind = Fill::Solid;
            it.e.fill = noteFill();
            it.line = e.line;
            it.lines << e.line;
            it.labelFrom = e.textFrom;
            it.labelTo = e.textTo;
            front << it;
            widen(rect.left() - 4, rect.right() + 4);
            y = rect.bottom() + 14;
            afterMessage = false;
            ++notes;
            break;
        }
        case Event::Open: {
            Frame f;
            f.block = e.block;
            f.kind = e.kind;
            f.label = e.text;
            f.line = e.line;
            f.labelFrom = e.textFrom;
            f.labelTo = e.textTo;
            f.lines << e.line;
            f.colour = e.colour;
            f.top = y;
            open << f;
            if (e.kind == QLatin1String("rect")) y += 12;
            else {
                const qreal tabH = textSize(e.kind, kSmall, o).height() + 10;
                y += tabH + 12;
            }
            afterMessage = false;
            break;
        }
        case Event::Else: {
            if (open.isEmpty()) break;
            y += 4;
            open.last().elses << Else{y, e.text, e.line, e.textFrom, e.textTo};
            open.last().lines << e.line;
            y += (e.text.isEmpty() ? 0 : textSize(e.text, kSmall, o).height()) + 12;
            afterMessage = false;
            break;
        }
        case Event::Close: {
            if (open.isEmpty()) break;
            open.last().lines << e.line;
            closeFrame();
            break;
        }
        case Event::Activate: {
            if (!colOf.contains(e.from)) break;
            const int c = colOf.value(e.from);
            active[c] << Act{afterMessage ? lastLine : y - 6, e.line};
            break;
        }
        case Event::Deactivate: {
            if (!colOf.contains(e.from)) break;
            closeBar(colOf.value(e.from), afterMessage ? lastLine : y - 6, e.line);
            break;
        }
        case Event::Destroy: {
            if (!colOf.contains(e.from)) break;
            dying[colOf.value(e.from)] = true;
            break;
        }
        }
    }
    // Made but never sent anything: drawn at the end
    for (int c = 0; c < n; ++c)
        if (!placed[c]) {
            const qreal top = placeHead(c, y + 8 + hs[c].height() / 2);
            y = std::max(y, top + hs[c].height() + 16);
        }
    while (!open.isEmpty()) closeFrame();
    const qreal endY = y + 6;
    for (int c = 0; c < n; ++c) {
        while (!active[c].isEmpty()) closeBar(c, endY - 6, -1);
        if (dying[c]) cross(c, endY - 6);
    }
    const qreal bottomY = std::max(y + 6, endY);
    const bool mirror = messages + notes >= 6 || bottomY - headH > 440;
    qreal footH = 0;
    for (int c = 0; c < n; ++c) {
        const Person &p = m.people[cols[c]];
        if (p.hidden) continue;
        const QString key = QStringLiteral("n:") + p.id;
        const qreal end = destroyed[c] ? lifeEnd[c] : bottomY;
        Item life = line(key + QStringLiteral("/life"), {x[c], lifeTop[c]}, {x[c], end}, Dash::Dashed);
        life.e.stroke = muted();
        life.e.width = 1.4;
        lifelines << life;
        if (mirror && !destroyed[c]) {
            drawHead(front, p, key + QStringLiteral("/foot"), x[c], bottomY, hs[c], o);
            footH = std::max(footH, hs[c].height());
        }
    }
    // ---- box … end around participants ----
    QList<Item> groups;
    for (int bi = 0; bi < m.boxes.size(); ++bi) {
        qreal lo = 1e18, hi = -1e18;
        for (int c = 0; c < n; ++c)
            if (m.people[cols[c]].box == bi) {
                lo = std::min(lo, x[c] - hs[c].width() / 2);
                hi = std::max(hi, x[c] + hs[c].width() / 2);
            }
        if (lo > hi) continue;
        const SeqBox &sb = m.boxes[bi];
        const QSizeF ts = sb.title.isEmpty() ? QSizeF(0, 0) : textSize(sb.title, kSmall, o);
        hi = std::max(hi, lo + ts.width());
        const qreal top = -(ts.height() + 18), bottom = bottomY + (mirror ? footH : 0) + 12;
        const QString key = QStringLiteral("box:%1").arg(bi);
        Item it = box(Type::Rect, key, QRectF(lo - 14, top, hi - lo + 28, bottom - top));
        it.e.width = 1;
        it.e.stroke = muted();
        if (sb.colour.isValid()) {
            it.e.fillKind = Fill::Solid;
            it.e.fill = sb.colour;
            it.styled = true;
        } else {
            it.e.dash = Dash::Dashed;
        }
        it.groupKey = key;
        it.line = sb.line;
        it.lines << sb.line;
        groups << it;
        if (!sb.title.isEmpty()) {
            Item t = words(key + QStringLiteral("/label"), QPointF((lo + hi) / 2 - ts.width() / 2, top + 6), sb.title, o, kSmall);
            t.groupKey = key;
            t.line = sb.line;
            t.lines << sb.line;
            t.labelFrom = sb.titleFrom;
            t.labelTo = sb.titleTo;
            groups << t;
        }
    }
    r.items << groups;
    // Frames under everything; their tabs and words over the lifelines and bars
    QList<Item> frameWords;
    for (auto it = frames.cbegin(); it != frames.cend(); ++it)
        for (const Item &fi : it.value()) {
            if (fi.e.type == Type::Polygon || fi.e.type == Type::Text) frameWords << fi;
            else r.items << fi;
        }
    r.items << lifelines << bars << frameWords << front;
    int people = 0;
    for (int c : std::as_const(cols)) people += m.people[c].hidden ? 0 : 1;
    QStringList parts{counted(people, QObject::tr("person"), QObject::tr("people")), counted(messages, QObject::tr("message"), QObject::tr("messages"))};
    if (notes) parts << counted(notes, QObject::tr("note"), QObject::tr("notes"));
    r.summary = parts.join(QStringLiteral(" · "));
}

// Mermaid's message arrows, longest first
struct SeqArrow {
    QLatin1String tok;
    bool dashed;
    const char *start;
    const char *end;
};
const SeqArrow kSeqArrows[] = {
    {QLatin1String("<<-->>"), true, "triangleFilled", "triangleFilled"},
    {QLatin1String("<<->>"), false, "triangleFilled", "triangleFilled"},
    {QLatin1String("-->>"), true, "", "triangleFilled"},
    {QLatin1String("->>"), false, "", "triangleFilled"},
    {QLatin1String("--x"), true, "", "cross"},
    {QLatin1String("-x"), false, "", "cross"},
    {QLatin1String("--)"), true, "", "arrow"},
    {QLatin1String("-)"), false, "", "arrow"},
    {QLatin1String("-->"), true, "", ""},
    {QLatin1String("->"), false, "", ""},
};

// "type": "database" in a participant's @{ … }
QString jsonValue(const QString &json, const QString &key)
{
    const int k = int(json.indexOf(QLatin1Char('"') + key + QLatin1Char('"')));
    if (k < 0) return {};
    int p = int(json.indexOf(QLatin1Char(':'), k));
    if (p < 0) return {};
    p = skipSpaces(json, p + 1);
    if (p >= json.size()) return {};
    if (json[p] == QLatin1Char('"')) {
        const int e = int(json.indexOf(QLatin1Char('"'), p + 1));
        return e < 0 ? QString() : json.mid(p + 1, e - p - 1);
    }
    int e = p;
    while (e < json.size() && json[e] != QLatin1Char(',') && json[e] != QLatin1Char('}')) ++e;
    return json.mid(p, e - p).trimmed();
}
}

Result readSequence(const Source &s, const Options &o)
{
    Result r;
    Sequence m;
    struct Opened { bool box; int index; int line; int col; QString kind; };
    QList<Opened> stack;
    bool numbering = false;
    qint64 next = 1, step = 1;
    QHash<int, int> activeCount;
    bool capped = false, fullWarned = false;
    auto addEvent = [&](const Event &e) {
        if (m.events.size() >= kMaxEvents) {
            if (!capped) r.diagnostics << warning(e.line, 0, 0, QObject::tr("Only the first %1 messages, notes and blocks are drawn.").arg(kMaxEvents));
            capped = true;
            return false;
        }
        m.events << e;
        return true;
    };
    auto personFor = [&](const QString &id, int ln) {
        const int p = m.person(id, ln);
        if (p < 0 && !fullWarned) {
            r.diagnostics << warning(ln, 0, 0, QObject::tr("Only the first %1 participants are drawn.").arg(kMaxPeople));
            fullWarned = true;
        }
        return p;
    };
    // participant / actor [create]: Name, Name as Label, Name@{ "type": "database" }
    auto declare = [&](const QString &t, int c0, int ln, const QString &word, bool create) {
        const int p = skipSpaces(t, int(word.size()));
        if (p >= t.size()) {
            r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("Name the %1, for example: %1 Alice").arg(word));
            return;
        }
        QString kind = word == QLatin1String("actor") ? QStringLiteral("actor") : QStringLiteral("participant");
        QString id, label;
        int labelFrom = -1, labelTo = -1;
        const int brace = int(t.indexOf(QLatin1String("@{"), p));
        int asFrom = p;
        if (brace >= 0) {
            const int close = int(t.indexOf(QLatin1Char('}'), brace));
            if (close < 0) {
                r.diagnostics << mistake(ln, c0 + brace, int(t.size()) - brace,
                                         QObject::tr("The @{ never ends. Add } after it, for example: participant Db@{ \"type\": \"database\" }"));
                return;
            }
            id = t.mid(p, brace - p).trimmed();
            const QString json = t.mid(brace + 2, close - brace - 2);
            const QString type = jsonValue(json, QStringLiteral("type")).trimmed().toLower();
            static const QStringList known = {QStringLiteral("participant"), QStringLiteral("actor"), QStringLiteral("boundary"), QStringLiteral("control"),
                                              QStringLiteral("entity"), QStringLiteral("database"), QStringLiteral("collections"), QStringLiteral("queue")};
            if (!type.isEmpty()) {
                if (known.contains(type)) kind = type;
                else r.diagnostics << warning(ln, c0 + brace, close - brace + 1, QObject::tr("Skipped: Whiteboard has no “%1” shape; drawn as a box.").arg(type));
            }
            const QString alias = jsonValue(json, QStringLiteral("alias"));
            if (!alias.isEmpty()) label = alias;
            asFrom = close + 1;
        }
        const int as = int(t.indexOf(QLatin1String(" as "), std::max(p, asFrom - 1), Qt::CaseInsensitive));
        if (brace < 0) id = (as >= 0 ? t.mid(p, as - p) : t.mid(p)).trimmed();
        if (as >= 0) {
            labelFrom = skipSpaces(t, as + 4);
            labelTo = int(t.size());
            label = t.mid(labelFrom, labelTo - labelFrom);
        } else if (brace >= 0 && asFrom < t.size() && !t.mid(asFrom).trimmed().isEmpty()) {
            r.diagnostics << warning(ln, c0 + asFrom, int(t.size()) - asFrom, QObject::tr("Skipped: words after the participant that Whiteboard doesn’t know."));
        }
        if (id.isEmpty()) {
            r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("Name the %1, for example: %1 Alice").arg(word));
            return;
        }
        const int pi = personFor(id, ln);
        if (pi < 0) return;
        Person &pp = m.people[pi];
        pp.kind = kind;
        if (!label.isEmpty()) {
            pp.label = cleanLabel(label);
            if (labelFrom >= 0) {
                pp.labelFrom = c0 + labelFrom;
                pp.labelTo = c0 + labelTo;
            }
        }
        if (!pp.declared) pp.line = ln;
        pp.declared = true;
        if (create) pp.create = true;
        if (!stack.isEmpty() && stack.last().box && pp.box < 0) pp.box = stack.last().index;
    };
    auto readMessage = [&](const QString &t, int c0, int ln) -> bool {
        int at = -1;
        const SeqArrow *tk = nullptr;
        for (int i = 0; i < t.size() && !tk; ++i) {
            const QChar ch = t[i];
            if (ch == QLatin1Char(':')) break;
            if (ch != QLatin1Char('-') && ch != QLatin1Char('<')) continue;
            for (const SeqArrow &k : kSeqArrows)
                if (QStringView(t).mid(i).startsWith(k.tok)) {
                    at = i;
                    tk = &k;
                    break;
                }
        }
        if (!tk) return false;
        const int len = int(tk->tok.size());
        const QString from = t.left(at).trimmed();
        int p = skipSpaces(t, at + len);
        bool plus = false, minus = false;
        if (p < t.size() && t[p] == QLatin1Char('+')) { plus = true; ++p; }
        else if (p < t.size() && t[p] == QLatin1Char('-')) { minus = true; ++p; }
        const int colon = int(t.indexOf(QLatin1Char(':'), p));
        const QString to = t.mid(p, (colon < 0 ? int(t.size()) : colon) - p).trimmed();
        if (from.isEmpty()) {
            r.diagnostics << mistake(ln, c0, at + len, QObject::tr("The message has no sender. Write who sends it before the arrow: Alice->>Bob: Hello"));
            return true;
        }
        if (to.isEmpty()) {
            r.diagnostics << mistake(ln, c0 + at, len, QObject::tr("The message has no receiver. Write who gets it after the arrow: Alice->>Bob: Hello"));
            return true;
        }
        Event e;
        e.type = Event::Message;
        e.line = ln;
        e.dashed = tk->dashed;
        e.headStart = QString::fromLatin1(tk->start);
        e.headEnd = QString::fromLatin1(tk->end);
        e.from = personFor(from, ln);
        e.to = personFor(to, ln);
        if (e.from < 0 || e.to < 0) return true;
        if (colon >= 0) {
            int a = skipSpaces(t, colon + 1);
            for (QLatin1String pre : {QLatin1String("nowrap:"), QLatin1String("wrap:")})
                if (QStringView(t).mid(a).startsWith(pre, Qt::CaseInsensitive)) a = skipSpaces(t, a + int(pre.size()));
            e.text = cleanLabel(t.mid(a));
            if (a < t.size()) {
                e.textFrom = c0 + a;
                e.textTo = c0 + int(t.size());
            }
        }
        e.activate = plus;
        if (minus) {
            if (activeCount.value(e.from) > 0) {
                --activeCount[e.from];
                e.deactivate = true;
            } else {
                r.diagnostics << warning(ln, c0 + p - 1, 1, QObject::tr("Skipped: %1 isn’t active here, so - has nothing to end.").arg(from));
            }
        }
        if (plus) ++activeCount[e.to];
        if (numbering) {
            e.number = int(std::clamp<qint64>(next, -999999999, 999999999));
            next = std::clamp<qint64>(next + step, -999999999, 999999999);
        }
        addEvent(e);
        return true;
    };

    for (int i = s.header + 1; i < s.count(); ++i) {
        const Line L = lineAt(s, i);
        const QString &t = L.t;
        if (t.isEmpty()) continue;
        const int c0 = L.col, ln = L.line;
        if (skipAccessibility(s, i, t)) continue;
        const QString w = head(t).toLower();
        if (w == QLatin1String("participant") || w == QLatin1String("actor")) {
            declare(t, c0, ln, w, false);
            continue;
        }
        if (w == QLatin1String("create")) {
            const int p = skipSpaces(t, 6);
            const QString w2 = head(t.mid(p)).toLower();
            if (w2 == QLatin1String("participant") || w2 == QLatin1String("actor")) declare(t.mid(p), c0 + p, ln, w2, true);
            else r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("Write create participant Name (or create actor Name)."));
            continue;
        }
        if (w == QLatin1String("destroy")) {
            const QString name = t.mid(7).trimmed();
            if (name.isEmpty()) {
                r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("Name who goes away, for example: destroy Carl"));
                continue;
            }
            Event e;
            e.type = Event::Destroy;
            e.line = ln;
            e.from = personFor(name, ln);
            if (e.from >= 0) addEvent(e);
            continue;
        }
        if (w == QLatin1String("box")) {
            int p = skipSpaces(t, 3);
            QString rest = t.mid(p);
            QColor colour;
            if (rest.startsWith(QLatin1String("rgb"), Qt::CaseInsensitive)) {
                const int close = int(rest.indexOf(QLatin1Char(')')));
                if (close > 0) {
                    colour = paintColour(rest.left(close + 1));
                    p = skipSpaces(t, p + close + 1);
                }
            } else {
                bool transparent = false;
                const QString first = head(rest);
                const QColor c = paintColour(first, &transparent);
                if (c.isValid() || transparent) {
                    colour = c;
                    p = skipSpaces(t, p + int(first.size()));
                }
            }
            SeqBox b;
            b.title = cleanLabel(t.mid(p));
            b.colour = colour;
            b.line = ln;
            if (p < t.size()) {
                b.titleFrom = c0 + p;
                b.titleTo = c0 + int(t.size());
            }
            if (m.boxes.size() < 200) m.boxes << b;
            stack << Opened{true, int(m.boxes.size()) - 1, ln, c0, QStringLiteral("box")};
            continue;
        }
        if (w == QLatin1String("end")) {
            if (stack.isEmpty()) {
                r.diagnostics << mistake(ln, c0, 3, QObject::tr("This end has nothing to close. Remove it, or start a block above it (loop, alt, opt, par, critical, break, rect or box)."));
                continue;
            }
            const Opened op = stack.takeLast();
            if (!op.box && op.index >= 0) {
                Event e;
                e.type = Event::Close;
                e.line = ln;
                e.block = op.index;
                addEvent(e);
            }
            continue;
        }
        static const QStringList blockWords = {QStringLiteral("loop"), QStringLiteral("alt"), QStringLiteral("opt"), QStringLiteral("par"),
                                               QStringLiteral("par_over"), QStringLiteral("critical"), QStringLiteral("break"), QStringLiteral("rect")};
        if (blockWords.contains(w)) {
            const QString kind = w == QLatin1String("par_over") ? QStringLiteral("par") : w;
            if (stack.size() >= kMaxDepth) {
                r.diagnostics << warning(ln, c0, int(w.size()), QObject::tr("Skipped: more than %1 blocks inside each other.").arg(kMaxDepth));
                stack << Opened{false, -1, ln, c0, kind};
                continue;
            }
            Event e;
            e.type = Event::Open;
            e.kind = kind;
            e.line = ln;
            e.block = m.blocks++;
            const int p = skipSpaces(t, int(w.size()));
            if (kind == QLatin1String("rect")) {
                const QString c = t.mid(p).trimmed();
                e.colour = paintColour(c);
                if (!e.colour.isValid())
                    r.diagnostics << warning(ln, c0 + p, int(t.size()) - p,
                                             c.isEmpty() ? QObject::tr("Skipped: rect needs a colour, for example rect rgb(191, 219, 254); drawn grey.")
                                                         : QObject::tr("Skipped: “%1” isn’t a colour; drawn grey.").arg(c));
            } else if (p < t.size()) {
                e.text = cleanLabel(t.mid(p));
                e.textFrom = c0 + p;
                e.textTo = c0 + int(t.size());
            }
            const bool added = addEvent(e);
            stack << Opened{false, added ? e.block : -1, ln, c0, kind};
            continue;
        }
        if (w == QLatin1String("else") || w == QLatin1String("and") || w == QLatin1String("option")) {
            const QString want = w == QLatin1String("else") ? QStringLiteral("alt") : w == QLatin1String("and") ? QStringLiteral("par") : QStringLiteral("critical");
            if (stack.isEmpty() || stack.last().box || stack.last().kind != want) {
                r.diagnostics << mistake(ln, c0, int(w.size()), QObject::tr("%1 only goes between %2 and end. Start the block with %2 above it.").arg(w, want));
                continue;
            }
            if (stack.last().index < 0) continue;
            Event e;
            e.type = Event::Else;
            e.line = ln;
            e.block = stack.last().index;
            const int p = skipSpaces(t, int(w.size()));
            if (p < t.size()) {
                e.text = cleanLabel(t.mid(p));
                e.textFrom = c0 + p;
                e.textTo = c0 + int(t.size());
            }
            addEvent(e);
            continue;
        }
        if (w == QLatin1String("note")) {
            int p = skipSpaces(t, 4);
            QString w2 = head(t.mid(p)).toLower();
            if (w2.endsWith(QLatin1Char(':'))) w2.chop(1);
            QString side;
            if (w2 == QLatin1String("left") || w2 == QLatin1String("right")) {
                side = w2;
                p = skipSpaces(t, p + int(w2.size()));
                if (head(t.mid(p)).toLower() != QLatin1String("of")) {
                    r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("Write Note %1 of Name: words").arg(w2));
                    continue;
                }
                p = skipSpaces(t, p + 2);
            } else if (w2 == QLatin1String("over")) {
                side = QStringLiteral("over");
                p = skipSpaces(t, p + 4);
            } else {
                r.diagnostics << mistake(ln, c0 + p, std::max<int>(1, int(w2.size())), QObject::tr("Say where the note goes: Note right of Alice: words (or left of, or over)."));
                continue;
            }
            const int colon = int(t.indexOf(QLatin1Char(':'), p));
            if (colon < 0) {
                r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("The note has no words. Add a colon and the words: Note right of Alice: Hello"));
                continue;
            }
            const QStringList names = t.mid(p, colon - p).split(QLatin1Char(','));
            const QString first = names.value(0).trimmed(), second = names.value(1).trimmed();
            if (first.isEmpty()) {
                r.diagnostics << mistake(ln, c0 + p, 1, QObject::tr("Name who the note is about: Note over Alice: words"));
                continue;
            }
            Event e;
            e.type = Event::Note;
            e.line = ln;
            e.side = side;
            e.from = personFor(first, ln);
            e.to = second.isEmpty() ? e.from : personFor(second, ln);
            if (e.from < 0 || e.to < 0) continue;
            const int a = skipSpaces(t, colon + 1);
            e.text = cleanLabel(t.mid(a));
            if (a < t.size()) {
                e.textFrom = c0 + a;
                e.textTo = c0 + int(t.size());
            }
            addEvent(e);
            continue;
        }
        if (w == QLatin1String("activate") || w == QLatin1String("deactivate")) {
            const QString name = t.mid(w.size()).trimmed();
            if (name.isEmpty()) {
                r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("Name who to %1, for example: %1 Alice").arg(w));
                continue;
            }
            const int p = personFor(name, ln);
            if (p < 0) continue;
            Event e;
            e.line = ln;
            e.from = p;
            if (w == QLatin1String("activate")) {
                ++activeCount[p];
                e.type = Event::Activate;
            } else {
                if (activeCount.value(p) <= 0) {
                    r.diagnostics << warning(ln, c0, int(t.size()), QObject::tr("Skipped: %1 isn’t active here. Activate it first (activate %1).").arg(name));
                    continue;
                }
                --activeCount[p];
                e.type = Event::Deactivate;
            }
            addEvent(e);
            continue;
        }
        if (w == QLatin1String("autonumber")) {
            const QStringList parts = t.mid(10).split(QLatin1Char(' '), Qt::SkipEmptyParts);
            if (!parts.isEmpty() && parts[0].compare(QLatin1String("off"), Qt::CaseInsensitive) == 0) {
                numbering = false;
                continue;
            }
            numbering = true;
            bool ok = true;
            if (!parts.isEmpty()) {
                const qint64 v = parts[0].toLongLong(&ok);
                if (ok) next = std::clamp<qint64>(v, -999999999, 999999999);
            }
            if (ok && parts.size() >= 2) {
                const qint64 v = parts[1].toLongLong(&ok);
                if (ok) step = std::clamp<qint64>(v, -100000, 100000);
            }
            if (!ok) r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("autonumber takes whole numbers: autonumber 10 5 (start at 10, count by 5)."));
            continue;
        }
        if (t.startsWith(QLatin1String("title"), Qt::CaseInsensitive) && (t.size() == 5 || t[5].isSpace() || t[5] == QLatin1Char(':'))) {
            int p = 5;
            if (p < t.size() && t[p] == QLatin1Char(':')) ++p;
            p = skipSpaces(t, p);
            m.title = cleanLabel(t.mid(p));
            m.titleLine = ln;
            m.titleFrom = c0 + p;
            m.titleTo = c0 + int(t.size());
            continue;
        }
        if (w == QLatin1String("links") || w == QLatin1String("link") || w == QLatin1String("properties") || w == QLatin1String("details")
            || w == QLatin1String("click") || w == QLatin1String("href") || w == QLatin1String("call")) {
            r.diagnostics << warning(ln, c0, int(t.size()), linksSkipped());
            continue;
        }
        if (!readMessage(t, c0, ln))
            r.diagnostics << warning(ln, c0, int(t.size()), QObject::tr("Skipped: Whiteboard doesn’t know this line. A message looks like Alice->>Bob: Hello"));
    }
    for (const Opened &op : std::as_const(stack))
        r.diagnostics << mistake(op.line, op.col, int(op.kind.size()), QObject::tr("This %1 is never closed. Add end after its last line.").arg(op.kind));
    drawSequence(m, o, r);
    addTitle(r, s, m.title, m.titleLine, m.titleFrom, m.titleTo, o);
    capDiagnostics(r);
    return r;
}

QString templateSequence()
{
    return QStringLiteral(
        "sequenceDiagram\n"
        "    title Screenshot to Whiteboard\n"
        "    autonumber\n"
        "    actor Sam\n"
        "    participant S as Screenshot\n"
        "    participant W as Whiteboard\n"
        "    participant Boards@{ \"type\": \"database\" }\n"
        "    Sam->>+S: Print Screen\n"
        "    S-->>Sam: Thumbnail\n"
        "    Sam->>S: Send to Whiteboard\n"
        "    S->>+W: AddPicture(path)\n"
        "    W->>Boards: Save board\n"
        "    alt Board is open\n"
        "        W-->>Sam: Picture on the board\n"
        "    else Closed\n"
        "        W-)Sam: Notification\n"
        "    end\n"
        "    deactivate W\n"
        "    S-->>-Sam: Done\n"
        "    Note over S,W: Kept on this computer, never uploaded\n");
}

// ============================== ZenUML ==============================

namespace
{
struct ZTok {
    int kind = 0;      // 0 statement, 1 {, 2 }
    QString t;
    int line = 0, col = 0;
};

// What a ZenUML @Annotation draws as
QString zenKind(const QString &a)
{
    static const QSet<QString> db = {"database", "db", "dynamodb", "rds", "s3", "elasticache", "aurora", "redshift", "simpledb",
                                     "documentdb", "cosmosdb", "azuresql", "bigtable", "cloudsql", "firestore", "storage", "efs", "glacier"};
    static const QSet<QString> queue = {"queue", "sqs", "sns", "kinesis", "eventbridge", "eventhub", "servicebus", "pubsub", "kafka", "mq"};
    static const QSet<QString> server = {"ec2", "ecs", "eks", "lambda", "fargate", "azurefunction", "cloudfunction", "server", "beanstalk",
                                         "elasticbeanstalk", "appengine", "computeengine", "vm", "batch"};
    static const QSet<QString> cloud = {"cloud", "cloudfront", "cloudwatch", "iam", "apigateway", "cognito", "route53", "elb", "alb", "cdn"};
    if (a == QLatin1String("actor") || a == QLatin1String("boundary") || a == QLatin1String("control") || a == QLatin1String("entity")
        || a == QLatin1String("collections") || a == QLatin1String("participant"))
        return a;
    if (db.contains(a)) return QStringLiteral("database");
    if (queue.contains(a)) return QStringLiteral("queue");
    if (server.contains(a)) return QStringLiteral("server");
    if (cloud.contains(a)) return QStringLiteral("cloud");
    return {};
}

// The leading word (letters, digits and _), lower case
QString leadWord(const QString &t)
{
    int i = 0;
    while (i < t.size() && (t[i].isLetterOrNumber() || t[i] == QLatin1Char('_'))) ++i;
    return t.left(i).toLower();
}

// First top-level occurrence (outside quotes and brackets) of a character, or -1
int topLevel(const QString &t, QChar ch, int from = 0)
{
    bool q = false;
    int depth = 0;
    for (int i = std::max(0, from); i < t.size(); ++i) {
        const QChar c = t[i];
        if (c == QLatin1Char('"')) { q = !q; continue; }
        if (q) continue;
        if (c == QLatin1Char('(') || c == QLatin1Char('[')) { ++depth; continue; }
        if (c == QLatin1Char(')') || c == QLatin1Char(']')) { depth = std::max(0, depth - 1); continue; }
        if (depth == 0 && c == ch) return i;
    }
    return -1;
}

int topLevelArrow(const QString &t)
{
    bool q = false;
    int depth = 0;
    for (int i = 0; i + 1 < t.size(); ++i) {
        const QChar c = t[i];
        if (c == QLatin1Char('"')) { q = !q; continue; }
        if (q) continue;
        if (c == QLatin1Char('(')) ++depth;
        else if (c == QLatin1Char(')')) depth = std::max(0, depth - 1);
        else if (depth == 0 && c == QLatin1Char('-') && t[i + 1] == QLatin1Char('>')) return i;
        else if (depth == 0 && c == QLatin1Char(':')) return -1;
    }
    return -1;
}

QString unquote(const QString &s)
{
    const QString t = s.trimmed();
    if (t.size() >= 2 && t.startsWith(QLatin1Char('"')) && t.endsWith(QLatin1Char('"'))) return t.mid(1, t.size() - 2);
    return t;
}

struct ZenReader {
    const Options &o;
    Sequence &m;
    QList<Diagnostic> &diags;
    const QList<ZTok> &toks;
    int pos = 0;
    int starter = 0;          // who top-level calls come from (0: the hidden starter)
    bool returnNext = false;
    int group = -1;
    bool capped = false;

    bool add(const Event &e)
    {
        if (m.events.size() >= kMaxEvents) {
            if (!capped) diags << warning(e.line, 0, 0, QObject::tr("Only the first %1 messages and blocks are drawn.").arg(kMaxEvents));
            capped = true;
            return false;
        }
        m.events << e;
        return true;
    }
    int person(const QString &name, int ln)
    {
        const int p = m.person(name, ln);
        if (p < 0 && !capped) {
            diags << warning(ln, 0, 0, QObject::tr("Only the first %1 participants are drawn.").arg(kMaxPeople));
            capped = true;
        }
        if (p >= 0 && group >= 0 && m.people[p].box < 0) m.people[p].box = group;
        return p;
    }
    void use(int p)
    {
        if (p >= 0 && p < m.people.size()) m.people[p].used = true;
    }

    // [<<stereotype>>] Name [as Label] [#colour]: false when it isn't one
    bool declare(const QString &textIn, int col, int ln, const QString &kind, const QString &annotation)
    {
        QString t = textIn;
        int c = col;
        const int lead = indentOf(t);
        t = t.mid(lead);
        c += lead;
        QString stereo;
        if (t.startsWith(QLatin1String("<<"))) {
            const int e = int(t.indexOf(QLatin1String(">>")));
            if (e < 0) return false;
            stereo = t.mid(2, e - 2).trimmed();
            const int p = skipSpaces(t, e + 2);
            t = t.mid(p);
            c += p;
        }
        QColor colour;
        const int hash = int(t.lastIndexOf(QLatin1Char('#')));
        if (hash > 0 && t[hash - 1].isSpace() && !t.mid(hash).contains(QLatin1Char(' '))) {
            colour = colourFrom(t.mid(hash));
            t = t.left(hash);
        }
        t = t.trimmed();
        QString name = t, label;
        int labelFrom = -1, labelTo = -1;
        const int as = int(t.indexOf(QLatin1String(" as ")));
        if (as > 0) {
            name = t.left(as).trimmed();
            labelFrom = skipSpaces(t, as + 4);
            labelTo = int(t.size());
            label = unquote(t.mid(labelFrom));
        }
        const bool quoted = name.startsWith(QLatin1Char('"'));
        name = unquote(name);
        if (name.isEmpty()) return false;
        if (!quoted)
            for (const QChar ch : name)
                if (!(ch.isLetterOrNumber() || ch == QLatin1Char('_') || ch == QLatin1Char('-') || ch == QLatin1Char('.'))) return false;
        const int p = person(name, ln);
        if (p < 0) return true;
        Person &pp = m.people[p];
        if (!kind.isEmpty()) pp.kind = kind;
        if (!stereo.isEmpty()) pp.stereotype = stereo;
        else if (kind.isEmpty() && !annotation.isEmpty()) pp.stereotype = annotation;
        if (colour.isValid()) pp.fill = colour;
        if (!label.isEmpty()) {
            pp.label = cleanLabel(label);
            pp.labelFrom = c + labelFrom;
            pp.labelTo = c + labelTo;
        }
        if (!pp.declared) pp.line = ln;
        pp.declared = true;
        return true;
    }

    // { … } whose { is at pos: read it
    bool takeBlock(int who, int caller, int depth, bool *returned)
    {
        if (pos >= toks.size() || toks[pos].kind != 1) return false;
        const ZTok open = toks[pos++];
        if (depth >= kMaxDepth) {
            diags << warning(open.line, open.col, 1, QObject::tr("Skipped: more than %1 blocks inside each other.").arg(kMaxDepth));
            int d = 1;
            while (pos < toks.size() && d > 0) {
                if (toks[pos].kind == 1) ++d;
                else if (toks[pos].kind == 2) --d;
                ++pos;
            }
            return true;
        }
        block(who, caller, depth + 1, returned);
        if (pos < toks.size() && toks[pos].kind == 2) ++pos;
        else diags << mistake(open.line, open.col, 1, QObject::tr("This { is never closed. Add } after its last line."));
        return true;
    }

    void block(int who, int caller, int depth, bool *returned)
    {
        while (pos < toks.size()) {
            const ZTok &tk = toks[pos];
            if (tk.kind == 2) {
                if (depth > 0) return;
                diags << mistake(tk.line, tk.col, 1, QObject::tr("This } has no { to close. Remove it."));
                ++pos;
                continue;
            }
            if (tk.kind == 1) {
                takeBlock(who, caller, depth, returned);
                continue;
            }
            ++pos;
            statement(tk, who, caller, depth, returned);
        }
    }

    void message(int from, int to, const QString &text, int ln, int tf, int tt, bool dashed, const QString &headEnd)
    {
        Event e;
        e.type = Event::Message;
        e.line = ln;
        e.from = from;
        e.to = to;
        e.text = text;
        e.textFrom = text.isEmpty() ? -1 : tf;
        e.textTo = text.isEmpty() ? -1 : tt;
        e.dashed = dashed;
        e.headEnd = headEnd;
        use(from);
        use(to);
        add(e);
    }

    void syncCall(int from, const QString &target, const QString &method, int ln, int mf, int mt, const QString &assignee, int af, int at,
                  int depth)
    {
        const int to = person(target, ln);
        if (to < 0) {
            takeBlock(from, -1, depth, nullptr);
            return;
        }
        Event e;
        e.type = Event::Message;
        e.line = ln;
        e.from = from;
        e.to = to;
        e.text = method;
        e.textFrom = mf;
        e.textTo = mt;
        e.headEnd = QStringLiteral("triangleFilled");
        e.activate = true;
        use(from);
        use(to);
        const bool added = add(e);
        bool returned = false;
        takeBlock(to, from, depth, &returned);
        if (!assignee.isEmpty() && !returned) message(to, from, assignee, ln, af, at, true, QStringLiteral("arrow"));
        if (added) {
            Event d;
            d.type = Event::Deactivate;
            d.line = -1;
            d.from = to;
            add(d);
        }
    }

    void statement(const ZTok &tk, int whoIn, int caller, int depth, bool *returned)
    {
        // Top-level calls come from the starter (@Starter, or the hidden one at the left)
        const int who = depth == 0 ? starter : whoIn;
        const QString &t = tk.t;
        const int ln = tk.line, c0 = tk.col;
        // Brackets must close
        {
            int d = 0, first = -1;
            bool q = false;
            for (int i = 0; i < t.size(); ++i) {
                if (t[i] == QLatin1Char('"')) q = !q;
                if (q) continue;
                if (t[i] == QLatin1Char('(')) {
                    if (d == 0) first = i;
                    ++d;
                } else if (t[i] == QLatin1Char(')')) {
                    if (d == 0) {
                        diags << mistake(ln, c0 + i, 1, QObject::tr("This ) has no ( before it. Remove it, or add ( where the brackets start."));
                        takeBlock(who, caller, depth, returned);
                        return;
                    }
                    --d;
                }
            }
            if (d > 0) {
                diags << mistake(ln, c0 + first, int(t.size()) - first, QObject::tr("This ( never closes. Add ) after it."));
                takeBlock(who, caller, depth, returned);
                return;
            }
        }
        const QString lw = leadWord(t);
        if (lw == QLatin1String("title") && (t.size() == 5 || t[5].isSpace())) {
            const int p = skipSpaces(t, 5);
            m.title = cleanLabel(t.mid(p));
            m.titleLine = ln;
            m.titleFrom = c0 + p;
            m.titleTo = c0 + int(t.size());
            return;
        }
        if (t.startsWith(QLatin1Char('@'))) {
            int e = 1;
            while (e < t.size() && (t[e].isLetterOrNumber() || t[e] == QLatin1Char('_'))) ++e;
            const QString ann = t.mid(1, e - 1), al = ann.toLower();
            if (al == QLatin1String("starter")) {
                const int a = int(t.indexOf(QLatin1Char('('), e)), b = int(t.lastIndexOf(QLatin1Char(')')));
                const QString name = a >= 0 && b > a ? unquote(t.mid(a + 1, b - a - 1)) : QString();
                if (name.isEmpty()) {
                    diags << mistake(ln, c0, int(t.size()), QObject::tr("Name who starts, for example: @Starter(Alice)"));
                    return;
                }
                const int p = person(name, ln);
                if (p >= 0) starter = p;
                return;
            }
            if (al == QLatin1String("return") || al == QLatin1String("reply")) {
                returnNext = true;
                const int p = skipSpaces(t, e);
                if (p < t.size()) statement(ZTok{0, t.mid(p), ln, c0 + p}, who, caller, depth, returned);
                return;
            }
            if (ann.isEmpty() || !declare(t.mid(e), c0 + e, ln, zenKind(al), ann))
                diags << warning(ln, c0, int(t.size()), QObject::tr("Skipped: Whiteboard doesn’t know this line. A participant looks like @Actor Alice"));
            return;
        }
        if (lw == QLatin1String("group")) {
            SeqBox b;
            const int p = skipSpaces(t, 5);
            b.title = cleanLabel(unquote(t.mid(p)));
            b.line = ln;
            if (p < t.size()) {
                b.titleFrom = c0 + p;
                b.titleTo = c0 + int(t.size());
            }
            const int saved = group;
            if (m.boxes.size() < 200) {
                m.boxes << b;
                group = int(m.boxes.size()) - 1;
            }
            if (!takeBlock(who, caller, depth, returned))
                diags << mistake(ln, c0, 5, QObject::tr("A group needs its participants in braces: group Apps { Whiteboard Screenshot }"));
            group = saved;
            return;
        }
        static const QHash<QString, QString> fragments = {
            {"if", "alt"}, {"while", "loop"}, {"for", "loop"}, {"foreach", "loop"}, {"loop", "loop"}, {"opt", "opt"},
            {"par", "par"}, {"try", "try"}, {"critical", "critical"}, {"section", "section"}, {"frame", "section"}, {"break", "break"}};
        if (fragments.contains(lw) && (t.size() == lw.size() || !(t[lw.size()].isLetterOrNumber() || t[lw.size()] == QLatin1Char('_') || t[lw.size()] == QLatin1Char('.')))) {
            Event open;
            open.type = Event::Open;
            open.kind = fragments.value(lw);
            open.line = ln;
            open.block = m.blocks++;
            const int pa = int(t.indexOf(QLatin1Char('('), int(lw.size()))), pb = int(t.lastIndexOf(QLatin1Char(')')));
            if (pa >= 0 && pb > pa) {
                const int a = skipSpaces(t, pa + 1), b = trimEnd(t, pb);
                if (b > a) {
                    open.text = cleanLabel(t.mid(a, b - a));
                    open.textFrom = c0 + a;
                    open.textTo = c0 + b;
                }
            } else {
                const int a = skipSpaces(t, int(lw.size()));
                if (a < t.size()) {
                    open.text = cleanLabel(t.mid(a));
                    open.textFrom = c0 + a;
                    open.textTo = c0 + int(t.size());
                }
            }
            const bool added = add(open);
            if (!takeBlock(who, caller, depth, returned))
                diags << mistake(ln, c0, int(lw.size()), QObject::tr("%1 needs its lines in braces: %1(…) { … }").arg(lw));
            int lastLine = ln;
            if (lw == QLatin1String("if") || lw == QLatin1String("try")) {
                while (pos < toks.size() && toks[pos].kind == 0) {
                    const ZTok &nt = toks[pos];
                    const QString nw = leadWord(nt.t);
                    const bool fits = lw == QLatin1String("if") ? nw == QLatin1String("else") : (nw == QLatin1String("catch") || nw == QLatin1String("finally"));
                    if (!fits) break;
                    ++pos;
                    Event el;
                    el.type = Event::Else;
                    el.line = nt.line;
                    el.block = open.block;
                    const int qa = int(nt.t.indexOf(QLatin1Char('('))), qb = int(nt.t.lastIndexOf(QLatin1Char(')')));
                    if (nw == QLatin1String("else") && qa >= 0 && qb > qa) {
                        const int a = skipSpaces(nt.t, qa + 1), b = trimEnd(nt.t, qb);
                        el.text = cleanLabel(nt.t.mid(a, b - a));
                        el.textFrom = nt.col + a;
                        el.textTo = nt.col + b;
                    } else {
                        el.text = nt.t.simplified();
                    }
                    if (added) add(el);
                    if (!takeBlock(who, caller, depth, returned))
                        diags << mistake(nt.line, nt.col, int(nw.size()), QObject::tr("%1 needs its lines in braces: %1 { … }").arg(nw));
                    lastLine = nt.line;
                }
            }
            if (added) {
                Event close;
                close.type = Event::Close;
                close.line = pos > 0 ? toks[pos - 1].line : lastLine;
                close.block = open.block;
                add(close);
            }
            return;
        }
        if (lw == QLatin1String("else") || lw == QLatin1String("catch") || lw == QLatin1String("finally")) {
            diags << mistake(ln, c0, int(lw.size()),
                             lw == QLatin1String("else") ? QObject::tr("else only follows an if: if(ok) { … } else { … }")
                                                         : QObject::tr("%1 only follows a try: try { … } %1 { … }").arg(lw));
            takeBlock(who, caller, depth, returned);
            return;
        }
        if (lw == QLatin1String("return") && (t.size() == 6 || t[6].isSpace())) {
            if (caller < 0) {
                diags << warning(ln, c0, int(t.size()), QObject::tr("Skipped: return outside a call has nobody to return to."));
                return;
            }
            const int a = skipSpaces(t, 6);
            message(who, caller, t.mid(a).trimmed(), ln, c0 + a, c0 + int(t.size()), true, QStringLiteral("arrow"));
            if (returned) *returned = true;
            return;
        }
        // x = …, Type x = …
        QString assignee, rest = t;
        int af = -1, at = -1, restCol = c0;
        {
            bool q = false;
            int d = 0;
            for (int i = 0; i < t.size(); ++i) {
                const QChar ch = t[i];
                if (ch == QLatin1Char('"')) q = !q;
                if (q) continue;
                if (ch == QLatin1Char('(')) ++d;
                else if (ch == QLatin1Char(')')) d = std::max(0, d - 1);
                if (d > 0) continue;
                if (ch == QLatin1Char('.') || ch == QLatin1Char(':') || (ch == QLatin1Char('-') && i + 1 < t.size() && t[i + 1] == QLatin1Char('>'))) break;
                if (ch != QLatin1Char('=')) continue;
                const QChar prev = i > 0 ? t[i - 1] : QLatin1Char(' '), nxt = i + 1 < t.size() ? t[i + 1] : QLatin1Char(' ');
                if (nxt == QLatin1Char('=') || nxt == QLatin1Char('>') || prev == QLatin1Char('=') || prev == QLatin1Char('!') || prev == QLatin1Char('<')
                    || prev == QLatin1Char('>'))
                    break;
                if (i > 0) {
                    af = c0;
                    at = c0 + trimEnd(t, i);
                    assignee = t.left(i).trimmed();
                    const int p = skipSpaces(t, i + 1);
                    rest = t.mid(p);
                    restCol = c0 + p;
                }
                break;
            }
        }
        if (rest.isEmpty()) {
            diags << mistake(ln, c0, int(t.size()), QObject::tr("Nothing after =. Write what gives the value: %1 = Store.load()").arg(assignee));
            return;
        }
        const int from = who;
        if (rest.startsWith(QLatin1String("new "))) {
            const QString what = rest.mid(4).trimmed();
            const int paren = int(what.indexOf(QLatin1Char('(')));
            const QString name = unquote(paren >= 0 ? what.left(paren) : what);
            if (name.isEmpty()) {
                diags << mistake(ln, c0, int(t.size()), QObject::tr("Name what is made, for example: new Order()"));
                return;
            }
            const bool existed = m.byId.contains(name);
            const int p = person(name, ln);
            if (p < 0) return;
            if (!existed) m.people[p].create = true;
            message(from, p, QStringLiteral("«create»"), ln, -1, -1, false, QStringLiteral("triangleFilled"));
            takeBlock(p, from, depth, nullptr);
            return;
        }
        const int arrow = topLevelArrow(rest);
        if (arrow > 0) {
            const QString src = unquote(rest.left(arrow));
            const QString after = rest.mid(arrow + 2);
            const int afterCol = restCol + arrow + 2;
            const int colon = findOutside(after, QLatin1Char(':'));
            const int dot = topLevel(after, QLatin1Char('.'));
            if (src.isEmpty()) {
                diags << mistake(ln, restCol, arrow + 2, QObject::tr("The message has no sender. Write who sends it: Alice->Bob: Hello"));
                return;
            }
            if (colon >= 0 && (dot < 0 || colon < dot)) {
                const QString dst = unquote(after.left(colon));
                if (dst.isEmpty()) {
                    diags << mistake(ln, restCol + arrow, 2, QObject::tr("The message has no receiver. Write who gets it: Alice->Bob: Hello"));
                    return;
                }
                const int a = person(src, ln), b = person(dst, ln);
                if (a < 0 || b < 0) return;
                const int tf = skipSpaces(after, colon + 1);
                message(a, b, cleanLabel(after.mid(tf)), ln, afterCol + tf, afterCol + int(after.size()), returnNext, QStringLiteral("arrow"));
                returnNext = false;
                takeBlock(b, a, depth, nullptr);
                return;
            }
            if (dot > 0) {
                const int a = person(src, ln);
                if (a < 0) return;
                syncCall(a, unquote(after.left(dot)), after.mid(dot + 1).trimmed(), ln, afterCol + dot + 1, afterCol + int(after.size()), assignee, af, at,
                         depth);
                return;
            }
            diags << mistake(ln, restCol + arrow, 2, QObject::tr("Say what is sent: Alice->Bob: Hello, or Alice->Bob.method()"));
            return;
        }
        const int dot = topLevel(rest, QLatin1Char('.'));
        if (dot > 0) {
            if (from == 0) use(0);
            syncCall(from, unquote(rest.left(dot)), rest.mid(dot + 1).trimmed(), ln, restCol + dot + 1, restCol + int(rest.size()), assignee, af, at,
                     depth);
            return;
        }
        const int paren = int(rest.indexOf(QLatin1Char('(')));
        if (paren > 0) {
            // A call on itself
            bool name = true;
            for (int i = 0; i < paren; ++i) name = name && (rest[i].isLetterOrNumber() || rest[i] == QLatin1Char('_'));
            if (name) {
                syncCall(from, m.people[from].id, rest, ln, restCol, restCol + int(rest.size()), assignee, af, at, depth);
                return;
            }
        }
        if (assignee.isEmpty() && declare(rest, restCol, ln, QString(), QString())) return;
        diags << warning(ln, c0, int(t.size()), QObject::tr("Skipped: Whiteboard doesn’t know this line. A call looks like Store.save(board); a message like A->B: words"));
        takeBlock(who, caller, depth, returned);
    }
};
}

Result readZenUML(const Source &s, const Options &o)
{
    Result r;
    Sequence m;
    {
        Person st;
        st.id = QStringLiteral("_starter");
        st.hidden = true;
        st.declared = true;
        m.byId.insert(st.id, 0);
        m.people << st;
    }
    QList<ZTok> toks;
    for (int i = s.header + 1; i < s.count() && toks.size() < 40000; ++i) {
        const QString &L = s.code[i];
        bool q = false;
        int paren = 0, start = 0, k = 0;
        auto flush = [&](int end) {
            int a = start, b = end;
            while (a < b && L[a].isSpace()) ++a;
            while (b > a && L[b - 1].isSpace()) --b;
            if (b > a) toks << ZTok{0, L.mid(a, b - a), i + 1, a};
        };
        for (; k < L.size(); ++k) {
            const QChar ch = L[k];
            if (ch == QLatin1Char('"')) { q = !q; continue; }
            if (q) continue;
            if (ch == QLatin1Char('/') && k + 1 < L.size() && L[k + 1] == QLatin1Char('/')) break;
            if (ch == QLatin1Char('(')) ++paren;
            else if (ch == QLatin1Char(')')) paren = std::max(0, paren - 1);
            else if (paren == 0 && (ch == QLatin1Char('{') || ch == QLatin1Char('}') || ch == QLatin1Char(';'))) {
                flush(k);
                start = k + 1;
                if (ch != QLatin1Char(';')) toks << ZTok{ch == QLatin1Char('{') ? 1 : 2, QString(ch), i + 1, k};
            }
        }
        flush(k);
    }
    // accTitle / accDescr quietly
    QList<ZTok> kept;
    for (const ZTok &t : std::as_const(toks))
        if (!(t.kind == 0 && (t.t.startsWith(QLatin1String("accTitle")) || t.t.startsWith(QLatin1String("accDescr"))))) kept << t;
    ZenReader z{o, m, r.diagnostics, kept};
    z.block(0, -1, 0, nullptr);
    drawSequence(m, o, r);
    addTitle(r, s, m.title, m.titleLine, m.titleFrom, m.titleTo, o);
    capDiagnostics(r);
    return r;
}

QString templateZenUML()
{
    return QStringLiteral(
        "zenuml\n"
        "    title Installing an app\n"
        "    @Actor Sam\n"
        "    @Boundary Store\n"
        "    @Control Installer\n"
        "    @Database Packages\n"
        "    @Starter(Sam)\n"
        "    // Sam picks Whiteboard in the Store\n"
        "    Store.install(\"whiteboard\") {\n"
        "        ok = Installer.check(signature)\n"
        "        if(ok) {\n"
        "            Installer.unpack() {\n"
        "                Packages.save(files)\n"
        "            }\n"
        "            Store->Sam: Ready to open\n"
        "        } else {\n"
        "            @return\n"
        "            Store->Sam: Signature is wrong\n"
        "        }\n"
        "    }\n");
}

// ============================== Git graph ==============================

namespace
{
struct GitCommit {
    QString id;
    bool autoId = true;
    int branch = 0;
    QList<int> parents;
    QString type = QStringLiteral("NORMAL");
    QStringList tags;
    QList<QPair<int, int>> tagSpans;
    int line = -1, idFrom = -1, idTo = -1;
    bool merge = false;
    int cherryOf = -1;
};

struct GitBranch {
    QString name;
    double order = -1;
    int head = -1;
    int line = -1;
    QList<int> lines;
};

struct Attr {
    QString key, value;
    int from = -1, to = -1;
};

// key: value pairs (values "quoted" or bare words); false when one is broken
bool readAttrs(const QString &t, int p, int c0, int ln, QList<Attr> &out, QList<Diagnostic> &diags)
{
    while (out.size() < 40) {
        p = skipSpaces(t, p);
        if (p >= t.size()) return true;
        int k = p;
        while (k < t.size() && (t[k].isLetter() || t[k] == QLatin1Char('-') || t[k] == QLatin1Char('_'))) ++k;
        const QString key = t.mid(p, k - p);
        const int c = skipSpaces(t, k);
        if (key.isEmpty() || c >= t.size() || t[c] != QLatin1Char(':')) {
            diags << mistake(ln, c0 + p, std::max(1, k - p), QObject::tr("Write each detail as name: value, for example id: \"usb-fix\""));
            return false;
        }
        const int v = skipSpaces(t, c + 1);
        Attr a;
        a.key = key.toLower();
        if (v < t.size() && t[v] == QLatin1Char('"')) {
            const int close = int(t.indexOf(QLatin1Char('"'), v + 1));
            if (close < 0) {
                diags << mistake(ln, c0 + v, int(t.size()) - v, QObject::tr("The quote never ends. Add \" after it."));
                return false;
            }
            a.value = t.mid(v + 1, close - v - 1);
            a.from = c0 + v;
            a.to = c0 + close + 1;
            p = close + 1;
        } else {
            int e = v;
            while (e < t.size() && !t[e].isSpace()) ++e;
            if (e == v) {
                diags << mistake(ln, c0 + p, c + 1 - p, QObject::tr("%1: needs a value, for example %1: \"v1.0\"").arg(key));
                return false;
            }
            a.value = t.mid(v, e - v);
            a.from = c0 + v;
            a.to = c0 + e;
            p = e;
        }
        out << a;
    }
    return true;
}

// A branch name ("quoted" or up to a space); p moves past it
QString readName(const QString &t, int &p, int *from, int *to)
{
    p = skipSpaces(t, p);
    *from = p;
    if (p < t.size() && t[p] == QLatin1Char('"')) {
        const int close = int(t.indexOf(QLatin1Char('"'), p + 1));
        if (close > p) {
            *to = close + 1;
            const QString n = t.mid(p + 1, close - p - 1);
            p = close + 1;
            return n;
        }
    }
    int e = p;
    while (e < t.size() && !t[e].isSpace()) ++e;
    *to = e;
    const QString n = t.mid(p, e - p);
    p = e;
    return n;
}

const QList<QColor> &laneColours()
{
    // In the same order as softFills(): blue, green, amber, red, purple, slate, cyan, pink
    static const QList<QColor> c = {QColor("#2563EB"), QColor("#16A34A"), QColor("#D97706"), QColor("#DC2626"),
                                    QColor("#7C3AED"), QColor("#475569"), QColor("#0891B2"), QColor("#DB2777")};
    return c;
}
}

Result readGit(const Source &s, const Options &o)
{
    Result r;
    Direction dir = Direction::LR;
    {
        const QString &h = s.code[s.header];
        const int k = int(h.indexOf(QLatin1String("gitGraph")));
        QString rest = k >= 0 ? h.mid(k + 8).trimmed() : QString();
        if (rest.endsWith(QLatin1Char(':'))) rest.chop(1);
        rest = rest.trimmed();
        if (!rest.isEmpty()) {
            const QString d = rest.toUpper();
            if (d == QLatin1String("LR")) dir = Direction::LR;
            else if (d == QLatin1String("TB") || d == QLatin1String("TD")) dir = Direction::TB;
            else if (d == QLatin1String("BT")) dir = Direction::BT;
            else r.diagnostics << warning(s.header + 1, int(h.indexOf(rest)), int(rest.size()), QObject::tr("Skipped: a git graph goes LR, TB or BT."));
        }
    }
    // The main branch's name (Mermaid's mainBranchName setting)
    QString mainName = QStringLiteral("main");
    for (const QString &l : s.lines) {
        const int k = int(l.indexOf(QLatin1String("mainBranchName")));
        if (k < 0) continue;
        int c = int(l.indexOf(QLatin1Char(':'), k));
        if (c < 0) continue;
        c = skipSpaces(l, c + 1);
        if (c >= l.size()) continue;
        QString v;
        if (l[c] == QLatin1Char('"') || l[c] == QLatin1Char('\'')) {
            const int e = int(l.indexOf(l[c], c + 1));
            if (e > c) v = l.mid(c + 1, e - c - 1);
        } else {
            int e = c;
            while (e < l.size() && !l[e].isSpace() && l[e] != QLatin1Char(',') && l[e] != QLatin1Char('}')) ++e;
            v = l.mid(c, e - c);
        }
        if (!v.trimmed().isEmpty()) mainName = v.trimmed();
        break;
    }
    QList<GitBranch> branches;
    QHash<QString, int> branchOf;
    {
        GitBranch b;
        b.name = mainName;
        branches << b;
        branchOf.insert(mainName, 0);
    }
    QList<GitCommit> commits;
    QHash<QString, int> commitOf;
    int current = 0;
    bool capped = false;

    auto addCommit = [&](GitCommit c, const QList<Attr> &attrs, const QStringList &allowed, int ln, int c0, int tlen) -> int {
        if (commits.size() >= kMaxCommits) {
            if (!capped) r.diagnostics << warning(ln, 0, 0, QObject::tr("Only the first %1 commits are drawn.").arg(kMaxCommits));
            capped = true;
            return -1;
        }
        for (const Attr &a : attrs) {
            if (!allowed.contains(a.key)) {
                r.diagnostics << warning(ln, a.from, a.to - a.from, QObject::tr("Skipped: “%1” isn’t something this line takes.").arg(a.key));
                continue;
            }
            if (a.key == QLatin1String("id")) {
                if (a.value.isEmpty()) {
                    r.diagnostics << mistake(ln, a.from, a.to - a.from, QObject::tr("Give the id a name, for example id: \"usb-fix\""));
                    return -1;
                }
                if (commitOf.contains(a.value)) {
                    r.diagnostics << mistake(ln, a.from, a.to - a.from, QObject::tr("Another commit is already called “%1”. Give this one its own id.").arg(a.value));
                    return -1;
                }
                c.id = a.value;
                c.autoId = false;
                c.idFrom = a.from;
                c.idTo = a.to;
            } else if (a.key == QLatin1String("tag")) {
                if (a.value.isEmpty()) continue;   // tag: "" means none
                c.tags << a.value;
                c.tagSpans << qMakePair(a.from, a.to);
            } else if (a.key == QLatin1String("type")) {
                const QString v = a.value.toUpper();
                if (v != QLatin1String("NORMAL") && v != QLatin1String("REVERSE") && v != QLatin1String("HIGHLIGHT")) {
                    r.diagnostics << mistake(ln, a.from, a.to - a.from, QObject::tr("type is NORMAL, REVERSE or HIGHLIGHT, for example type: HIGHLIGHT"));
                    return -1;
                }
                c.type = v;
            }
        }
        Q_UNUSED(c0);
        Q_UNUSED(tlen);
        c.line = ln;
        const int idx = int(commits.size());
        if (c.autoId) c.id = QStringLiteral("%") + QString::number(idx);
        commitOf.insert(c.id, idx);
        commits << c;
        branches[c.branch].head = idx;
        return idx;
    };

    for (int i = s.header + 1; i < s.count(); ++i) {
        const Line L = lineAt(s, i);
        const QString &t = L.t;
        if (t.isEmpty()) continue;
        const int c0 = L.col, ln = L.line;
        if (skipAccessibility(s, i, t)) continue;
        const QString w = head(t).toLower();
        if (w == QLatin1String("commit")) {
            QList<Attr> attrs;
            if (!readAttrs(t, 6, c0, ln, attrs, r.diagnostics)) continue;
            GitCommit c;
            c.branch = current;
            if (branches[current].head >= 0) c.parents << branches[current].head;
            addCommit(c, attrs, {QStringLiteral("id"), QStringLiteral("tag"), QStringLiteral("type"), QStringLiteral("msg")}, ln, c0, int(t.size()));
            continue;
        }
        if (w == QLatin1String("branch")) {
            int p = 6, nf = 0, nt = 0;
            const QString name = readName(t, p, &nf, &nt);
            if (name.isEmpty()) {
                r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("Name the branch, for example: branch develop"));
                continue;
            }
            if (branchOf.contains(name)) {
                r.diagnostics << mistake(ln, c0 + nf, nt - nf, QObject::tr("There is already a branch called “%1”. Use another name, or go to it with checkout %1").arg(name));
                continue;
            }
            QList<Attr> attrs;
            if (!readAttrs(t, p, c0, ln, attrs, r.diagnostics)) continue;
            double order = -1;
            bool bad = false;
            for (const Attr &a : std::as_const(attrs)) {
                if (a.key != QLatin1String("order")) {
                    r.diagnostics << warning(ln, a.from, a.to - a.from, QObject::tr("Skipped: “%1” isn’t something a branch takes.").arg(a.key));
                    continue;
                }
                bool ok = false;
                const double v = a.value.toDouble(&ok);
                if (!ok || !std::isfinite(v) || v < 0) {
                    r.diagnostics << mistake(ln, a.from, a.to - a.from, QObject::tr("order takes a number, for example: branch develop order: 2"));
                    bad = true;
                    break;
                }
                order = std::min(v, 1e9);
            }
            if (bad) continue;
            if (branches.size() >= kMaxBranches) {
                r.diagnostics << warning(ln, c0, int(t.size()), QObject::tr("Skipped: only %1 branches are drawn.").arg(kMaxBranches));
                continue;
            }
            GitBranch b;
            b.name = name;
            b.order = order;
            b.head = branches[current].head;
            b.line = ln;
            b.lines << ln;
            branchOf.insert(name, int(branches.size()));
            current = int(branches.size());
            branches << b;
            continue;
        }
        if (w == QLatin1String("checkout") || w == QLatin1String("switch")) {
            int p = int(w.size()), nf = 0, nt = 0;
            const QString name = readName(t, p, &nf, &nt);
            if (name.isEmpty()) {
                r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("Name the branch to go to, for example: %1 develop").arg(w));
                continue;
            }
            if (!branchOf.contains(name)) {
                r.diagnostics << mistake(ln, c0 + nf, nt - nf, QObject::tr("There is no branch called “%1” yet. Make it first: branch %1").arg(name));
                continue;
            }
            current = branchOf.value(name);
            branches[current].lines << ln;
            if (p < t.size() && !t.mid(p).trimmed().isEmpty())
                r.diagnostics << warning(ln, c0 + skipSpaces(t, p), int(t.size()) - skipSpaces(t, p), QObject::tr("Skipped: words after the branch name."));
            continue;
        }
        if (w == QLatin1String("merge")) {
            int p = 5, nf = 0, nt = 0;
            const QString name = readName(t, p, &nf, &nt);
            if (name.isEmpty()) {
                r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("Name the branch to merge, for example: merge develop"));
                continue;
            }
            QList<Attr> attrs;
            if (!readAttrs(t, p, c0, ln, attrs, r.diagnostics)) continue;
            if (!branchOf.contains(name)) {
                r.diagnostics << mistake(ln, c0 + nf, nt - nf, QObject::tr("There is no branch called “%1” to merge. Make it first: branch %1").arg(name));
                continue;
            }
            const int other = branchOf.value(name);
            if (other == current) {
                r.diagnostics << mistake(ln, c0 + nf, nt - nf,
                                         QObject::tr("A branch can’t be merged into itself. Go to another branch first (checkout %1), then merge %2.")
                                             .arg(other == 0 && branches.size() > 1 ? branches[1].name : mainName, name));
                continue;
            }
            if (branches[other].head < 0) {
                r.diagnostics << mistake(ln, c0 + nf, nt - nf, QObject::tr("“%1” has no commits to merge yet. Commit on it first.").arg(name));
                continue;
            }
            if (branches[current].head < 0) {
                r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("“%1” has no commits yet. Commit on it before merging into it.").arg(branches[current].name));
                continue;
            }
            if (branches[other].head == branches[current].head) {
                r.diagnostics << mistake(ln, c0 + nf, nt - nf,
                                         QObject::tr("“%1” and “%2” are at the same commit: there’s nothing to merge. Commit on %1 first.").arg(name, branches[current].name));
                continue;
            }
            GitCommit c;
            c.branch = current;
            c.merge = true;
            c.parents << branches[current].head << branches[other].head;
            if (addCommit(c, attrs, {QStringLiteral("id"), QStringLiteral("tag"), QStringLiteral("type")}, ln, c0, int(t.size())) >= 0)
                branches[other].lines << ln;
            continue;
        }
        if (w == QLatin1String("cherry-pick")) {
            QList<Attr> attrs;
            if (!readAttrs(t, 11, c0, ln, attrs, r.diagnostics)) continue;
            const Attr *id = nullptr, *parent = nullptr;
            QList<Attr> rest;
            for (const Attr &a : std::as_const(attrs)) {
                if (a.key == QLatin1String("id")) id = &a;
                else if (a.key == QLatin1String("parent")) parent = &a;
                else rest << a;
            }
            if (!id) {
                r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("Say which commit to copy, for example: cherry-pick id: \"usb-fix\""));
                continue;
            }
            const int src = commitOf.value(id->value, -1);
            if (src < 0 || commits[src].autoId) {
                r.diagnostics << mistake(ln, id->from, id->to - id->from, QObject::tr("No commit is called “%1”. Use the id of a commit on another branch.").arg(id->value));
                continue;
            }
            if (commits[src].branch == current) {
                r.diagnostics << mistake(ln, id->from, id->to - id->from,
                                         QObject::tr("“%1” is already on %2. Cherry-pick copies a commit from another branch.").arg(id->value, branches[current].name));
                continue;
            }
            if (commits[src].merge && !parent) {
                r.diagnostics << mistake(ln, id->from, id->to - id->from,
                                         QObject::tr("“%1” is a merge: say which parent to take, for example parent: \"%2\"").arg(id->value, commits[commits[src].parents.value(0)].id));
                continue;
            }
            if (parent) {
                const int pi = commitOf.value(parent->value, -1);
                if (pi < 0 || !commits[src].parents.contains(pi)) {
                    r.diagnostics << mistake(ln, parent->from, parent->to - parent->from, QObject::tr("“%1” isn’t a parent of “%2”.").arg(parent->value, id->value));
                    continue;
                }
            }
            GitCommit c;
            c.branch = current;
            c.cherryOf = src;
            if (branches[current].head >= 0) c.parents << branches[current].head;
            const int idx = addCommit(c, rest, {QStringLiteral("tag")}, ln, c0, int(t.size()));
            const bool tagged = std::any_of(rest.cbegin(), rest.cend(), [](const Attr &a) { return a.key == QLatin1String("tag"); });
            if (idx >= 0 && !tagged) commits[idx].tags << QObject::tr("cherry-pick: %1").arg(id->value);
            continue;
        }
        r.diagnostics << warning(ln, c0, int(t.size()), QObject::tr("Skipped: Whiteboard doesn’t know this line. A git graph uses commit, branch, checkout, merge and cherry-pick."));
    }

    // ---- lanes: Mermaid's order (explicit orders after the rest, which keep their making order) ----
    // (both counts are capped while reading; clamped again so no input can make a list size go wrong)
    const int nb = std::clamp(int(branches.size()), 1, kMaxBranches + 1);
    const int nc = std::clamp(int(commits.size()), 0, kMaxCommits);
    QList<int> sorted(nb);
    for (int i = 0; i < nb; ++i) sorted[i] = i;
    auto rank = [&](int i) { return branches[i].order >= 0 ? branches[i].order : (i == 0 ? 0.0 : double(i) / (nb + 1)); };
    std::stable_sort(sorted.begin(), sorted.end(), [&](int a, int b) { return rank(a) < rank(b); });
    QList<int> lane(nb);
    for (int k = 0; k < nb; ++k) lane[sorted[k]] = k;
    // Branches with nothing on them still get a lane (like Mermaid)
    const bool hz = dir == Direction::LR;
    QList<qreal> labelW(nc, 0), tagW(nc, 0);
    const qreal labelH = textSize(QStringLiteral("Ag"), kSmall, o).height();
    const qreal tagH = labelH + 8;
    for (int i = 0; i < nc; ++i) {
        if (!commits[i].autoId) labelW[i] = textSize(commits[i].id, kSmall, o).width();
        for (const QString &tg : std::as_const(commits[i].tags)) tagW[i] = std::max(tagW[i], textSize(tg, kSmall, o).width() + 26);
    }
    QList<qreal> along(nc, 0);
    {
        QHash<int, int> lastOnLane;
        qreal pos = 0;
        for (int i = 0; i < nc; ++i) {
            if (i > 0) pos += 56;
            const int ln = lane[commits[i].branch];
            const auto it = lastOnLane.constFind(ln);
            if (it != lastOnLane.constEnd()) {
                const int j = *it;
                if (hz) pos = std::max(pos, along[j] + std::max((labelW[j] + labelW[i]) / 2 + 14, (tagW[j] + tagW[i]) / 2 + 10));
                else pos = std::max(pos, along[j] + std::max<qreal>(56, qreal(commits[j].tags.size() + commits[i].tags.size()) * (tagH + 4) / 2 + 30));
            }
            along[i] = pos;
            lastOnLane.insert(ln, i);
        }
    }
    QList<qreal> across(nb, 0);
    if (hz) {
        const qreal laneGap = 24 + labelH + 6 + tagH + 34;
        for (int k = 0; k < nb; ++k) across[k] = k * laneGap;
    } else {
        QList<qreal> maxLabel(nb, 0), maxTag(nb, 0);
        for (int i = 0; i < nc; ++i) {
            const int ln = lane[commits[i].branch];
            maxLabel[ln] = std::max(maxLabel[ln], labelW[i]);
            maxTag[ln] = std::max(maxTag[ln], tagW[i]);
        }
        for (int k = 1; k < nb; ++k) across[k] = across[k - 1] + std::max<qreal>(90, 24 + maxLabel[k - 1] + 16 + maxTag[k] + 24);
    }
    auto P = [&](qreal al, qreal ac) {
        if (hz) return QPointF(al, ac);
        return dir == Direction::TB ? QPointF(ac, al) : QPointF(ac, -al);
    };
    auto colourOf = [&](int branch) { return laneColours()[lane[branch] % laneColours().size()]; };
    auto softOf = [&](int branch) { return softFills()[lane[branch] % softFills().size()]; };
    auto commitKey = [&](int i) { return QStringLiteral("n:") + commits[i].id; };
    qreal lastAlong = nc ? along.last() : 0;

    QList<Item> lanes, links, dots, extras;
    QList<QSizeF> nameSize(nb);
    for (int b = 0; b < nb; ++b) nameSize[b] = textSize(branches[b].name, kSmall, o) + QSizeF(24, 10);
    for (int b = 0; b < nb; ++b) {
        const GitBranch &br = branches[b];
        const QString key = QStringLiteral("b:") + br.name;
        const qreal ac = across[lane[b]];
        const QSizeF ns = nameSize[b];
        // Its name at the start of the lane
        QRectF nameBox;
        if (hz) nameBox = QRectF(-36 - ns.width(), ac - ns.height() / 2, ns.width(), ns.height());
        else {
            const QPointF c = P(-34 - ns.height() / 2, ac);
            nameBox = QRectF(c.x() - ns.width() / 2, c.y() - ns.height() / 2, ns.width(), ns.height());
        }
        Item name = box(Type::Rect, key, nameBox, br.name, kSmall);
        name.e.round = true;
        name.e.fillKind = Fill::Solid;
        name.e.fill = softOf(b);
        name.e.stroke = colourOf(b);
        name.styled = true;
        name.line = br.line;
        name.lines = br.lines;
        extras << name;
        Item ln = line(key + QStringLiteral("/lane"), P(-30, ac), P(lastAlong + 34, ac), Dash::Dashed);
        ln.e.stroke = colourOf(b);
        ln.e.width = 1.5;
        ln.e.opacity = 0.5;
        ln.styled = true;
        lanes << ln;
    }
    const QPointF forward = hz ? QPointF(1, 0.5) : dir == Direction::TB ? QPointF(0.5, 1) : QPointF(0.5, 0);
    const QPointF backward = hz ? QPointF(0, 0.5) : dir == Direction::TB ? QPointF(0.5, 0) : QPointF(0.5, 1);
    // the side of a commit facing another lane
    auto facing = [&](int fromLane, int toLane) {
        const bool more = across[toLane] > across[fromLane];
        if (hz) return QPointF(0.5, more ? 1 : 0);
        return QPointF(more ? 1 : 0, 0.5);
    };
    for (int i = 0; i < nc; ++i) {
        const GitCommit &c = commits[i];
        const int li = lane[c.branch];
        for (int j = 0; j < c.parents.size(); ++j) {
            const int p = c.parents[j];
            const int lp = lane[commits[p].branch];
            Item e = arrow(QStringLiteral("e:%1>%2#%3").arg(commits[p].id, c.id).arg(j), commitKey(p), commitKey(i), QString(), false);
            e.e.width = 3;
            e.e.stroke = colourOf(j == 0 ? c.branch : commits[p].branch);
            e.styled = true;
            e.line = c.line;
            if (lp == li) {
                e.fromAt = forward;
                e.toAt = backward;
            } else if (j == 0) {
                // branching off: forwards, then into the new lane (the words under a commit stay clear)
                e.fromAt = forward;
                e.toAt = c.tags.isEmpty() ? facing(li, lp) : backward;   // a tag sits on the facing side
            } else {
                e.fromAt = forward;
                e.toAt = facing(li, lp);
            }
            links << e;
        }
        if (c.cherryOf >= 0) {
            Item e = arrow(QStringLiteral("e:%1>%2#pick").arg(commits[c.cherryOf].id, c.id), commitKey(c.cherryOf), commitKey(i));
            e.e.dash = Dash::Dotted;
            e.e.width = 2;
            e.e.stroke = muted();
            e.e.headEnd = QStringLiteral("arrow");
            e.e.headStart = QStringLiteral("none");
            e.styled = true;
            e.line = c.line;
            const int ls = lane[commits[c.cherryOf].branch];
            e.fromAt = ls == li ? forward : facing(ls, li);
            e.toAt = ls == li ? backward : facing(li, ls);
            links << e;
        }
        // The commit
        const QPointF ctr = P(along[i], across[li]);
        const QString key = commitKey(i);
        const QColor col = colourOf(c.branch);
        const qreal rad = 12;
        Item dot = box(c.type == QLatin1String("HIGHLIGHT") ? Type::Rect : Type::Ellipse, key, QRectF(ctr.x() - rad, ctr.y() - rad, 2 * rad, 2 * rad));
        dot.e.fillKind = Fill::Solid;
        dot.e.fill = col;
        dot.e.stroke = col.darker(125);
        dot.styled = true;
        dot.groupKey = key;
        dot.line = c.line;
        dot.lines << c.line;
        dot.labelFrom = c.idFrom;
        dot.labelTo = c.idTo;
        dots << dot;
        if (c.merge && c.type == QLatin1String("NORMAL")) {
            Item hole = box(Type::Ellipse, key + QStringLiteral("/hole"), QRectF(ctr.x() - 5, ctr.y() - 5, 10, 10));
            hole.e.fillKind = Fill::Solid;
            hole.e.fill = paper();
            hole.e.stroke = col.darker(125);
            hole.e.width = 1.5;
            hole.styled = true;
            hole.groupKey = key;
            dots << hole;
        }
        if (c.type == QLatin1String("REVERSE")) {
            for (int k = 0; k < 2; ++k) {
                Item x = line(key + QStringLiteral("/x%1").arg(k), ctr + QPointF(-6, k ? 6 : -6), ctr + QPointF(6, k ? -6 : 6));
                x.e.stroke = paper();
                x.e.width = 2.5;
                x.styled = true;
                x.groupKey = key;
                dots << x;
            }
        }
        if (!c.autoId) {
            const QPointF at = hz ? QPointF(ctr.x() - labelW[i] / 2, ctr.y() + rad + 5) : QPointF(ctr.x() + rad + 10, ctr.y() - labelH / 2);
            Item lab = words(key + QStringLiteral("/label"), at, c.id, o, kSmall);
            lab.groupKey = key;
            lab.line = c.line;
            lab.lines << c.line;
            lab.labelFrom = c.idFrom;
            lab.labelTo = c.idTo;
            extras << lab;
        }
        for (int k = 0; k < c.tags.size(); ++k) {
            const qreal w = textSize(c.tags[k], kSmall, o).width() + 26;
            QRectF tb;
            if (hz) tb = QRectF(ctr.x() - w / 2, ctr.y() - rad - 8 - (k + 1) * (tagH + 4) + 4, w, tagH);
            else tb = QRectF(ctr.x() - rad - 10 - w, ctr.y() - tagH / 2 + k * (tagH + 4), w, tagH);
            Item tag = box(Type::Polygon, key + QStringLiteral("/tag%1").arg(k), tb, c.tags[k], kSmall);
            tag.e.points = {QPointF(0, 0.5), QPointF(0.16, 0), QPointF(1, 0), QPointF(1, 1), QPointF(0.16, 1)};
            tag.e.fillKind = Fill::Solid;
            tag.e.fill = noteFill();
            tag.e.width = 1.5;
            tag.groupKey = key;
            tag.line = c.line;
            tag.lines << c.line;
            if (k < c.tagSpans.size()) {
                tag.labelFrom = c.tagSpans[k].first;
                tag.labelTo = c.tagSpans[k].second;
            }
            extras << tag;
        }
    }
    r.items << lanes << links << dots << extras;
    r.summary = counted(nb, QObject::tr("branch"), QObject::tr("branches")) + QStringLiteral(" · ") + counted(nc, QObject::tr("commit"), QObject::tr("commits"));
    addTitle(r, s, QString(), -1, -1, -1, o);
    capDiagnostics(r);
    return r;
}

QString templateGit()
{
    return QStringLiteral(
        "gitGraph\n"
        "    commit id: \"first boot\"\n"
        "    commit id: \"glass desktop\"\n"
        "    branch whiteboard\n"
        "    checkout whiteboard\n"
        "    commit id: \"boards\"\n"
        "    commit id: \"mermaid\"\n"
        "    checkout main\n"
        "    branch usb-maker\n"
        "    commit id: \"write stick\"\n"
        "    commit id: \"verify\" type: HIGHLIGHT\n"
        "    checkout main\n"
        "    merge whiteboard tag: \"v0.2\"\n"
        "    checkout usb-maker\n"
        "    commit id: \"windows build\"\n"
        "    checkout main\n"
        "    merge usb-maker\n"
        "    commit id: \"release\" tag: \"v0.3\"\n");
}

// ============================== Class diagram ==============================

namespace
{
struct ClassBox {
    QString id, label, generic, annotation;
    QStringList attrs, methods;
    int line = -1, labelFrom = -1, labelTo = -1;
    QList<int> lines;
    QString ns;
    QStringList css;
    Css style;
};

struct ClassRel {
    int a = -1, b = -1;
    QString headA, headB;
    bool dashed = false;
    QString cardA, cardB, label;
    int line = -1, labelFrom = -1, labelTo = -1;
};

struct BoxNote {
    QString text;
    int target = -1;
    int line = -1, from = -1, to = -1;
};

// List~int~ → List<int>
QString generics(const QString &s)
{
    if (!s.contains(QLatin1Char('~'))) return s;
    QString out;
    out.reserve(s.size());
    for (int i = 0; i < s.size(); ++i) {
        if (s[i] != QLatin1Char('~')) {
            out += s[i];
            continue;
        }
        const bool opens = i + 1 < s.size() && (s[i + 1].isLetterOrNumber() || s[i + 1] == QLatin1Char('_')) && i > 0
            && (s[i - 1].isLetterOrNumber() || s[i - 1] == QLatin1Char('_'));
        out += opens ? QLatin1Char('<') : QLatin1Char('>');
    }
    return out;
}

// A class name in a relation or member line: `Name`, Name~T~, Name:::style
QString classRef(QString s, QString *generic = nullptr)
{
    s = s.trimmed();
    if (s.startsWith(QLatin1Char('`'))) {
        const int e = int(s.indexOf(QLatin1Char('`'), 1));
        return e > 0 ? s.mid(1, e - 1) : s.mid(1);
    }
    const int css = int(s.indexOf(QLatin1String(":::")));
    if (css >= 0) s = s.left(css);
    const int g = int(s.indexOf(QLatin1Char('~')));
    if (g >= 0) {
        if (generic) {
            const int g2 = int(s.lastIndexOf(QLatin1Char('~')));
            *generic = g2 > g ? s.mid(g + 1, g2 - g - 1) : QString();
        }
        s = s.left(g);
    }
    return s.trimmed();
}

bool plainName(const QString &s)
{
    if (s.isEmpty()) return false;
    for (const QChar ch : s)
        if (ch.isSpace() || ch == QLatin1Char('"') || ch == QLatin1Char('{') || ch == QLatin1Char('}') || ch == QLatin1Char('(') || ch == QLatin1Char(')')
            || ch == QLatin1Char('<') || ch == QLatin1Char('>') || ch == QLatin1Char('|') || ch == QLatin1Char('*'))
            return false;
    return true;
}

void addMember(ClassBox &c, QString m)
{
    m = m.trimmed();
    if (m.isEmpty()) return;
    if (m.startsWith(QLatin1String("<<")) && m.endsWith(QLatin1String(">>"))) {
        c.annotation = m.mid(2, m.size() - 4).trimmed();
        return;
    }
    if (c.attrs.size() + c.methods.size() >= 200) return;
    QString shown = generics(m);
    const int close = int(shown.lastIndexOf(QLatin1Char(')')));
    if (shown.contains(QLatin1Char('(')) && close > 0) {
        QString before = shown.left(close + 1), after = shown.mid(close + 1).trimmed();
        if (after.startsWith(QLatin1Char('$')) || after.startsWith(QLatin1Char('*'))) after = after.mid(1).trimmed();
        if (after.endsWith(QLatin1Char('$')) || after.endsWith(QLatin1Char('*'))) after.chop(1);
        if (after.startsWith(QLatin1Char(':'))) after = after.mid(1).trimmed();
        c.methods << (after.isEmpty() ? before : before + QStringLiteral(" : ") + after.trimmed());
    } else {
        if (shown.endsWith(QLatin1Char('$')) || shown.endsWith(QLatin1Char('*'))) shown.chop(1);
        c.attrs << shown.trimmed();
    }
}

QString classTitle(const ClassBox &c)
{
    if (c.label != c.id || c.generic.isEmpty()) return c.label;
    return c.label + QLatin1Char('<') + generics(c.generic) + QLatin1Char('>');
}

struct ClassGeom {
    qreal headH = 0, attrH = 0, methH = 0, annH = 0, nameH = 0;
    QSizeF size;
};

ClassGeom classGeom(const ClassBox &c, const Options &o)
{
    ClassGeom g;
    const QSizeF name = textSize(classTitle(c), kLabel, o);
    const QSizeF ann = c.annotation.isEmpty() ? QSizeF(0, 0) : textSize(QStringLiteral("«%1»").arg(c.annotation), kSmall, o);
    const QSizeF attrs = c.attrs.isEmpty() ? QSizeF(0, 0) : textSize(c.attrs.join(QLatin1Char('\n')), kWords, o);
    const QSizeF meths = c.methods.isEmpty() ? QSizeF(0, 0) : textSize(c.methods.join(QLatin1Char('\n')), kWords, o);
    g.annH = ann.height();
    g.nameH = name.height();
    g.headH = ann.height() + name.height() + 16;
    g.attrH = c.attrs.isEmpty() ? 14 : attrs.height() + 14;
    g.methH = c.methods.isEmpty() ? 14 : meths.height() + 14;
    const qreal w = std::max({name.width(), ann.width(), attrs.width(), meths.width()}) + 34;
    g.size = QSizeF(std::max<qreal>(140, w), g.headH + g.attrH + g.methH);
    return g;
}

QPointF anchorOn(const QRectF &r, QPointF at) { return QPointF(r.left() + at.x() * r.width(), r.top() + at.y() * r.height()); }

// Whether the segment p0–p1 crosses the rectangle (Liang–Barsky)
bool segmentHits(QPointF p0, QPointF p1, const QRectF &r)
{
    qreal t0 = 0, t1 = 1;
    const qreal dx = p1.x() - p0.x(), dy = p1.y() - p0.y();
    auto clip = [&](qreal p, qreal q) {
        if (std::abs(p) < 1e-12) return q >= 0;
        const qreal t = q / p;
        if (p < 0) {
            if (t > t1) return false;
            t0 = std::max(t0, t);
        } else {
            if (t < t0) return false;
            t1 = std::min(t1, t);
        }
        return true;
    };
    return clip(-dx, p0.x() - r.left()) && clip(dx, r.right() - p0.x()) && clip(-dy, p0.y() - r.top()) && clip(dy, r.bottom() - p0.y())
        && t0 <= t1;
}

// Joined lines between boxes: facing sides; several ends on one side spread along it
// (in the order of what they reach, so they don't cross); loops on one box; and a bow
// around any box in the way
void placeLinks(QList<Item> &links, const QHash<QString, QRectF> &boxes, Direction dir)
{
    QHash<QString, int> loops;
    for (Item &it : links) {
        if (it.joinFrom.isEmpty() || it.joinTo.isEmpty()) continue;
        if (it.joinFrom == it.joinTo) {
            const int k = loops[it.joinFrom]++;
            it.fromAt = QPointF(1, std::min(0.9, 0.5 + 0.15 * k));
            it.toAt = QPointF(std::min(0.9, 0.5 + 0.15 * k), 0);
            continue;
        }
        Layout::sides(boxes.value(it.joinFrom), boxes.value(it.joinTo), dir, &it.fromAt, &it.toAt);
    }
    // Spread the ends that share a side
    struct End { int i; bool start; qreal along; };
    QHash<QString, QList<End>> bySide;
    auto sideOf = [](QPointF at) { return at.y() <= 0.001 ? 0 : at.y() >= 0.999 ? 2 : at.x() <= 0.001 ? 3 : 1; };
    for (int i = 0; i < links.size(); ++i) {
        const Item &it = links[i];
        if (it.joinFrom.isEmpty() || it.joinTo.isEmpty()) continue;
        if (it.joinFrom == it.joinTo) {
            // A loop leaves the right side near the top and comes back on the top near the right
            bySide[it.joinFrom + QStringLiteral("#1")] << End{i, true, -1e9};
            bySide[it.joinTo + QStringLiteral("#0")] << End{i, false, 1e9};
            continue;
        }
        for (const bool start : {true, false}) {
            const QString &me = start ? it.joinFrom : it.joinTo, &other = start ? it.joinTo : it.joinFrom;
            const int side = sideOf(start ? it.fromAt : it.toAt);
            const QPointF oc = boxes.value(other).center();
            bySide[me + QLatin1Char('#') + QString::number(side)] << End{i, start, side == 0 || side == 2 ? oc.x() : oc.y()};
        }
    }
    for (auto g = bySide.begin(); g != bySide.end(); ++g) {
        QList<End> &ends = g.value();
        if (ends.size() < 2) continue;
        std::stable_sort(ends.begin(), ends.end(), [](const End &x, const End &y) { return x.along < y.along; });
        const qreal n = qreal(ends.size());
        for (int k = 0; k < ends.size(); ++k) {
            Item &it = links[ends[k].i];
            QPointF &at = ends[k].start ? it.fromAt : it.toAt;
            const qreal f = 0.12 + 0.76 * (k + 1) / (n + 1);
            const int side = sideOf(at);
            if (side == 0 || side == 2) at.setX(f);
            else at.setY(f);
        }
    }
    // Bow around boxes in the way
    for (Item &it : links) {
        if (it.joinFrom.isEmpty() || it.joinTo.isEmpty() || it.joinFrom == it.joinTo) continue;
        const QPointF p0 = anchorOn(boxes.value(it.joinFrom), it.fromAt), p1 = anchorOn(boxes.value(it.joinTo), it.toAt);
        const QPointF d = p1 - p0;
        const qreal len = std::hypot(d.x(), d.y());
        if (len < 1) continue;
        const QPointF u = d / len, nn(-u.y(), u.x());
        qreal needPos = 0, needNeg = 0;
        bool hit = false;
        for (auto i = boxes.constBegin(); i != boxes.constEnd(); ++i) {
            if (i.key() == it.joinFrom || i.key() == it.joinTo) continue;
            const QRectF r = i.value().adjusted(-10, -10, 10, 10);
            if (!segmentHits(p0, p1, r)) continue;
            hit = true;
            const QPointF c = r.center() - p0;
            const qreal t = std::clamp((c.x() * u.x() + c.y() * u.y()) / len, 0.2, 0.8);
            const qreal reach = 4 * t * (1 - t);
            qreal lo = 1e18, hi = -1e18;
            for (const QPointF &q : {r.topLeft(), r.topRight(), r.bottomLeft(), r.bottomRight()}) {
                const qreal sd = (q.x() - p0.x()) * nn.x() + (q.y() - p0.y()) * nn.y();
                lo = std::min(lo, sd);
                hi = std::max(hi, sd);
            }
            needPos = std::max(needPos, (hi + 18) / reach);
            needNeg = std::max(needNeg, (-lo + 18) / reach);
        }
        if (hit) it.e.bend = needPos <= needNeg ? needPos : -needNeg;
    }
}

QPointF outward(QPointF at)
{
    if (at.y() <= 0.001) return {0, -1};
    if (at.y() >= 0.999) return {0, 1};
    if (at.x() <= 0.001) return {-1, 0};
    return {1, 0};
}

// Words near one end of a joined line (cardinalities)
Item endWords(const QString &key, const QString &text, const QRectF &box, QPointF at, const Options &o)
{
    const QPointF p = anchorOn(box, at), n = outward(at), side(-n.y(), n.x());
    const QSizeF ts = textSize(text, kSmall, o);
    const QPointF c = p + n * (ts.height() / 2 + 8) + side * (ts.width() / 2 + 10);
    return words(key, c - QPointF(ts.width() / 2, ts.height() / 2), text, o, kSmall);
}

QString headFor(const QString &tok)
{
    if (tok == QLatin1String("<|") || tok == QLatin1String("|>")) return QStringLiteral("triangle");
    if (tok == QLatin1String("*")) return QStringLiteral("diamondFilled");
    if (tok == QLatin1String("o")) return QStringLiteral("diamond");
    if (tok == QLatin1String("<") || tok == QLatin1String(">")) return QStringLiteral("arrow");
    if (tok == QLatin1String("()")) return QStringLiteral("circle");
    return {};
}
}

Result readClass(const Source &s, const Options &o)
{
    Result r;
    Direction dir = Direction::TB;
    QList<ClassBox> classes;
    QHash<QString, int> byId;
    QList<ClassRel> rels;
    QList<BoxNote> notes;
    QHash<QString, Css> classDefs;
    QHash<QString, QPair<int, int>> classDefSpan;
    QStringList nsStack;
    QList<int> nsLines, nsCols;
    bool full = false;
    QString title;
    int titleLine = -1, titleFrom = -1, titleTo = -1;

    auto classFor = [&](const QString &id, int ln) -> int {
        const auto it = byId.constFind(id);
        if (it != byId.constEnd()) {
            QList<int> &ls = classes[*it].lines;
            if (ls.isEmpty() || ls.last() != ln) ls << ln;
            return *it;
        }
        if (classes.size() >= kMaxBoxes) {
            if (!full) r.diagnostics << warning(ln, 0, 0, QObject::tr("Only the first %1 classes are drawn.").arg(kMaxBoxes));
            full = true;
            return -1;
        }
        ClassBox c;
        c.id = id;
        c.label = id;
        c.line = ln;
        c.lines << ln;
        c.ns = nsStack.join(QLatin1Char('/'));
        byId.insert(id, int(classes.size()));
        classes << c;
        return int(classes.size()) - 1;
    };
    auto styleWarn = [&](const Css &c, int ln, int c0, int len) {
        if (!c.unknown.isEmpty())
            r.diagnostics << warning(ln, c0, len, QObject::tr("Skipped: Whiteboard draws only fill, stroke, stroke-width and stroke-dasharray (not %1).").arg(c.unknown.join(QStringLiteral(", "))));
    };

    int inBody = -1, bodyLine = -1, bodyCol = 0;
    bool nsPending = false;
    QString nsPendingName;
    for (int i = s.header + 1; i < s.count(); ++i) {
        const Line L = lineAt(s, i);
        const QString &t = L.t;
        if (t.isEmpty()) continue;
        const int c0 = L.col, ln = L.line;
        if (inBody >= 0) {
            if (t.startsWith(QLatin1Char('}'))) {
                classes[inBody].lines << ln;
                inBody = -1;
                continue;
            }
            QString m = t;
            bool closes = false;
            if (m.endsWith(QLatin1Char('}'))) {
                m.chop(1);
                closes = true;
            }
            addMember(classes[inBody], m);
            classes[inBody].lines << ln;
            if (closes) inBody = -1;
            continue;
        }
        if (skipAccessibility(s, i, t)) continue;
        if (t.startsWith(QLatin1Char('}'))) {
            if (!nsStack.isEmpty()) {
                nsStack.removeLast();
                nsLines.removeLast();
                nsCols.removeLast();
            } else {
                r.diagnostics << mistake(ln, c0, 1, QObject::tr("This } has nothing to close. Remove it."));
            }
            continue;
        }
        if (nsPending) {
            nsPending = false;
            if (t == QLatin1String("{")) {
                nsStack << nsPendingName;
                nsLines << ln;
                nsCols << c0;
                continue;
            }
        }
        const QString w = head(t);
        const QString wl = w.toLower();
        if (wl == QLatin1String("direction")) {
            const QString d = t.mid(9).trimmed();
            dir = Layout::directionFrom(d, dir);
            if (d.isEmpty()) r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("Say which way: direction TB, BT, LR or RL"));
            continue;
        }
        if (t.startsWith(QLatin1String("title"), Qt::CaseInsensitive) && (t.size() == 5 || t[5].isSpace() || t[5] == QLatin1Char(':'))) {
            int p = 5;
            if (p < t.size() && t[p] == QLatin1Char(':')) ++p;
            p = skipSpaces(t, p);
            title = cleanLabel(t.mid(p));
            titleLine = ln;
            titleFrom = c0 + p;
            titleTo = c0 + int(t.size());
            continue;
        }
        if (wl == QLatin1String("namespace")) {
            QString rest = t.mid(9).trimmed();
            const bool opens = rest.endsWith(QLatin1Char('{'));
            if (opens) rest.chop(1);
            const QString name = classRef(rest);
            if (name.isEmpty()) {
                r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("Name the namespace, for example: namespace Apps {"));
                continue;
            }
            if (!opens) {
                nsPending = true;
                nsPendingName = name;
                continue;
            }
            nsStack << name;
            nsLines << ln;
            nsCols << c0;
            continue;
        }
        if (wl == QLatin1String("class")) {
            const int p0 = skipSpaces(t, 5);
            const int brace = findOutside(t, QLatin1Char('{'), p0);
            const int end = brace >= 0 ? trimEnd(t, brace) : int(t.size());
            int q = p0;
            QString name;
            if (q < end && t[q] == QLatin1Char('`')) {
                const int e = int(t.indexOf(QLatin1Char('`'), q + 1));
                if (e < 0 || e >= end) {
                    r.diagnostics << mistake(ln, c0 + q, end - q, QObject::tr("The name starts with ` but never ends. Add ` after it."));
                    continue;
                }
                name = t.mid(q + 1, e - q - 1);
                q = e + 1;
            } else {
                while (q < end && !t[q].isSpace() && t[q] != QLatin1Char('~') && t[q] != QLatin1Char('[') && !at(t, q, QLatin1String(":::"))) ++q;
                name = t.mid(p0, q - p0);
            }
            if (name.isEmpty()) {
                r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("Name the class, for example: class Whiteboard"));
                continue;
            }
            QString generic;
            if (q < end && t[q] == QLatin1Char('~')) {
                int g2 = q + 1;
                int last = -1;
                while (g2 < end && t[g2] != QLatin1Char('[') && !at(t, g2, QLatin1String(":::"))) {
                    if (t[g2] == QLatin1Char('~')) last = g2;
                    ++g2;
                }
                if (last < 0) {
                    r.diagnostics << mistake(ln, c0 + q, end - q, QObject::tr("The type starts with ~ but never ends. Add ~ after it: class Box~T~"));
                    continue;
                }
                generic = t.mid(q + 1, last - q - 1);
                q = last + 1;
            }
            QString label;
            int lf = -1, lt = -1;
            if (q < end && t[q] == QLatin1Char('[')) {
                const int close = int(t.indexOf(QLatin1Char(']'), q));
                if (close < 0 || close >= end) {
                    r.diagnostics << mistake(ln, c0 + q, end - q, QObject::tr("The label starts with [ but never ends. Add ] after it: class Board[\"A board\"]"));
                    continue;
                }
                lf = skipSpaces(t, q + 1);
                lt = trimEnd(t, close);
                label = cleanLabel(t.mid(lf, lt - lf));
                q = close + 1;
            }
            QString cssName;
            q = skipSpaces(t, q);
            if (at(t, q, QLatin1String(":::"))) {
                int e = q + 3;
                while (e < end && !t[e].isSpace()) ++e;
                cssName = t.mid(q + 3, e - q - 3);
                q = skipSpaces(t, e);
            }
            if (q < end) r.diagnostics << warning(ln, c0 + q, end - q, QObject::tr("Skipped: words after the class name that Whiteboard doesn’t know."));
            const int ci = classFor(name, ln);
            if (ci < 0) continue;
            ClassBox &c = classes[ci];
            if (!generic.isEmpty()) c.generic = generic;
            if (!label.isEmpty()) {
                c.label = label;
                c.labelFrom = c0 + lf;
                c.labelTo = c0 + lt;
            }
            if (!cssName.isEmpty()) c.css << cssName;
            if (c.ns.isEmpty()) c.ns = nsStack.join(QLatin1Char('/'));
            c.line = ln;
            if (brace >= 0) {
                const int close = int(t.lastIndexOf(QLatin1Char('}')));
                if (close > brace) {
                    addMember(c, t.mid(brace + 1, close - brace - 1));
                } else {
                    const QString inl = t.mid(brace + 1).trimmed();
                    if (!inl.isEmpty()) addMember(c, inl);
                    inBody = ci;
                    bodyLine = ln;
                    bodyCol = c0;
                }
            }
            continue;
        }
        if (wl == QLatin1String("note")) {
            int p = skipSpaces(t, 4);
            int target = -1;
            if (head(t.mid(p)).toLower() == QLatin1String("for")) {
                p = skipSpaces(t, p + 3);
                const QString name = head(t.mid(p));
                if (name.isEmpty()) {
                    r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("Name the class, for example: note for Board \"Saved as .fxboard\""));
                    continue;
                }
                target = classFor(classRef(name), ln);
                p = skipSpaces(t, p + int(name.size()));
            }
            if (p >= t.size() || t[p] != QLatin1Char('"')) {
                r.diagnostics << mistake(ln, c0 + p, int(t.size()) - p, QObject::tr("The note’s words go in quotes: note \"Saved as .fxboard\""));
                continue;
            }
            const int close = int(t.lastIndexOf(QLatin1Char('"')));
            if (close <= p) {
                r.diagnostics << mistake(ln, c0 + p, int(t.size()) - p, QObject::tr("The quote never ends. Add \" after the words."));
                continue;
            }
            if (notes.size() < kMaxBoxes) notes << BoxNote{cleanLabel(t.mid(p + 1, close - p - 1)), target, ln, c0 + p, c0 + close + 1};
            continue;
        }
        if (wl == QLatin1String("classdef")) {
            const int p = skipSpaces(t, 8);
            const QString names = head(t.mid(p));
            const Css c = readCss(t.mid(p + names.size()));
            styleWarn(c, ln, c0, int(t.size()));
            for (const QString &n : names.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
                classDefs[n.trimmed()].merge(c);
                classDefSpan.insert(n.trimmed(), qMakePair(ln, c0));
            }
            continue;
        }
        if (wl == QLatin1String("cssclass")) {
            const int a = int(t.indexOf(QLatin1Char('"'))), b = a >= 0 ? int(t.indexOf(QLatin1Char('"'), a + 1)) : -1;
            if (a < 0 || b < 0) {
                r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("Put the classes in quotes: cssClass \"Board,Shape\" highlighted"));
                continue;
            }
            const QString style = t.mid(b + 1).trimmed();
            for (const QString &n : t.mid(a + 1, b - a - 1).split(QLatin1Char(','), Qt::SkipEmptyParts)) {
                const int ci = classFor(n.trimmed(), ln);
                if (ci >= 0) classes[ci].css << style;
            }
            continue;
        }
        if (wl == QLatin1String("style")) {
            const int p = skipSpaces(t, 5);
            const QString name = head(t.mid(p));
            const Css c = readCss(t.mid(p + name.size()));
            styleWarn(c, ln, c0, int(t.size()));
            const int ci = name.isEmpty() ? -1 : classFor(name, ln);
            if (ci >= 0) classes[ci].style.merge(c);
            continue;
        }
        if (wl == QLatin1String("click") || wl == QLatin1String("link") || wl == QLatin1String("callback")) {
            r.diagnostics << warning(ln, c0, int(t.size()), linksSkipped());
            continue;
        }
        if (t.startsWith(QLatin1String("<<"))) {
            const int e = int(t.indexOf(QLatin1String(">>")));
            const QString name = e > 0 ? classRef(t.mid(e + 2)) : QString();
            if (e < 0 || name.isEmpty()) {
                r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("Write the annotation and the class: <<interface>> Shape"));
                continue;
            }
            const int ci = classFor(name, ln);
            if (ci >= 0) classes[ci].annotation = t.mid(2, e - 2).trimmed();
            continue;
        }
        // A relation: A "1" <|-- "*" B : label
        {
            int colon = -1;
            {
                bool q = false;
                for (int k = 0; k < t.size(); ++k) {
                    if (t[k] == QLatin1Char('"')) q = !q;
                    if (q || t[k] != QLatin1Char(':')) continue;
                    if (at(t, k, QLatin1String(":::"))) { k += 2; continue; }
                    colon = k;
                    break;
                }
            }
            const QString part = colon >= 0 ? t.left(colon) : t;
            int k = -1;
            {
                bool q = false;
                for (int j = 0; j + 1 < part.size(); ++j) {
                    if (part[j] == QLatin1Char('"')) q = !q;
                    if (q) continue;
                    if ((part[j] == QLatin1Char('-') && part[j + 1] == QLatin1Char('-')) || (part[j] == QLatin1Char('.') && part[j + 1] == QLatin1Char('.'))) {
                        k = j;
                        break;
                    }
                }
            }
            if (k >= 0) {
                ClassRel rel;
                rel.dashed = part[k] == QLatin1Char('.');
                int ls = k;
                QString left, right;
                if (at(part, k - 2, QLatin1String("<|")) || at(part, k - 2, QLatin1String("()"))) { left = part.mid(k - 2, 2); ls = k - 2; }
                else if (k >= 1 && (part[k - 1] == QLatin1Char('*') || part[k - 1] == QLatin1Char('<'))) { left = part.mid(k - 1, 1); ls = k - 1; }
                else if (k >= 1 && part[k - 1] == QLatin1Char('o') && (k < 2 || part[k - 2].isSpace() || part[k - 2] == QLatin1Char('"'))) { left = QStringLiteral("o"); ls = k - 1; }
                int re = k + 2;
                if (at(part, re, QLatin1String("|>")) || at(part, re, QLatin1String("()"))) { right = part.mid(re, 2); re += 2; }
                else if (re < part.size() && (part[re] == QLatin1Char('*') || part[re] == QLatin1Char('>'))) { right = part.mid(re, 1); re += 1; }
                else if (re < part.size() && part[re] == QLatin1Char('o') && (re + 1 >= part.size() || part[re + 1].isSpace() || part[re + 1] == QLatin1Char('"'))) { right = QStringLiteral("o"); re += 1; }
                QString a = part.left(ls).trimmed(), b = part.mid(re).trimmed();
                if (a.endsWith(QLatin1Char('"'))) {
                    const int q = int(a.lastIndexOf(QLatin1Char('"'), a.size() - 2));
                    if (q >= 0) {
                        rel.cardA = a.mid(q + 1, a.size() - q - 2);
                        a = a.left(q).trimmed();
                    }
                }
                if (b.startsWith(QLatin1Char('"'))) {
                    const int q = int(b.indexOf(QLatin1Char('"'), 1));
                    if (q > 0) {
                        rel.cardB = b.mid(1, q - 1);
                        b = b.mid(q + 1).trimmed();
                    }
                }
                const QString ida = classRef(a), idb = classRef(b);
                if (ida.isEmpty() || idb.isEmpty()) {
                    r.diagnostics << mistake(ln, c0 + k, 2, QObject::tr("The relation needs a class on both sides, for example: Shape <|-- Sticky"));
                    continue;
                }
                if ((!a.startsWith(QLatin1Char('`')) && !plainName(ida)) || (!b.startsWith(QLatin1Char('`')) && !plainName(idb))) {
                    r.diagnostics << mistake(ln, c0, int(part.size()), QObject::tr("A class name can’t have spaces here. Write it as one word, or in backticks: `Sticky note`"));
                    continue;
                }
                if (rels.size() >= kMaxLinks) {
                    if (!full) r.diagnostics << warning(ln, 0, 0, QObject::tr("Only the first %1 relations are drawn.").arg(kMaxLinks));
                    full = true;
                    continue;
                }
                rel.a = classFor(ida, ln);
                rel.b = classFor(idb, ln);
                if (rel.a < 0 || rel.b < 0) continue;
                QString ga, gb;
                classRef(a, &ga);
                classRef(b, &gb);
                if (!ga.isEmpty() && classes[rel.a].generic.isEmpty()) classes[rel.a].generic = ga;
                if (!gb.isEmpty() && classes[rel.b].generic.isEmpty()) classes[rel.b].generic = gb;
                rel.headA = headFor(left);
                rel.headB = headFor(right);
                rel.line = ln;
                if (colon >= 0) {
                    const int lf = skipSpaces(t, colon + 1);
                    rel.label = cleanLabel(t.mid(lf));
                    if (lf < t.size()) {
                        rel.labelFrom = c0 + lf;
                        rel.labelTo = c0 + int(t.size());
                    }
                }
                rels << rel;
                continue;
            }
            // Name : member
            if (colon > 0 && !at(t, colon, QLatin1String(":::"))) {
                const QString name = classRef(t.left(colon));
                if (plainName(name)) {
                    const int ci = classFor(name, ln);
                    if (ci >= 0) addMember(classes[ci], t.mid(colon + 1));
                    continue;
                }
            }
        }
        // A class on its own: Name, Name~T~, Name:::style
        {
            QString generic;
            const QString name = classRef(t, &generic);
            if (plainName(name) && !t.contains(QLatin1Char(' '))) {
                const int ci = classFor(name, ln);
                if (ci >= 0) {
                    if (!generic.isEmpty()) classes[ci].generic = generic;
                    const int css = int(t.indexOf(QLatin1String(":::")));
                    if (css >= 0) classes[ci].css << t.mid(css + 3).trimmed();
                }
                continue;
            }
        }
        r.diagnostics << warning(ln, c0, int(t.size()), QObject::tr("Skipped: Whiteboard doesn’t know this line. A relation looks like Shape <|-- Sticky"));
    }
    if (inBody >= 0)
        r.diagnostics << mistake(bodyLine, bodyCol, 0, QObject::tr("The body of %1 never ends. Add } after its last member.").arg(classes[inBody].id));
    for (int k = 0; k < nsStack.size(); ++k)
        r.diagnostics << mistake(nsLines[k], nsCols[k], 9, QObject::tr("The namespace %1 is never closed. Add } after its last class.").arg(nsStack[k]));

    // ---- layout ----
    QList<Layout::Node> nodes;
    QList<Layout::Edge> edges;
    QList<ClassGeom> geoms;
    for (const ClassBox &c : std::as_const(classes)) {
        geoms << classGeom(c, o);
        nodes << Layout::Node{QStringLiteral("n:") + c.id, geoms.last().size, c.ns};
    }
    QList<QSizeF> noteSizes;
    for (int k = 0; k < notes.size(); ++k) {
        noteSizes << fitLabel(notes[k].text, o, kWords, QSizeF(120, 44), 220);
        const QString cluster = notes[k].target >= 0 ? classes[notes[k].target].ns : QString();
        nodes << Layout::Node{QStringLiteral("note:%1").arg(k), noteSizes.last(), cluster};
        if (notes[k].target >= 0) edges << Layout::Edge{QStringLiteral("note:%1").arg(k), QStringLiteral("n:") + classes[notes[k].target].id, QSizeF(), 1};
    }
    for (const ClassRel &rel : std::as_const(rels)) {
        const QString a = QStringLiteral("n:") + classes[rel.a].id, b = QStringLiteral("n:") + classes[rel.b].id;
        QSizeF ls = rel.label.isEmpty() ? QSizeF() : textSize(rel.label, kSmall, o) + QSizeF(10, 4);
        // Room for the numbers at the ends, and for the heads
        if (!rel.cardA.isEmpty() || !rel.cardB.isEmpty()) ls += QSizeF(40, 2 * textSize(QStringLiteral("1"), kSmall, o).height());
        // Parents and wholes go above: the end with a triangle or diamond leads
        const bool flip = rel.headA.isEmpty() && (rel.headB.startsWith(QLatin1String("triangle")) || rel.headB.startsWith(QLatin1String("diamond")));
        edges << Layout::Edge{flip ? b : a, flip ? a : b, ls, 1};
    }
    const Layout::Result lay = Layout::layered(nodes, edges, dir, 84, 56);

    // Namespaces under everything
    {
        QStringList names = lay.clusters.keys();
        std::sort(names.begin(), names.end(), [](const QString &a, const QString &b) { return a.count(QLatin1Char('/')) < b.count(QLatin1Char('/')) || (a.count(QLatin1Char('/')) == b.count(QLatin1Char('/')) && a < b); });
        for (const QString &n : std::as_const(names)) {
            const QRectF rc = lay.clusters.value(n);
            const QString key = QStringLiteral("ns:") + n;
            Item it = box(Type::Rect, key, rc);
            it.e.dash = Dash::Dashed;
            it.e.width = 1.5;
            it.e.stroke = muted();
            it.groupKey = key;
            r.items << it;
            Item t = words(key + QStringLiteral("/label"), rc.topLeft() + QPointF(14, 9), n.section(QLatin1Char('/'), -1), o, kLabel);
            t.groupKey = key;
            r.items << t;
        }
    }
    QList<Item> boxesOut, linksOut;
    for (int ci = 0; ci < classes.size(); ++ci) {
        const ClassBox &c = classes[ci];
        const ClassGeom &g = geoms[ci];
        const QString key = QStringLiteral("n:") + c.id;
        const QRectF rc = lay.boxes.value(key, QRectF(QPointF(0, 0), g.size));
        Item b = box(Type::Rect, key, rc);
        for (const QString &cl : c.css)
            if (classDefs.contains(cl)) applyCss(b, classDefs.value(cl));
        if (classDefs.contains(QStringLiteral("default")) && c.css.isEmpty()) applyCss(b, classDefs.value(QStringLiteral("default")));
        applyCss(b, c.style);
        b.groupKey = key;
        b.line = c.line;
        b.lines = c.lines;
        boxesOut << b;
        qreal yy = rc.top() + 8;
        if (!c.annotation.isEmpty()) {
            const QString ann = QStringLiteral("«%1»").arg(c.annotation);
            const qreal w = textSize(ann, kSmall, o).width();
            Item a = words(key + QStringLiteral("/annotation"), QPointF(rc.center().x() - w / 2, yy), ann, o, kSmall);
            a.groupKey = key;
            a.line = c.line;
            a.lines << c.line;
            boxesOut << a;
            yy += g.annH;
        }
        const QString name = classTitle(c);
        const qreal nw = textSize(name, kLabel, o).width();
        Item nm = words(key + QStringLiteral("/name"), QPointF(rc.center().x() - nw / 2, yy), name, o, kLabel);
        nm.groupKey = key;
        nm.line = c.line;
        nm.lines = c.lines;
        nm.labelFrom = c.labelFrom;
        nm.labelTo = c.labelTo;
        boxesOut << nm;
        const qreal d1 = rc.top() + g.headH, d2 = d1 + g.attrH;
        Item l1 = line(key + QStringLiteral("/div1"), {rc.left(), d1}, {rc.right(), d1});
        Item l2 = line(key + QStringLiteral("/div2"), {rc.left(), d2}, {rc.right(), d2});
        l1.e.width = l2.e.width = 1.5;
        l1.e.stroke = l2.e.stroke = b.e.stroke;
        l1.groupKey = l2.groupKey = key;
        l1.styled = l2.styled = b.styled;
        boxesOut << l1 << l2;
        if (!c.attrs.isEmpty()) {
            Item a = words(key + QStringLiteral("/attributes"), QPointF(rc.left() + 14, d1 + 7), c.attrs.join(QLatin1Char('\n')), o, kWords);
            a.groupKey = key;
            boxesOut << a;
        }
        if (!c.methods.isEmpty()) {
            Item mth = words(key + QStringLiteral("/methods"), QPointF(rc.left() + 14, d2 + 7), c.methods.join(QLatin1Char('\n')), o, kWords);
            mth.groupKey = key;
            boxesOut << mth;
        }
    }
    QHash<QString, int> keysUsed;
    for (int k = 0; k < notes.size(); ++k) {
        const QString key = QStringLiteral("note:%1").arg(k);
        Item it = box(Type::Rect, key, lay.boxes.value(key, QRectF(QPointF(0, 0), noteSizes[k])), notes[k].text, kWords);
        it.e.fillKind = Fill::Solid;
        it.e.fill = noteFill();
        it.line = notes[k].line;
        it.lines << notes[k].line;
        it.labelFrom = notes[k].from;
        it.labelTo = notes[k].to;
        boxesOut << it;
        if (notes[k].target >= 0) {
            Item e = arrow(QStringLiteral("e:%1>%2#0").arg(key, classes[notes[k].target].id), key, QStringLiteral("n:") + classes[notes[k].target].id, QString(), false);
            e.e.dash = Dash::Dashed;
            e.e.width = 1.5;
            e.line = notes[k].line;
            e.lines << notes[k].line;
            linksOut << e;
        }
    }
    for (const ClassRel &rel : std::as_const(rels)) {
        const QString a = QStringLiteral("n:") + classes[rel.a].id, b = QStringLiteral("n:") + classes[rel.b].id;
        const QString pair = classes[rel.a].id + QLatin1Char('>') + classes[rel.b].id;
        const QString key = QStringLiteral("e:%1#%2").arg(pair).arg(keysUsed[pair]++);
        Item e = arrow(key, a, b, rel.label, !rel.headA.isEmpty() || !rel.headB.isEmpty());
        e.e.headStart = rel.headA.isEmpty() && rel.headB.isEmpty() ? QString() : (rel.headA.isEmpty() ? QStringLiteral("none") : rel.headA);
        e.e.headEnd = rel.headA.isEmpty() && rel.headB.isEmpty() ? QString() : (rel.headB.isEmpty() ? QStringLiteral("none") : rel.headB);
        e.e.dash = rel.dashed ? Dash::Dashed : Dash::Solid;
        e.line = rel.line;
        e.lines << rel.line;
        e.labelFrom = rel.labelFrom;
        e.labelTo = rel.labelTo;
        e.groupKey = key;
        linksOut << e;
    }
    placeLinks(linksOut, lay.boxes, dir);
    // The numbers at the ends, once the ends are known
    QList<Item> cards;
    for (int k = 0, ri = 0; k < linksOut.size() && ri < rels.size(); ++k) {
        const Item e = linksOut[k];
        if (e.joinFrom.startsWith(QLatin1String("note:"))) continue;
        const ClassRel &rel = rels[ri++];
        if (!rel.cardA.isEmpty()) {
            Item w = endWords(e.key + QStringLiteral("/from"), rel.cardA, lay.boxes.value(e.joinFrom), e.fromAt, o);
            w.groupKey = e.key;
            w.line = rel.line;
            cards << w;
        }
        if (!rel.cardB.isEmpty()) {
            Item w = endWords(e.key + QStringLiteral("/to"), rel.cardB, lay.boxes.value(e.joinTo), e.toAt, o);
            w.groupKey = e.key;
            w.line = rel.line;
            cards << w;
        }
    }
    linksOut << cards;
    r.items << boxesOut << linksOut;
    QStringList parts{counted(int(classes.size()), QObject::tr("class"), QObject::tr("classes")), counted(int(rels.size()), QObject::tr("relation"), QObject::tr("relations"))};
    if (!notes.isEmpty()) parts << counted(int(notes.size()), QObject::tr("note"), QObject::tr("notes"));
    r.summary = parts.join(QStringLiteral(" · "));
    Q_UNUSED(classDefSpan);
    addTitle(r, s, title, titleLine, titleFrom, titleTo, o);
    capDiagnostics(r);
    return r;
}

QString templateClass()
{
    return QStringLiteral(
        "classDiagram\n"
        "    direction TB\n"
        "    class Board {\n"
        "        +String name\n"
        "        +List~Element~ elements\n"
        "        +add(Element e) int\n"
        "        +save(path) bool\n"
        "    }\n"
        "    class Element {\n"
        "        <<abstract>>\n"
        "        +int id\n"
        "        +QRectF box\n"
        "        +draw(Painter p)*\n"
        "    }\n"
        "    class Sticky {\n"
        "        +String words\n"
        "    }\n"
        "    class Arrow {\n"
        "        +Element from\n"
        "        +Element to\n"
        "    }\n"
        "    Board \"1\" *-- \"*\" Element : holds\n"
        "    Element <|-- Sticky\n"
        "    Element <|-- Arrow\n"
        "    Arrow ..> Element : joins\n"
        "    note for Board \"Saved as .fxboard\"\n"
        "    classDef core fill:#E9D5FF\n"
        "    class Board:::core\n");
}

// ============================== Entity relationship ==============================

namespace
{
struct ErAttr {
    QString type, name, keys, comment;
    int line = -1;
    int typeFrom = -1, typeTo = -1, nameFrom = -1, nameTo = -1, commentFrom = -1, commentTo = -1;
};

struct Entity {
    QString id, label;
    QList<ErAttr> attrs;
    int line = -1, labelFrom = -1, labelTo = -1;
    QList<int> lines;
    QStringList css;
    Css style;
};

struct ErRel {
    int a = -1, b = -1;
    QString headA, headB, label;
    bool dashed = false;
    int line = -1, labelFrom = -1, labelTo = -1;
};

QString erEnd(const QString &tok)
{
    if (tok == QLatin1String("||")) return QStringLiteral("one");
    if (tok == QLatin1String("|o") || tok == QLatin1String("o|")) return QStringLiteral("zeroOrOne");
    if (tok == QLatin1String("}|") || tok == QLatin1String("|{")) return QStringLiteral("oneOrMore");
    if (tok == QLatin1String("}o") || tok == QLatin1String("o{")) return QStringLiteral("zeroOrMore");
    return {};
}

QString erWords(const QString &phrase)
{
    const QString p = phrase.simplified().toLower();
    if (p == QLatin1String("only one") || p == QLatin1String("1") || p == QLatin1String("exactly one")) return QStringLiteral("one");
    if (p == QLatin1String("one or zero") || p == QLatin1String("zero or one")) return QStringLiteral("zeroOrOne");
    if (p == QLatin1String("one or more") || p == QLatin1String("one or many") || p == QLatin1String("many(1)") || p == QLatin1String("1+"))
        return QStringLiteral("oneOrMore");
    if (p == QLatin1String("zero or more") || p == QLatin1String("zero or many") || p == QLatin1String("many(0)") || p == QLatin1String("0+"))
        return QStringLiteral("zeroOrMore");
    return {};
}

// An entity reference: NAME, "Long name", NAME[Alias], NAME["Alias"], NAME:::style
struct ErRef {
    QString id, alias, css;
    int aliasFrom = -1, aliasTo = -1;
    bool ok = false;
};

ErRef erRef(const QString &t, int from, int to)
{
    ErRef out;
    int p = skipSpaces(t, from);
    to = trimEnd(t, to);
    if (p >= to) return out;
    int q = p;
    if (t[p] == QLatin1Char('"')) {
        const int e = int(t.indexOf(QLatin1Char('"'), p + 1));
        if (e < 0 || e >= to) return out;
        out.id = t.mid(p + 1, e - p - 1);
        q = e + 1;
    } else {
        while (q < to && !t[q].isSpace() && t[q] != QLatin1Char('[') && !at(t, q, QLatin1String(":::"))) ++q;
        out.id = t.mid(p, q - p);
    }
    if (q < to && t[q] == QLatin1Char('[')) {
        const int e = int(t.indexOf(QLatin1Char(']'), q));
        if (e < 0 || e >= to) return out;
        out.aliasFrom = skipSpaces(t, q + 1);
        out.aliasTo = trimEnd(t, e);
        out.alias = cleanLabel(t.mid(out.aliasFrom, out.aliasTo - out.aliasFrom));
        q = e + 1;
    }
    if (at(t, q, QLatin1String(":::"))) {
        int e = q + 3;
        while (e < to && !t[e].isSpace()) ++e;
        out.css = t.mid(q + 3, e - q - 3);
        q = e;
    }
    out.ok = !out.id.isEmpty() && skipSpaces(t, q) >= to;
    return out;
}

struct ErGeom {
    qreal headH = 0, rowH = 0;
    qreal colX[4] = {0, 0, 0, 0}, colW[4] = {0, 0, 0, 0};
    QSizeF size;
};

QString cell(const ErAttr &a, int k)
{
    switch (k) {
    case 0: return a.type;
    case 1: return a.name;
    case 2: return a.keys;
    default: return a.comment;
    }
}

ErGeom erGeom(const Entity &e, const Options &o)
{
    ErGeom g;
    const QSizeF name = textSize(e.label, kLabel, o);
    g.headH = name.height() + 16;
    g.rowH = textSize(QStringLiteral("Ag"), kWords, o).height() + 8;
    for (const ErAttr &a : e.attrs)
        for (int k = 0; k < 4; ++k) {
            const QString c = cell(a, k);
            if (!c.isEmpty()) g.colW[k] = std::max(g.colW[k], textSize(c, kWords, o).width());
        }
    qreal x = 0;
    for (int k = 0; k < 4; ++k) {
        g.colX[k] = x;
        if (g.colW[k] > 0) x += g.colW[k] + 24;
    }
    const qreal w = std::max({name.width() + 44, x + 4, 150.0});
    g.size = QSizeF(w, g.headH + (e.attrs.isEmpty() ? 0 : e.attrs.size() * g.rowH + 10));
    return g;
}
}

Result readER(const Source &s, const Options &o)
{
    Result r;
    Direction dir = Direction::TB;
    QList<Entity> ents;
    QHash<QString, int> byId;
    QList<ErRel> rels;
    QHash<QString, Css> classDefs;
    bool full = false;
    QString title;
    int titleLine = -1, titleFrom = -1, titleTo = -1;

    auto entityFor = [&](const ErRef &ref, int ln, int c0) -> int {
        const auto it = byId.constFind(ref.id);
        int ei = -1;
        if (it != byId.constEnd()) {
            ei = *it;
            QList<int> &ls = ents[ei].lines;
            if (ls.isEmpty() || ls.last() != ln) ls << ln;
        } else {
            if (ents.size() >= kMaxBoxes) {
                if (!full) r.diagnostics << warning(ln, 0, 0, QObject::tr("Only the first %1 entities are drawn.").arg(kMaxBoxes));
                full = true;
                return -1;
            }
            Entity e;
            e.id = ref.id;
            e.label = ref.id;
            e.line = ln;
            e.lines << ln;
            byId.insert(ref.id, int(ents.size()));
            ents << e;
            ei = int(ents.size()) - 1;
        }
        if (!ref.alias.isEmpty()) {
            ents[ei].label = ref.alias;
            ents[ei].labelFrom = c0 + ref.aliasFrom;
            ents[ei].labelTo = c0 + ref.aliasTo;
        }
        if (!ref.css.isEmpty()) ents[ei].css << ref.css;
        return ei;
    };
    // Attributes on one line: type name [PK, FK, UK] ["comment"] …
    auto readAttrsLine = [&](int ei, const QString &t, int c0, int ln, int from, int to) -> bool {
        struct Tok { QString t; int a, b; };
        QList<Tok> toks;
        int p = from;
        while (true) {
            p = skipSpaces(t, p);
            if (p >= to) break;
            if (t[p] == QLatin1Char(',')) { ++p; continue; }
            if (t[p] == QLatin1Char('"')) {
                const int e = int(t.indexOf(QLatin1Char('"'), p + 1));
                if (e < 0 || e >= to) {
                    r.diagnostics << mistake(ln, c0 + p, to - p, QObject::tr("The comment’s quote never ends. Add \" after it."));
                    return false;
                }
                toks << Tok{t.mid(p, e - p + 1), p, e + 1};
                p = e + 1;
                continue;
            }
            int e = p;
            while (e < to && !t[e].isSpace() && t[e] != QLatin1Char(',') && t[e] != QLatin1Char('"')) ++e;
            toks << Tok{t.mid(p, e - p), p, e};
            p = e;
        }
        auto isKey = [](const QString &k) { const QString u = k.toUpper(); return u == QLatin1String("PK") || u == QLatin1String("FK") || u == QLatin1String("UK"); };
        int k = 0;
        while (k < toks.size()) {
            if (toks[k].t.startsWith(QLatin1Char('"'))) {
                r.diagnostics << mistake(ln, c0 + toks[k].a, toks[k].b - toks[k].a, QObject::tr("A comment goes after an attribute: string name PK \"the comment\""));
                return false;
            }
            if (k + 1 >= toks.size() || toks[k + 1].t.startsWith(QLatin1Char('"'))) {
                r.diagnostics << mistake(ln, c0 + toks[k].a, toks[k].b - toks[k].a, QObject::tr("An attribute needs a type and a name, for example: string name"));
                return false;
            }
            ErAttr a;
            a.line = ln;
            a.type = generics(toks[k].t);
            a.typeFrom = c0 + toks[k].a;
            a.typeTo = c0 + toks[k].b;
            a.name = toks[k + 1].t;
            a.nameFrom = c0 + toks[k + 1].a;
            a.nameTo = c0 + toks[k + 1].b;
            k += 2;
            QStringList keys;
            while (k < toks.size() && isKey(toks[k].t)) keys << toks[k++].t.toUpper();
            a.keys = keys.join(QStringLiteral(", "));
            if (k < toks.size() && toks[k].t.startsWith(QLatin1Char('"'))) {
                a.comment = toks[k].t.mid(1, toks[k].t.size() - 2);
                a.commentFrom = c0 + toks[k].a;
                a.commentTo = c0 + toks[k].b;
                ++k;
            }
            if (ents[ei].attrs.size() < 300) ents[ei].attrs << a;
        }
        return true;
    };

    int inBody = -1, bodyLine = -1, bodyCol = 0;
    for (int i = s.header + 1; i < s.count(); ++i) {
        const Line L = lineAt(s, i);
        const QString &t = L.t;
        if (t.isEmpty()) continue;
        const int c0 = L.col, ln = L.line;
        if (inBody >= 0) {
            const int close = findOutside(t, QLatin1Char('}'));
            readAttrsLine(inBody, t, c0, ln, 0, close >= 0 ? close : int(t.size()));
            ents[inBody].lines << ln;
            if (close >= 0) inBody = -1;
            continue;
        }
        if (skipAccessibility(s, i, t)) continue;
        const QString wl = head(t).toLower();
        if (wl == QLatin1String("direction")) {
            const QString d = t.mid(9).trimmed();
            dir = Layout::directionFrom(d, dir);
            if (d.isEmpty()) r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("Say which way: direction TB, BT, LR or RL"));
            continue;
        }
        if (t.startsWith(QLatin1String("title"), Qt::CaseInsensitive) && (t.size() == 5 || t[5].isSpace() || t[5] == QLatin1Char(':'))) {
            int p = 5;
            if (p < t.size() && t[p] == QLatin1Char(':')) ++p;
            p = skipSpaces(t, p);
            title = cleanLabel(t.mid(p));
            titleLine = ln;
            titleFrom = c0 + p;
            titleTo = c0 + int(t.size());
            continue;
        }
        if (wl == QLatin1String("classdef")) {
            const int p = skipSpaces(t, 8);
            const QString names = head(t.mid(p));
            const Css c = readCss(t.mid(p + names.size()));
            if (!c.unknown.isEmpty())
                r.diagnostics << warning(ln, c0, int(t.size()), QObject::tr("Skipped: Whiteboard draws only fill, stroke, stroke-width and stroke-dasharray (not %1).").arg(c.unknown.join(QStringLiteral(", "))));
            for (const QString &n : names.split(QLatin1Char(','), Qt::SkipEmptyParts)) classDefs[n.trimmed()].merge(c);
            continue;
        }
        if (wl == QLatin1String("style")) {
            const int p = skipSpaces(t, 5);
            const QString names = head(t.mid(p));
            const Css c = readCss(t.mid(p + names.size()));
            if (!c.unknown.isEmpty())
                r.diagnostics << warning(ln, c0, int(t.size()), QObject::tr("Skipped: Whiteboard draws only fill, stroke, stroke-width and stroke-dasharray (not %1).").arg(c.unknown.join(QStringLiteral(", "))));
            for (const QString &n : names.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
                ErRef ref;
                ref.id = n.trimmed();
                const int ei = entityFor(ref, ln, c0);
                if (ei >= 0) ents[ei].style.merge(c);
            }
            continue;
        }
        if (wl == QLatin1String("class")) {
            const QStringList parts = t.mid(5).simplified().split(QLatin1Char(' '));
            if (parts.size() < 2) {
                r.diagnostics << mistake(ln, c0, int(t.size()), QObject::tr("Write the entities and the style: class CUSTOMER,ORDER highlighted"));
                continue;
            }
            for (const QString &n : parts[0].split(QLatin1Char(','), Qt::SkipEmptyParts)) {
                ErRef ref;
                ref.id = n.trimmed();
                const int ei = entityFor(ref, ln, c0);
                if (ei >= 0) ents[ei].css << parts[1];
            }
            continue;
        }
        if (wl == QLatin1String("click") || wl == QLatin1String("link") || wl == QLatin1String("callback")) {
            r.diagnostics << warning(ln, c0, int(t.size()), linksSkipped());
            continue;
        }
        // A relationship: A ||--o{ B : label, or A one or more to zero or more B : label
        const int colon = findOutside(t, QLatin1Char(':'));
        const int partEnd = colon >= 0 ? colon : int(t.size());
        int k = -1;
        {
            bool q = false;
            for (int j = 0; j + 1 < partEnd; ++j) {
                if (t[j] == QLatin1Char('"')) q = !q;
                if (q) continue;
                if ((t[j] == QLatin1Char('-') && t[j + 1] == QLatin1Char('-')) || (t[j] == QLatin1Char('.') && t[j + 1] == QLatin1Char('.'))) {
                    k = j;
                    break;
                }
            }
        }
        ErRel rel;
        int ea = -1, eb = -1;
        bool isRel = false;
        if (k >= 0) {
            isRel = true;
            const QString l = k >= 2 ? t.mid(k - 2, 2) : QString(), rt = t.mid(k + 2, 2);
            static const QStringList leftEnds = {QStringLiteral("|o"), QStringLiteral("||"), QStringLiteral("}o"), QStringLiteral("}|")};
            static const QStringList rightEnds = {QStringLiteral("o|"), QStringLiteral("||"), QStringLiteral("o{"), QStringLiteral("|{")};
            rel.headA = leftEnds.contains(l) ? erEnd(l) : QString();
            rel.headB = rightEnds.contains(rt) ? erEnd(rt) : QString();
            rel.dashed = t[k] == QLatin1Char('.');
            if (rel.headA.isEmpty() || rel.headB.isEmpty()) {
                r.diagnostics << mistake(ln, c0 + std::max(0, k - 2), 6,
                                         QObject::tr("Use || |o }o }| before the line and || o| o{ |{ after it, for example: BOARD ||--o{ ELEMENT : holds"));
                continue;
            }
            const ErRef A = erRef(t, 0, k - 2), B = erRef(t, k + 4, partEnd);
            if (!A.ok || !B.ok) {
                r.diagnostics << mistake(ln, c0, partEnd, QObject::tr("The relationship needs an entity on both sides, for example: BOARD ||--o{ ELEMENT : holds"));
                continue;
            }
            ea = entityFor(A, ln, c0);
            eb = entityFor(B, ln, c0);
        } else {
            // Words: A only one to zero or more B
            QList<QPair<int, int>> toks;
            int p = 0;
            while (true) {
                p = skipSpaces(t, p);
                if (p >= partEnd) break;
                int e = p;
                if (t[p] == QLatin1Char('"')) {
                    const int q = int(t.indexOf(QLatin1Char('"'), p + 1));
                    e = q < 0 || q >= partEnd ? partEnd : q + 1;
                } else {
                    while (e < partEnd && !t[e].isSpace()) ++e;
                }
                toks << qMakePair(p, e);
                p = e;
            }
            int to = -1;
            for (int j = 2; j + 2 < toks.size(); ++j)
                if (t.mid(toks[j].first, toks[j].second - toks[j].first).compare(QLatin1String("to"), Qt::CaseInsensitive) == 0) {
                    to = j;
                    break;
                }
            if (to >= 0) {
                isRel = true;
                int leftEnd = to;
                if (t.mid(toks[to - 1].first, toks[to - 1].second - toks[to - 1].first).compare(QLatin1String("optionally"), Qt::CaseInsensitive) == 0) {
                    rel.dashed = true;
                    leftEnd = to - 1;
                }
                const QString leftWords = leftEnd > 1 ? t.mid(toks[1].first, toks[leftEnd - 1].second - toks[1].first) : QString();
                const QString rightWords = t.mid(toks[to + 1].first, toks[toks.size() - 2].second - toks[to + 1].first);
                rel.headA = erWords(leftWords);
                rel.headB = erWords(rightWords);
                if (rel.headA.isEmpty() || rel.headB.isEmpty()) {
                    const bool leftBad = rel.headA.isEmpty();
                    const int a = leftBad ? toks[1].first : toks[to + 1].first, b = leftBad ? toks[std::max(1, leftEnd - 1)].second : toks[toks.size() - 2].second;
                    r.diagnostics << mistake(ln, c0 + a, b - a,
                                             QObject::tr("“%1” isn’t an amount Mermaid knows. Use only one, zero or one, one or more, or zero or more.")
                                                 .arg(leftBad ? leftWords : rightWords));
                    continue;
                }
                const ErRef A = erRef(t, toks[0].first, toks[0].second), B = erRef(t, toks.last().first, toks.last().second);
                if (!A.ok || !B.ok) {
                    r.diagnostics << mistake(ln, c0, partEnd, QObject::tr("The relationship needs an entity on both sides, for example: BOARD only one to zero or more ELEMENT : holds"));
                    continue;
                }
                ea = entityFor(A, ln, c0);
                eb = entityFor(B, ln, c0);
            }
        }
        if (isRel) {
            if (ea < 0 || eb < 0) continue;
            if (rels.size() >= kMaxLinks) {
                if (!full) r.diagnostics << warning(ln, 0, 0, QObject::tr("Only the first %1 relationships are drawn.").arg(kMaxLinks));
                full = true;
                continue;
            }
            rel.a = ea;
            rel.b = eb;
            rel.line = ln;
            if (colon >= 0) {
                const int lf = skipSpaces(t, colon + 1);
                rel.label = cleanLabel(t.mid(lf));
                if (lf < t.size()) {
                    rel.labelFrom = c0 + lf;
                    rel.labelTo = c0 + int(t.size());
                }
            }
            rels << rel;
            continue;
        }
        // An entity, maybe with a body: NAME, NAME[Alias] {, NAME { string name }
        const int brace = findOutside(t, QLatin1Char('{'));
        const ErRef ref = erRef(t, 0, brace >= 0 ? brace : int(t.size()));
        if (!ref.ok) {
            if (colon >= 0 || t.contains(QLatin1Char(' ')))
                r.diagnostics << warning(ln, c0, int(t.size()), QObject::tr("Skipped: Whiteboard doesn’t know this line. A relationship looks like BOARD ||--o{ ELEMENT : holds"));
            else r.diagnostics << warning(ln, c0, int(t.size()), QObject::tr("Skipped: Whiteboard doesn’t know this line."));
            continue;
        }
        const int ei = entityFor(ref, ln, c0);
        if (ei < 0) continue;
        if (brace >= 0) {
            const int close = findOutside(t, QLatin1Char('}'), brace);
            readAttrsLine(ei, t, c0, ln, brace + 1, close >= 0 ? close : int(t.size()));
            if (close < 0) {
                inBody = ei;
                bodyLine = ln;
                bodyCol = c0;
            }
        }
    }
    if (inBody >= 0)
        r.diagnostics << mistake(bodyLine, bodyCol, 0, QObject::tr("The attributes of %1 never end. Add } after the last one.").arg(ents[inBody].id));

    // ---- layout ----
    QList<Layout::Node> nodes;
    QList<Layout::Edge> edges;
    QList<ErGeom> geoms;
    for (const Entity &e : std::as_const(ents)) {
        geoms << erGeom(e, o);
        nodes << Layout::Node{QStringLiteral("n:") + e.id, geoms.last().size, QString()};
    }
    for (const ErRel &rel : std::as_const(rels)) {
        const QSizeF ls = rel.label.isEmpty() ? QSizeF() : textSize(rel.label, kSmall, o) + QSizeF(10, 4);
        edges << Layout::Edge{QStringLiteral("n:") + ents[rel.a].id, QStringLiteral("n:") + ents[rel.b].id, ls, 1};
    }
    const Layout::Result lay = Layout::layered(nodes, edges, dir, 90, 60);
    QList<Item> boxesOut, linksOut;
    const QColor headFill = softFills().value(0);
    for (int ei = 0; ei < ents.size(); ++ei) {
        const Entity &en = ents[ei];
        const ErGeom &g = geoms[ei];
        const QString key = QStringLiteral("n:") + en.id;
        const QRectF rc = lay.boxes.value(key, QRectF(QPointF(0, 0), g.size));
        Item main = box(Type::Rect, key, rc);
        Css css;
        if (classDefs.contains(QStringLiteral("default")) && en.css.isEmpty()) css.merge(classDefs.value(QStringLiteral("default")));
        for (const QString &cl : en.css)
            if (classDefs.contains(cl)) css.merge(classDefs.value(cl));
        css.merge(en.style);
        Item hd = box(Type::Rect, key + QStringLiteral("/head"), QRectF(rc.left() + 1, rc.top() + 1, rc.width() - 2, en.attrs.isEmpty() ? rc.height() - 2 : g.headH - 1));
        hd.e.fillKind = Fill::Solid;
        hd.e.fill = css.fill.isValid() ? css.fill : headFill;
        hd.e.stroke = hd.e.fill;
        hd.e.width = 1;
        hd.styled = css.fill.isValid();
        hd.groupKey = key;
        Css outline = css;
        outline.fill = QColor();
        applyCss(main, outline);
        main.styled = css.any;
        main.groupKey = key;
        main.line = en.line;
        main.lines = en.lines;
        boxesOut << hd << main;
        const qreal nw = textSize(en.label, kLabel, o).width();
        Item nm = words(key + QStringLiteral("/name"), QPointF(rc.center().x() - nw / 2, rc.top() + 8), en.label, o, kLabel);
        nm.groupKey = key;
        nm.line = en.line;
        nm.lines = en.lines;
        nm.labelFrom = en.labelFrom;
        nm.labelTo = en.labelTo;
        boxesOut << nm;
        if (en.attrs.isEmpty()) continue;
        const qreal top = rc.top() + g.headH;
        Item dv = line(key + QStringLiteral("/div"), {rc.left(), top}, {rc.right(), top});
        dv.e.width = 1.5;
        dv.e.stroke = main.e.stroke;
        dv.styled = main.styled;
        dv.groupKey = key;
        boxesOut << dv;
        bool firstCol = true;
        for (int k = 0; k < 4; ++k) {
            if (g.colW[k] <= 0) continue;
            if (!firstCol) {
                Item cl = line(key + QStringLiteral("/col%1").arg(k), {rc.left() + g.colX[k] + 2, top}, {rc.left() + g.colX[k] + 2, rc.bottom()});
                cl.e.width = 1;
                cl.e.stroke = muted();
                cl.groupKey = key;
                boxesOut << cl;
            }
            firstCol = false;
        }
        for (int row = 0; row < en.attrs.size(); ++row) {
            const ErAttr &a = en.attrs[row];
            const qreal yy = top + 6 + row * g.rowH + 4;
            for (int k = 0; k < 4; ++k) {
                const QString c = cell(a, k);
                if (c.isEmpty()) continue;
                Item w = words(key + QStringLiteral("/r%1c%2").arg(row).arg(k), QPointF(rc.left() + g.colX[k] + 12, yy), c, o, kWords);
                w.groupKey = key;
                w.line = a.line;
                w.lines << a.line;
                if (k == 0) { w.labelFrom = a.typeFrom; w.labelTo = a.typeTo; }
                else if (k == 1) { w.labelFrom = a.nameFrom; w.labelTo = a.nameTo; }
                else if (k == 3) { w.labelFrom = a.commentFrom; w.labelTo = a.commentTo; }
                if (k == 2) w.e.stroke = muted();
                boxesOut << w;
            }
        }
    }
    QHash<QString, int> keysUsed;
    for (const ErRel &rel : std::as_const(rels)) {
        const QString pair = ents[rel.a].id + QLatin1Char('>') + ents[rel.b].id;
        const QString key = QStringLiteral("e:%1#%2").arg(pair).arg(keysUsed[pair]++);
        Item e = arrow(key, QStringLiteral("n:") + ents[rel.a].id, QStringLiteral("n:") + ents[rel.b].id, rel.label, false);
        e.e.headStart = rel.headA;
        e.e.headEnd = rel.headB;
        e.e.dash = rel.dashed ? Dash::Dashed : Dash::Solid;
        e.line = rel.line;
        e.lines << rel.line;
        e.labelFrom = rel.labelFrom;
        e.labelTo = rel.labelTo;
        linksOut << e;
    }
    placeLinks(linksOut, lay.boxes, dir);
    r.items << boxesOut << linksOut;
    r.summary = counted(int(ents.size()), QObject::tr("entity"), QObject::tr("entities")) + QStringLiteral(" · ")
        + counted(int(rels.size()), QObject::tr("relationship"), QObject::tr("relationships"));
    addTitle(r, s, title, titleLine, titleFrom, titleTo, o);
    capDiagnostics(r);
    return r;
}

QString templateER()
{
    return QStringLiteral(
        "erDiagram\n"
        "    direction LR\n"
        "    BOARD ||--o{ ELEMENT : holds\n"
        "    BOARD ||--o{ PICTURE : keeps\n"
        "    ELEMENT }o--o| PICTURE : shows\n"
        "    ELEMENT |o..o{ ELEMENT : \"joins\"\n"
        "    BOARD {\n"
        "        string name PK\n"
        "        string theme\n"
        "        datetime saved \"last save\"\n"
        "    }\n"
        "    ELEMENT {\n"
        "        int id PK\n"
        "        string board FK\n"
        "        string type \"Rect, Arrow, Sticky\"\n"
        "        string words\n"
        "    }\n"
        "    PICTURE {\n"
        "        string hash PK\n"
        "        int width\n"
        "        int height\n"
        "    }\n");
}

}
