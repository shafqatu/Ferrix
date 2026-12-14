// Waveforms (waves.h): timing diagrams from text, analog waves from settings.
#include "waves.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <cmath>

namespace Wb::Waves
{
namespace
{
QString tr(const char *s) { return QCoreApplication::translate("Whiteboard", s); }

// ---- reading the text ---------------------------------------------------------------------------

struct Lane {
    QString name;
    QString wave;
    QStringList data;
    qreal period = 1;
    qreal phase = 0;
    bool gap = false;       // {}: an empty row
    bool group = false;     // a group's name on a row of its own
};

struct Timing {
    QList<Lane> lanes;
    QString head, foot;
    int headTick = -1, footTick = -1;
    qreal hscale = 1;
    qreal steps = 0;        // the longest lane, in steps
    QString problem;
};

// WaveDrom's text is JavaScript: unquoted keys, single quotes, trailing commas
QByteArray toJson(const QString &js)
{
    QString out;
    out.reserve(js.size() + 32);
    const int n = int(js.size());
    for (int i = 0; i < n; ++i) {
        const QChar c = js[i];
        if (c == '"' || c == '\'') {
            // A string: always out in double quotes
            const QChar q = c;
            out += '"';
            for (++i; i < n && js[i] != q; ++i) {
                if (js[i] == '\\' && i + 1 < n) {
                    out += js[i];
                    out += js[++i];
                } else if (js[i] == '"') {
                    out += QStringLiteral("\\\"");
                } else {
                    out += js[i];
                }
            }
            out += '"';
            continue;
        }
        if (c == '/' && i + 1 < n && js[i + 1] == '/') {
            while (i < n && js[i] != '\n') ++i;
            continue;
        }
        if (c.isLetter() || c == '_' || c == '$') {
            // A bare word: a key when a colon follows
            int j = i;
            while (j < n && (js[j].isLetterOrNumber() || js[j] == '_' || js[j] == '$')) ++j;
            const QString word = js.mid(i, j - i);
            int k = j;
            while (k < n && js[k].isSpace()) ++k;
            if (k < n && js[k] == ':') out += '"' + word + '"';
            else out += word;
            i = j - 1;
            continue;
        }
        if (c == ',') {
            // Trailing commas go
            int k = i + 1;
            while (k < n && js[k].isSpace()) ++k;
            if (k < n && (js[k] == '}' || js[k] == ']')) continue;
        }
        out += c;
    }
    return out.toUtf8();
}

void addLanes(Timing &t, const QJsonArray &list, int depth)
{
    for (const QJsonValue &v : list) {
        if (v.isArray()) {
            const QJsonArray g = v.toArray();
            if (!g.isEmpty() && g.first().isString()) {
                Lane name;
                name.group = true;
                name.name = QString(depth * 2, ' ') + g.first().toString();
                t.lanes << name;
                QJsonArray rest = g;
                rest.removeFirst();
                addLanes(t, rest, depth + 1);
            } else {
                addLanes(t, g, depth + 1);
            }
            continue;
        }
        const QJsonObject o = v.toObject();
        Lane l;
        if (o.isEmpty()) {
            l.gap = true;
            t.lanes << l;
            continue;
        }
        l.name = QString(depth * 2, ' ') + o.value("name").toString();
        l.wave = o.value("wave").toString();
        const QJsonValue data = o.value("data");
        if (data.isArray())
            for (const QJsonValue &d : data.toArray()) l.data << (d.isString() ? d.toString() : d.toVariant().toString());
        else if (data.isString())
            l.data = data.toString().split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        l.period = std::clamp(o.value("period").toDouble(1), 0.25, 16.0);
        l.phase = std::clamp(o.value("phase").toDouble(0), -16.0, 16.0);
        t.lanes << l;
    }
}

Timing parse(const QString &text)
{
    Timing t;
    const QString src = text.trimmed();
    if (src.startsWith('{')) {
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(toJson(src), &err);
        if (!doc.isObject()) {
            t.problem = tr("This isn't WaveJSON that reads: %1 (near character %2).").arg(err.errorString()).arg(err.offset);
            return t;
        }
        const QJsonObject o = doc.object();
        if (!o.value("signal").isArray()) {
            t.problem = tr("WaveJSON needs a signal list: { signal: [ { name: \"clk\", wave: \"p...\" } ] }");
            return t;
        }
        addLanes(t, o.value("signal").toArray(), 0);
        auto headFoot = [&](const char *key, QString *words, int *tick) {
            const QJsonValue v = o.value(QLatin1String(key));
            if (v.isObject()) {
                const QJsonValue text = v.toObject().value("text");
                *words = text.isString() ? text.toString() : QString();
                if (v.toObject().contains("tick")) *tick = v.toObject().value("tick").toInt();
            } else if (v.isString()) {
                *words = v.toString();
            }
        };
        headFoot("head", &t.head, &t.headTick);
        headFoot("foot", &t.foot, &t.footTick);
        t.hscale = std::clamp(o.value("config").toObject().value("hscale").toDouble(1), 0.5, 8.0);
    } else {
        // A line each: "name: wave value value…"; "# words" a title
        for (const QString &raw : src.split('\n')) {
            const QString line = raw.trimmed();
            if (line.isEmpty()) continue;
            if (line.startsWith('#')) {
                t.head = line.mid(1).trimmed();
                continue;
            }
            Lane l;
            const int colon = line.indexOf(':');
            const QString rest = colon >= 0 ? line.mid(colon + 1).trimmed() : line;
            l.name = colon >= 0 ? line.left(colon).trimmed() : QString();
            const QStringList words = rest.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
            l.wave = words.value(0);
            l.data = words.mid(1);
            t.lanes << l;
        }
    }
    static const QRegularExpression letters(QStringLiteral("^[pnPNlhLH01xXzZ=2-9udUD.|]*$"));
    for (const Lane &l : t.lanes) {
        if (l.gap || l.group) continue;
        if (!letters.match(l.wave).hasMatch()) {
            t.problem = tr("\"%1\" has a letter a wave can't have: use p n 0 1 l h x z = 2-9 u d . |").arg(l.wave);
            return t;
        }
        t.steps = std::max(t.steps, l.wave.size() * l.period + std::max<qreal>(0, -l.phase));
    }
    if (t.lanes.isEmpty()) t.problem = tr("No lanes yet: write one a line, like  clk: p.....");
    return t;
}

// ---- drawing the lanes ---------------------------------------------------------------------------

const qreal kRow = 32, kCell = 34, kHi = 7, kLo = 25, kSlope = 5, kHead = 30;

qreal nameWidth(const Timing &t)
{
    int longest = 0;
    for (const Lane &l : t.lanes) longest = std::max<int>(longest, int(l.name.size()));
    return longest ? 18 + longest * 7.2 : 8;
}

enum class Run { Lo, Hi, X, Z, Value };

struct Piece {
    Run kind;
    qreal from, to;          // in steps
    bool sharp = false;      // its way in is upright (clocks, l and h)
    bool dashed = false;     // pulled up or down
    bool mark = false;       // an edge with an arrowhead (P, N)
    int digit = 0;           // a value's colour (2-9; '=' is 2)
    QString words;
    // (a constructor, so the ones that say only the first few don't warn)
    Piece(Run k, qreal f, qreal t, bool s = false, bool d = false, bool m = false, int dg = 0, QString w = {})
        : kind(k), from(f), to(t), sharp(s), dashed(d), mark(m), digit(dg), words(std::move(w)) {}
};

// The lane as pieces, a step at a time
QList<Piece> piecesOf(const Lane &l)
{
    QList<Piece> out;
    QChar clock;            // the clock being repeated by '.'
    int value = 0;
    auto add = [&](Piece p) {
        out << p;
    };
    auto clockStep = [&](QChar c, qreal at) {
        const qreal half = l.period / 2;
        const bool up = c.toLower() == 'p';
        add(Piece{up ? Run::Hi : Run::Lo, at, at + half, true, false, c.isUpper()});
        add(Piece{up ? Run::Lo : Run::Hi, at + half, at + l.period, true});
    };
    for (int i = 0; i < l.wave.size(); ++i) {
        const QChar c = l.wave[i];
        const qreal at = i * l.period - l.phase, end = at + l.period;
        if (c == '.' || c == '|') {
            if (!clock.isNull()) clockStep(clock, at);
            else if (!out.isEmpty()) out.last().to = end;
            continue;
        }
        clock = QChar();
        switch (c.toLatin1()) {
        case 'p': case 'n': case 'P': case 'N':
            clock = c;
            clockStep(c, at);
            break;
        case '0': add(Piece{Run::Lo, at, end}); break;
        case '1': add(Piece{Run::Hi, at, end}); break;
        case 'l': case 'L': add(Piece{Run::Lo, at, end, true}); break;
        case 'h': case 'H': add(Piece{Run::Hi, at, end, true}); break;
        case 'u': case 'U': add(Piece{Run::Hi, at, end, false, true}); break;
        case 'd': case 'D': add(Piece{Run::Lo, at, end, false, true}); break;
        case 'x': case 'X': add(Piece{Run::X, at, end}); break;
        case 'z': case 'Z': add(Piece{Run::Z, at, end}); break;
        default: {
            Piece p{Run::Value, at, end};
            p.digit = c == '=' ? 2 : c.digitValue();
            p.words = l.data.value(value++);
            add(p);
        }
        }
    }
    return out;
}

QColor valueColour(int digit)
{
    // WaveDrom's: 2 plain, 3 yellow, 4 orange, 5 blue, 6 cyan, 7 green, 8 pink, 9 lilac
    static const QColor c[] = {QColor(0xFF, 0xFF, 0xFF, 0), QColor(0xFE, 0xF0, 0x8A), QColor(0xFE, 0xD7, 0xAA), QColor(0xBF, 0xDB, 0xFE),
                               QColor(0xA5, 0xF3, 0xFC), QColor(0xBB, 0xF7, 0xD0), QColor(0xFB, 0xCF, 0xE8), QColor(0xDD, 0xD6, 0xFE)};
    return c[std::clamp(digit - 2, 0, 7)];
}

void drawLane(Parts::Drawing &d, const Lane &l, qreal x0, qreal y, qreal cell, qreal steps)
{
    const QList<Piece> pieces = piecesOf(l);
    auto X = [&](qreal t) { return x0 + std::clamp(t, 0.0, steps) * cell; };
    const qreal hi = y + kHi, lo = y + kLo, mid = (hi + lo) / 2;
    auto top = [&](const Piece &p) { return p.kind == Run::Lo ? lo : p.kind == Run::Z ? mid : hi; };
    auto band = [](const Piece &p) { return p.kind == Run::X || p.kind == Run::Value; };
    auto line = [&](QPointF a, QPointF b, bool dashed = false) {
        if (std::abs(a.x() - b.x()) < 0.01 && std::abs(a.y() - b.y()) < 0.01) return;
        Parts::Stroke s;
        s.pts = QPolygonF({a, b});
        s.dashed = dashed;
        d.strokes << s;
    };
    for (int i = 0; i < pieces.size(); ++i) {
        const Piece &p = pieces[i];
        if (p.to <= 0 || p.from >= steps) continue;
        const Piece *prev = i > 0 && pieces[i - 1].to > 0 ? &pieces[i - 1] : nullptr;
        const Piece *next = i + 1 < pieces.size() && pieces[i + 1].from < steps ? &pieces[i + 1] : nullptr;
        const qreal slope = p.sharp ? 0 : std::min(kSlope, (X(p.to) - X(p.from)) / 3);
        const qreal a = X(p.from), b = X(p.to);
        // The way in, from the piece before
        qreal in = a;
        if (prev) {
            in = a + slope;
            const bool fromBand = band(*prev), toBand = band(p);
            if (fromBand && toBand) {
                line({a, hi}, {in, lo});
                line({a, lo}, {in, hi});
            } else if (fromBand) {
                line({a, hi}, {in, top(p)});
                line({a, lo}, {in, top(p)});
            } else if (toBand) {
                line({a, top(*prev)}, {in, hi});
                line({a, top(*prev)}, {in, lo});
            } else if (top(*prev) != top(p)) {
                line({a, top(*prev)}, {in, top(p)});
            } else {
                in = a;
            }
            // A marked clock edge: an arrowhead on it
            if (p.mark && top(*prev) != top(p)) {
                const qreal dir = top(p) < top(*prev) ? -1 : 1, my = (hi + lo) / 2;
                d.solids << QPolygonF({QPointF(a, my + dir * 5), QPointF(a - 4, my - dir * 3), QPointF(a + 4, my - dir * 3)});
            }
        }
        // Its own run
        if (band(p)) {
            line({in, hi}, {b, hi});
            line({in, lo}, {b, lo});
            // The area, to the middle of the crossings either side
            const qreal nextSlope = next && !next->sharp ? std::min(kSlope, (X(next->to) - X(next->from)) / 3) : 0;
            QPolygonF area;
            if (prev) area << QPointF((a + in) / 2, mid);
            else area << QPointF(a, hi) << QPointF(a, lo);
            area << QPointF(in, lo) << QPointF(b, lo);
            if (next) area << QPointF(b + nextSlope / 2, mid);
            area << QPointF(b, hi) << QPointF(in, hi);
            if (p.kind == Run::Value) {
                const QColor tint = valueColour(p.digit);
                if (tint.alpha()) d.tints << Parts::Tint{area, tint};
                if (!p.words.isEmpty()) {
                    Parts::Label lb;
                    lb.at = QPointF((in + b) / 2, mid);
                    lb.text = p.words;
                    lb.size = 11;
                    d.labels << lb;
                }
            } else {
                // Unknown: grey, hatched
                d.tints << Parts::Tint{area, QColor(0xE2, 0xE8, 0xF0)};
                // Hatching, each stroke cut off at the band's end
                for (qreal x = in + 6; x < b - 1; x += 7) {
                    const qreal over = std::max<qreal>(0, x + 6 - b);
                    line({x - 6, lo}, {x + 6 - over, hi + over * (lo - hi) / 12});
                }
            }
        } else {
            line({in, top(p)}, {b, top(p)}, p.dashed);
        }
        if (l.wave.indexOf('|') >= 0) {
            // A gap: two slanted strokes where the | is
            const int at = int(l.wave.indexOf('|'));
            if (i == 0) {
                const qreal gx = X(at * l.period - l.phase + l.period / 2);
                line({gx - 4, lo + 3}, {gx, hi - 3});
                line({gx + 1, lo + 3}, {gx + 5, hi - 3});
            }
        }
    }
}
}

QSizeF timingSize(const QString &text)
{
    const Timing t = parse(text);
    const qreal steps = std::max<qreal>(t.steps, 4);
    const qreal h = t.lanes.size() * kRow + (t.head.isEmpty() && t.headTick < 0 ? 0 : kHead) + (t.foot.isEmpty() && t.footTick < 0 ? 0 : kHead);
    return {nameWidth(t) + steps * kCell * t.hscale + 10, std::max<qreal>(kRow, h + 6)};
}

QString timingProblem(const QString &text) { return parse(text).problem; }

void drawTiming(Parts::Drawing &d, qreal w, qreal h, const QString &text)
{
    const Timing t = parse(text);
    const qreal steps = std::max<qreal>(t.steps, 1);
    const qreal headH = t.head.isEmpty() && t.headTick < 0 ? 0 : kHead, footH = t.foot.isEmpty() && t.footTick < 0 ? 0 : kHead;
    const QSizeF natural = timingSize(text);
    const qreal sy = h / natural.height();
    const qreal names = nameWidth(t);
    const qreal cell = std::max<qreal>(4, (w - names - 10) / steps);
    if (!t.problem.isEmpty()) {
        // What's wrong, where the diagram would be
        Parts::Label lb;
        lb.at = QPointF(8, std::min<qreal>(h / 2, 16));
        lb.text = t.problem;
        lb.align = Qt::AlignLeft;
        lb.size = 11;
        d.labels << lb;
        return;
    }
    auto addLabel = [&](QPointF at, const QString &s, int align, qreal size, bool bold) {
        Parts::Label lb;
        lb.at = at;
        lb.text = s;
        lb.align = align;
        lb.size = size;
        lb.bold = bold;
        d.labels << lb;
    };
    if (!t.head.isEmpty()) addLabel({names + steps * cell / 2, 10 * sy}, t.head, Qt::AlignHCenter, 13, true);
    if (!t.foot.isEmpty()) addLabel({names + steps * cell / 2, h - 10 * sy}, t.foot, Qt::AlignHCenter, 12, false);
    // Step numbers
    auto ticks = [&](int first, qreal y) {
        if (first < 0) return;
        for (int i = 0; i <= int(steps); ++i) addLabel({names + i * cell, y}, QString::number(first + i), Qt::AlignHCenter, 10, false);
    };
    ticks(t.headTick, (headH - 6) * sy);
    ticks(t.footTick, h - (footH - 6) * sy);
    for (int i = 0; i < t.lanes.size(); ++i) {
        const Lane &l = t.lanes[i];
        const qreal y = (headH + i * kRow) * sy;
        if (!l.name.isEmpty()) addLabel({8, y + (kHi + kLo) / 2 * sy}, l.name, Qt::AlignLeft, 12, l.group);
        if (l.gap || l.group || l.wave.isEmpty()) continue;
        // Each lane in natural units across, scaled to the box down
        Parts::Drawing lane;
        drawLane(lane, l, names, 0, cell, steps);
        auto place = [&](QPointF p) { return QPointF(p.x(), y + p.y() * sy); };
        for (Parts::Stroke &s : lane.strokes) {
            for (QPointF &p : s.pts) p = place(p);
            d.strokes << s;
        }
        for (Parts::Tint &tn : lane.tints) {
            for (QPointF &p : tn.area) p = place(p);
            d.tints << tn;
        }
        for (QPolygonF &s : lane.solids) {
            for (QPointF &p : s) p = place(p);
            d.solids << s;
        }
        for (Parts::Label &lb : lane.labels) {
            lb.at = place(lb.at);
            d.labels << lb;
        }
    }
    Q_UNUSED(footH);
}

QStringList analogKinds()
{
    return {"sine", "square", "triangle", "sawtooth", "pwm", "damped", "am", "rc", "step", "ramp", "noise"};
}

void drawAnalog(Parts::Drawing &d, qreal w, qreal h, const QJsonObject &s)
{
    const QString kind = s.value("wave").toString("sine");
    const int cycles = std::clamp(s.value("cycles").toInt(2), 1, 12);
    const qreal duty = std::clamp(s.value("duty").toInt(30), 5, 95) / 100.0;
    const bool axes = s.value("axes").toBool(true);
    // One-sided waves sit on the axis; the others swing about it
    const bool oneSided = kind == "pwm" || kind == "rc" || kind == "step" || kind == "ramp";
    const qreal left = axes ? 14 : 2, right = w - (axes ? 12 : 2);
    const qreal top = axes ? 18 : 4, bottom = h - (axes ? 8 : 4);
    const qreal axisY = oneSided ? bottom - 4 : (top + bottom) / 2;
    const qreal amp = oneSided ? (axisY - top - 2) : (bottom - top) / 2 - 2;
    auto X = [&](qreal t) { return left + 6 + t / cycles * (right - left - 10); };
    auto Y = [&](qreal v) { return axisY - v * amp; };
    if (axes) {
        Parts::Stroke ax, ay;
        ax.pts = QPolygonF({QPointF(left, axisY), QPointF(right, axisY)});
        ay.pts = QPolygonF({QPointF(left, bottom), QPointF(left, top - 8)});
        d.strokes << ax << ay;
        d.solids << QPolygonF({QPointF(right + 6, axisY), QPointF(right - 2, axisY - 4), QPointF(right - 2, axisY + 4)});
        d.solids << QPolygonF({QPointF(left, top - 14), QPointF(left - 4, top - 6), QPointF(left + 4, top - 6)});
        Parts::Label t;
        t.at = QPointF(right + 2, axisY + 11);
        t.text = QStringLiteral("t");
        t.size = 11;
        d.labels << t;
    }
    Parts::Stroke wave;
    const int per = 48;
    const int n = cycles * per;
    QPolygonF pts;
    auto frac = [](qreal t) { return t - std::floor(t); };
    if (kind == "square" || kind == "pwm") {
        // Upright edges, straight runs
        const qreal on = kind == "pwm" ? duty : 0.5, lo = kind == "pwm" ? 0 : -1;
        for (int c = 0; c < cycles; ++c) {
            pts << QPointF(X(c), Y(lo)) << QPointF(X(c), Y(1)) << QPointF(X(c + on), Y(1)) << QPointF(X(c + on), Y(lo));
        }
        pts << QPointF(X(cycles), Y(lo));
    } else if (kind == "triangle") {
        for (int c = 0; c <= 2 * cycles; ++c) pts << QPointF(X(c / 2.0), Y(c % 2 ? 1 : -1));
    } else if (kind == "sawtooth") {
        for (int c = 0; c < cycles; ++c) pts << QPointF(X(c), Y(-1)) << QPointF(X(c + 1), Y(1)) << QPointF(X(c + 1), Y(-1));
    } else if (kind == "step") {
        pts << QPointF(X(0), Y(0)) << QPointF(X(cycles * 0.25), Y(0)) << QPointF(X(cycles * 0.25), Y(0.85)) << QPointF(X(cycles), Y(0.85));
    } else if (kind == "ramp") {
        pts << QPointF(X(0), Y(0)) << QPointF(X(cycles * 0.2), Y(0)) << QPointF(X(cycles * 0.85), Y(0.9)) << QPointF(X(cycles), Y(0.9));
    } else {
        wave.smooth = true;
        QRandomGenerator rng(7);
        qreal walk = 0;
        for (int i = 0; i <= n; ++i) {
            const qreal t = qreal(i) / per;
            qreal v = 0;
            if (kind == "damped") v = std::exp(-3.0 * t / cycles) * std::sin(2 * M_PI * t);
            else if (kind == "am") v = (0.55 + 0.45 * std::sin(2 * M_PI * t / cycles * 1.0 - M_PI / 2) * -1) * std::sin(2 * M_PI * t * 6);
            else if (kind == "rc") {
                // Charging through the first half of each cycle, discharging through the second
                const qreal f = frac(t);
                const qreal k = 6;
                const qreal charged = 1 - std::exp(-k * 0.5);
                v = f < 0.5 ? (1 - std::exp(-k * f)) : charged * std::exp(-k * (f - 0.5));
                v *= 0.95;
            } else if (kind == "noise") {
                walk = walk * 0.6 + (rng.generateDouble() * 2 - 1) * 0.55;
                v = std::clamp(walk, -1.0, 1.0);
            } else {
                v = std::sin(2 * M_PI * t);
            }
            pts << QPointF(X(t), Y(v));
        }
        if (kind == "noise") wave.smooth = false;
        if (kind == "am") {
            // The envelope, dashed
            Parts::Stroke up, down;
            up.dashed = down.dashed = up.smooth = down.smooth = true;
            for (int i = 0; i <= cycles * 12; ++i) {
                const qreal t = i / 12.0;
                const qreal env = 0.55 - 0.45 * std::sin(2 * M_PI * t / cycles - M_PI / 2);
                up.pts << QPointF(X(t), Y(env));
                down.pts << QPointF(X(t), Y(-env));
            }
            d.strokes << up << down;
        }
    }
    wave.pts = pts;
    d.strokes << wave;
}
}
