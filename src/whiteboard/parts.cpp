// The parts library (parts.h): every part drawn as plain geometry in its box.
#include "parts.h"
#include "waves.h"
#include "element.h"
#include "roughpen.h"

#include <QCoreApplication>
#include <QHash>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace Wb::Parts
{
namespace
{
constexpr qreal kPi = 3.14159265358979323846;
constexpr int kLeft = Qt::AlignLeft, kRight = Qt::AlignRight, kCentre = Qt::AlignHCenter;
const QPointF kW(-1, 0), kE(1, 0), kN(0, -1), kS(0, 1);

// Draws in the box's own pixels (0..w, 0..h); finish() flips and places it
struct B {
    qreal w = 100, h = 60;
    Drawing d;
    QString ref;

    void line(qreal x1, qreal y1, qreal x2, qreal y2) { d.strokes << Stroke{QPolygonF({QPointF(x1, y1), QPointF(x2, y2)})}; }
    void path(const QList<QPointF> &pts, bool closed = false, bool smooth = false, bool dashed = false)
    {
        d.strokes << Stroke{QPolygonF(pts), closed, smooth, dashed};
    }
    void rounded(const QRectF &r, qreal radius, bool dashed = false)
    {
        d.strokes << Stroke{QPolygonF({r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft()}), true, false, dashed, radius};
    }
    void rect(const QRectF &r, bool dashed = false)
    {
        d.strokes << Stroke{QPolygonF({r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft()}), true, false, dashed};
    }
    void ring(QPointF c, qreal r) { d.rings << QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r); }
    void oval(const QRectF &r) { d.rings << r; }
    void dot(QPointF c, qreal r) { d.dots << QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r); }
    void solid(const QPolygonF &p) { d.solids << p; }
    void text(qreal x, qreal y, const QString &s, int align = kCentre, qreal size = 12, bool bold = false, bool over = false)
    {
        d.labels << Label{QPointF(x, y), s, align, size, bold, over};
    }
    void pin(const QString &name, qreal x, qreal y, QPointF dir, int bus = 0) { d.pins << Pin{name, QPointF(x, y), dir, bus}; }
    void body(const QPolygonF &p) { d.body = p; }
    void bodyRect(const QRectF &r) { d.body = QPolygonF({r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft()}); }
    void words(const QRectF &r, int align = Qt::AlignCenter)
    {
        d.words = r;
        d.wordsAlign = align;
    }
    // A solid arrowhead at `tip`, pointing along `dir`
    void head(QPointF tip, QPointF dir, qreal size)
    {
        const qreal l = std::hypot(dir.x(), dir.y());
        if (l < 1e-9) return;
        dir /= l;
        const QPointF n(-dir.y(), dir.x());
        solid(QPolygonF({tip, tip - dir * size + n * size * 0.45, tip - dir * size - n * size * 0.45}));
    }
};

QList<QPointF> arc(QPointF c, qreal rx, qreal ry, qreal a0, qreal a1, int n = 16)
{
    QList<QPointF> out;
    for (int i = 0; i <= n; ++i) {
        const qreal a = (a0 + (a1 - a0) * i / n) * kPi / 180;
        out << QPointF(c.x() + rx * std::cos(a), c.y() + ry * std::sin(a));
    }
    return out;
}

QList<QPointF> quad(QPointF a, QPointF c, QPointF b, int n = 14)
{
    QList<QPointF> out;
    for (int i = 0; i <= n; ++i) {
        const qreal t = qreal(i) / n, u = 1 - t;
        out << u * u * a + 2 * u * t * c + t * t * b;
    }
    return out;
}

QPolygonF rectPoly(const QRectF &r) { return QPolygonF({r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft()}); }

// ---- settings ----------------------------------------------------------------------------

int count(const QJsonObject &s, const char *key, int fallback, int lo, int hi)
{
    const QJsonValue v = s.value(QLatin1String(key));
    return std::clamp(v.isDouble() ? v.toInt() : fallback, lo, hi);
}
bool flag(const QJsonObject &s, const char *key) { return s.value(QLatin1String(key)).toBool(); }
int powerOfTwo(int n)
{
    int p = 2;
    while (p < n && p < 16) p *= 2;
    return p;
}
int log2of(int n)
{
    int b = 0;
    while ((1 << b) < n) ++b;
    return std::max(1, b);
}

// ---- logic gates ---------------------------------------------------------------------------

void gate(B &b, const QJsonObject &s, const QString &id)
{
    const bool inv = flag(s, "invert"), iec = flag(s, "iec");
    const bool single = id == QLatin1String("buffer") || id == QLatin1String("tristate");
    const bool tri = id == QLatin1String("tristate");
    const int n = single ? 1 : count(s, "inputs", 2, 2, 8);
    const qreal w = b.w, h = b.h;
    const qreal stub = std::clamp(w * 0.16, 6.0, 18.0);
    const qreal r = std::clamp(std::min(w, h) * 0.07, 3.0, 6.0);
    const qreal top = tri ? h * 0.3 : 3, bottom = h - 3, mid = (top + bottom) / 2;
    const qreal bx0 = stub, bx1 = w - stub - (inv ? 2 * r : 0), bw = bx1 - bx0;
    auto inY = [&](int i) { return single ? mid : top + (bottom - top) * (i + 1) / (n + 1); };
    auto inName = [&](int i) { return single ? QStringLiteral("A") : QString(QChar('A' + i)); };
    // The output, with its bubble when inverted
    b.line(bx1 + (inv ? 2 * r : 0), mid, w, mid);
    if (inv) b.ring(QPointF(bx1 + r, mid), r);
    b.pin(QStringLiteral("Y"), w, mid, kE);
    b.words(QRectF(0, h + 2, w, 22), Qt::AlignHCenter | Qt::AlignTop);

    if (iec) {
        const QRectF body(bx0 + bw * 0.08, top, bw * 0.84, bottom - top);
        b.rect(body);
        b.bodyRect(body);
        for (int i = 0; i < n; ++i) {
            b.line(0, inY(i), body.left(), inY(i));
            b.pin(inName(i), 0, inY(i), kW);
        }
        b.line(body.right(), mid, bx1, mid);
        const QString sign = id == QLatin1String("and") ? QStringLiteral("&") : id == QLatin1String("or") ? QStringLiteral("≥1")
                           : id == QLatin1String("xor") ? QStringLiteral("=1") : QStringLiteral("1");
        b.text(body.center().x(), body.top() + std::min<qreal>(14, body.height() / 2), sign, kCentre, 13, true);
        if (tri) {
            b.line(body.center().x(), 0, body.center().x(), top);
            b.pin(QStringLiteral("EN"), body.center().x(), 0, kN);
            b.text(body.center().x(), body.bottom() - 9, QStringLiteral("▽"), kCentre, 10);
        }
        return;
    }
    if (id == QLatin1String("and")) {
        const qreal xm = bx0 + bw * 0.42, rx = bx1 - xm, ry = (bottom - top) / 2;
        b.path({QPointF(xm, top), QPointF(bx0, top), QPointF(bx0, bottom), QPointF(xm, bottom)});
        b.path(arc(QPointF(xm, mid), rx, ry, 90, -90, 20), false, true);
        QPolygonF body({QPointF(bx0, top)});
        for (const QPointF &p : arc(QPointF(xm, mid), rx, ry, -90, 90, 20)) body << p;
        body << QPointF(bx0, bottom);
        b.body(body);
        for (int i = 0; i < n; ++i) {
            b.line(0, inY(i), bx0, inY(i));
            b.pin(inName(i), 0, inY(i), kW);
        }
        return;
    }
    if (id == QLatin1String("or") || id == QLatin1String("xor")) {
        const bool x = id == QLatin1String("xor");
        const qreal back = bx0 + (x ? std::min<qreal>(7, bw * 0.12) : 0), k = (bx1 - back) * 0.2;
        auto backX = [&](qreal y, qreal x0) {
            const qreal t = (y - top) / (bottom - top);
            return x0 + 4 * k * t * (1 - t);
        };
        QList<QPointF> curve;
        for (int i = 0; i <= 16; ++i) {
            const qreal y = top + (bottom - top) * i / 16;
            curve << QPointF(backX(y, back), y);
        }
        const QList<QPointF> upper = quad(QPointF(back, top), QPointF(back + (bx1 - back) * 0.62, top), QPointF(bx1, mid));
        const QList<QPointF> lower = quad(QPointF(bx1, mid), QPointF(back + (bx1 - back) * 0.62, bottom), QPointF(back, bottom));
        b.path(curve, false, true);
        b.path(upper, false, true);
        b.path(lower, false, true);
        if (x) {
            QList<QPointF> extra;
            for (const QPointF &p : curve) extra << QPointF(p.x() - (back - bx0), p.y());
            b.path(extra, false, true);
        }
        QPolygonF body(upper);
        for (const QPointF &p : lower.mid(1)) body << p;
        for (int i = curve.size() - 2; i > 0; --i) body << curve[i];
        b.body(body);
        for (int i = 0; i < n; ++i) {
            const qreal y = inY(i);
            b.line(0, y, backX(y, bx0), y);
            b.pin(inName(i), 0, y, kW);
        }
        return;
    }
    // Buffer, inverter, tri-state buffer: a triangle
    const QPolygonF tri3({QPointF(bx0, top), QPointF(bx1, mid), QPointF(bx0, bottom)});
    b.path(tri3, true);
    b.body(tri3);
    b.line(0, mid, bx0, mid);
    b.pin(QStringLiteral("A"), 0, mid, kW);
    if (tri) {
        const qreal ex = bx0 + bw * 0.45, ey = top + (mid - top) * 0.45;
        b.line(ex, 0, ex, ey);
        b.pin(QStringLiteral("EN"), ex, 0, kN);
    }
}

// ---- latches and flip-flops ----------------------------------------------------------------

void flipFlop(B &b, const QJsonObject &s, const QString &id)
{
    const qreal w = b.w, h = b.h;
    const bool sr = flag(s, "setReset"), neg = flag(s, "negClock");
    const qreal stub = std::clamp(w * 0.18, 8.0, 20.0), pad = sr ? std::clamp(h * 0.12, 10.0, 20.0) : 3;
    const QRectF body(stub, pad, w - 2 * stub, h - 2 * pad);
    b.rect(body);
    b.bodyRect(body);
    static const QHash<QString, QStringList> lefts = {
        {"dff", {"D", "CLK>"}}, {"dlatch", {"D", "EN"}}, {"jkff", {"J", "CLK>", "K"}}, {"tff", {"T", "CLK>"}},
        {"srff", {"S", "CLK>", "R"}}, {"srlatch", {"S", "R"}}};
    const QStringList left = lefts.value(id, {"D", "CLK>"});
    const qreal r = 3.5;
    for (int i = 0; i < left.size(); ++i) {
        const qreal y = body.top() + body.height() * (i + 1) / (left.size() + 1);
        QString name = left[i];
        const bool clock = name.endsWith('>');
        if (clock) name.chop(1);
        if (clock && neg) {
            b.ring(QPointF(body.left() - r, y), r);
            b.line(0, y, body.left() - 2 * r, y);
        } else {
            b.line(0, y, body.left(), y);
        }
        b.pin(name, 0, y, kW);
        if (clock) b.path({QPointF(body.left(), y - 6), QPointF(body.left() + 9, y), QPointF(body.left(), y + 6)});
        else b.text(body.left() + 5, y, name, kLeft, 11);
    }
    const qreal q1 = body.top() + body.height() / 3, q2 = body.top() + body.height() * 2 / 3;
    b.line(body.right(), q1, w, q1);
    b.line(body.right(), q2, w, q2);
    b.pin(QStringLiteral("Q"), w, q1, kE);
    b.pin(QStringLiteral("QN"), w, q2, kE);
    b.text(body.right() - 5, q1, QStringLiteral("Q"), kRight, 11);
    b.text(body.right() - 5, q2, QStringLiteral("Q"), kRight, 11, false, true);
    if (sr) {
        const qreal x = body.center().x();
        b.line(x, 0, x, body.top());
        b.line(x, body.bottom(), x, h);
        b.pin(QStringLiteral("SET"), x, 0, kN);
        b.pin(QStringLiteral("CLR"), x, h, kS);
        b.text(x, body.top() + 8, QStringLiteral("SET"), kCentre, 8.5);
        b.text(x, body.bottom() - 8, QStringLiteral("CLR"), kCentre, 8.5);
    }
    b.words(QRectF(0, h + 2, w, 22), Qt::AlignHCenter | Qt::AlignTop);
}

// ---- blocks with pins: encoders, adders, registers, memories -----------------------------------
// A pin is "NAME", with ">" after it for a clock, "*" for a bus as wide as `bits`,
// "#" for a bus of another width, "~" before it for an active-low (barred) one

struct PinSpec {
    QString name;
    bool clock = false, over = false;
    int bus = 0;
};
PinSpec spec(QString s, int bits)
{
    PinSpec p;
    if (s.startsWith('~')) {
        p.over = true;
        s.remove(0, 1);
    }
    if (s.endsWith('>')) {
        p.clock = true;
        s.chop(1);
    }
    if (s.endsWith('*')) {
        p.bus = bits;
        s.chop(1);
    } else if (s.endsWith('#')) {
        p.bus = -1;
        s.chop(1);
    }
    p.name = s;
    return p;
}

struct Pins {
    QStringList left, right, top, bottom;
};

Pins blockPins(const QString &id, const QJsonObject &s)
{
    const int ways = count(s, "ways", 4, 2, 16);
    if (id == QLatin1String("encoder")) {
        Pins p;
        for (int i = 0; i < ways; ++i) p.left << QString::number(i);
        for (int i = 0; i < log2of(ways); ++i) p.right << QStringLiteral("Y%1").arg(i);
        p.right << QStringLiteral("V");
        return p;
    }
    if (id == QLatin1String("decoder")) {
        Pins p;
        for (int i = 0; i < log2of(ways); ++i) p.left << QStringLiteral("A%1").arg(i);
        p.left << QStringLiteral("EN");
        for (int i = 0; i < ways; ++i) p.right << QString::number(i);
        return p;
    }
    static const QHash<QString, Pins> fixed = {
        {"halfAdder", {{"A", "B"}, {"S", "C"}, {}, {}}},
        {"fullAdder", {{"A", "B", "CIN"}, {"S", "COUT"}, {}, {}}},
        {"adder", {{"A*", "B*", "CIN"}, {"S*", "COUT"}, {}, {}}},
        {"comparator", {{"A*", "B*"}, {"A>B", "A=B", "A<B"}, {}, {}}},
        {"multiplier", {{"A*", "B*"}, {"P#"}, {}, {}}},
        {"shifter", {{"D*", "SH#"}, {"Y*"}, {}, {}}},
        {"register", {{"D*", "EN", "CLK>"}, {"Q*"}, {}, {"RST"}}},
        {"shiftRegister", {{"SI", "EN", "CLK>"}, {"Q*", "SO"}, {}, {"RST"}}},
        {"counter", {{"EN", "LOAD", "D*", "CLK>"}, {"Q*", "TC"}, {}, {"RST"}}},
        {"ram", {{"ADDR#", "DIN*", "WE", "CLK>"}, {"DOUT*"}, {}, {}}},
        {"dualPortRam", {{"ADDRA#", "DINA*", "WEA", "ADDRB#", "CLK>"}, {"DOUTA*", "DOUTB*"}, {}, {}}},
        {"rom", {{"ADDR#", "~CS"}, {"DOUT*"}, {}, {}}},
        {"fifo", {{"DIN*", "WR", "RD", "CLK>"}, {"DOUT*", "FULL", "EMPTY"}, {}, {"RST"}}},
        {"registerFile", {{"RA1#", "RA2#", "WA#", "WD*", "WE", "CLK>"}, {"RD1*", "RD2*"}, {}, {}}},
        {"pc", {{"NEXT*", "EN", "CLK>"}, {"PC*"}, {}, {"RST"}}},
        {"signExtend", {{"IN#"}, {"OUT*"}, {}, {}}},
        {"cam", {{"KEY*", "WE", "CLK>"}, {"HIT", "ADDR#"}, {}, {}}},
        {"lfsr", {{"EN", "CLK>"}, {"Q*"}, {}, {"RST"}}},
        {"clockDivider", {{"CLK>", "EN"}, {"CLKOUT"}, {}, {"RST"}}},
        {"synchronizer", {{"D", "CLK>"}, {"Q"}, {}, {"RST"}}},
    };
    return fixed.value(id);
}

QString blockTitle(const QString &id, const QJsonObject &s)
{
    const int bits = count(s, "bits", 8, 1, 128), ways = count(s, "ways", 4, 2, 16);
    static const QHash<QString, QString> titles = {
        {"halfAdder", "HA"}, {"fullAdder", "FA"}, {"adder", "+"}, {"comparator", "CMP"}, {"multiplier", "×"}, {"shifter", "SHIFT"},
        {"shiftRegister", "SHIFT REG"}, {"counter", "CNT"}, {"ram", "RAM"}, {"dualPortRam", "DP RAM"}, {"rom", "ROM"},
        {"fifo", "FIFO"}, {"registerFile", "REG FILE"}, {"pc", "PC"}, {"signExtend", "EXT"}, {"cam", "CAM"}, {"lfsr", "LFSR"},
        {"clockDivider", "÷N"}, {"synchronizer", "SYNC"}};
    if (id == QLatin1String("register")) return QStringLiteral("REG %1").arg(bits);
    if (id == QLatin1String("encoder")) return QStringLiteral("ENC %1:%2").arg(ways).arg(log2of(ways));
    if (id == QLatin1String("decoder")) return QStringLiteral("DEC %1:%2").arg(log2of(ways)).arg(ways);
    return titles.value(id);
}

void block(B &b, const QJsonObject &s, const QString &id)
{
    const Pins pins = blockPins(id, s);
    const int bits = count(s, "bits", 8, 1, 128);
    const qreal w = b.w, h = b.h;
    const qreal stub = std::clamp(w * 0.13, 8.0, 20.0), vstub = std::clamp(h * 0.1, 6.0, 16.0);
    const QRectF body(pins.left.isEmpty() ? 0 : stub, pins.top.isEmpty() ? 0 : vstub,
                      w - (pins.left.isEmpty() ? 0 : stub) - (pins.right.isEmpty() ? 0 : stub),
                      h - (pins.top.isEmpty() ? 0 : vstub) - (pins.bottom.isEmpty() ? 0 : vstub));
    b.rect(body);
    b.bodyRect(body);
    const QString title = blockTitle(id, s);
    // A short title goes big in the middle, if the pin names beside it leave room
    int longest = 0;
    for (const QStringList *list : {&pins.left, &pins.right})
        for (const QString &p : *list) longest = std::max<int>(longest, spec(p, bits).name.size());
    const bool big = title.size() <= 2 && longest <= 4;
    b.text(body.center().x(), big ? body.center().y() : body.top() + 12, title, kCentre, big ? 22 : 11.5, true);
    const qreal from = body.top() + (big ? 0 : 18), to = body.bottom();
    auto busMark = [&](qreal x, qreal y, int bus) {
        if (!bus) return;
        b.line(x - 4, y + 5, x + 4, y - 5);
        if (bus > 0) b.text(x, y - 10, QString::number(bus), kCentre, 8.5);
    };
    auto side = [&](const QStringList &list, bool right) {
        for (int i = 0; i < list.size(); ++i) {
            const PinSpec p = spec(list[i], bits);
            const qreal y = from + (to - from) * (i + 1) / (list.size() + 1);
            const qreal x0 = right ? body.right() : 0, x1 = right ? w : body.left();
            b.line(x0, y, x1, y);
            b.pin(p.name, right ? w : 0, y, right ? kE : kW, p.bus);
            busMark((x0 + x1) / 2, y, p.bus);
            if (p.clock && !right) b.path({QPointF(body.left(), y - 5), QPointF(body.left() + 8, y), QPointF(body.left(), y + 5)});
            else b.text(right ? body.right() - 5 : body.left() + 5, y, p.name, right ? kRight : kLeft, 10, false, p.over);
        }
    };
    side(pins.left, false);
    side(pins.right, true);
    auto edge = [&](const QStringList &list, bool bottom) {
        for (int i = 0; i < list.size(); ++i) {
            const PinSpec p = spec(list[i], bits);
            const qreal x = body.left() + body.width() * (i + 1) / (list.size() + 1);
            b.line(x, bottom ? body.bottom() : 0, x, bottom ? h : body.top());
            b.pin(p.name, x, bottom ? h : 0, bottom ? kS : kN, p.bus);
            b.text(x, bottom ? body.bottom() - 8 : body.top() + 8, p.name, kCentre, 9, false, p.over);
        }
    };
    edge(pins.top, false);
    edge(pins.bottom, true);
    b.words(QRectF(0, h + 2, w, 22), Qt::AlignHCenter | Qt::AlignTop);
}

QSizeF blockSize(const QString &id, const QJsonObject &s)
{
    const Pins p = blockPins(id, s);
    const int rows = std::max(p.left.size(), p.right.size());
    const qreal h = std::max<qreal>(80, 26 * (rows + 1) + 18 + (p.top.isEmpty() ? 0 : 14) + (p.bottom.isEmpty() ? 0 : 14));
    return QSizeF(blockTitle(id, s).size() > 6 ? 150 : 130, h);
}

// ---- multiplexers and the ALU -------------------------------------------------------------------

void mux(B &b, const QJsonObject &s, const QString &id)
{
    const bool de = id == QLatin1String("demux");
    const int ways = powerOfTwo(count(s, "ways", 2, 2, 16)), sel = log2of(ways);
    const qreal w = b.w, h = b.h, stub = std::clamp(w * 0.2, 8.0, 18.0);
    const qreal x0 = stub, x1 = w - stub, tall0 = 3, tall1 = h - 3, short0 = h * 0.2, short1 = h * 0.8;
    const QPolygonF body = de ? QPolygonF({QPointF(x0, short0), QPointF(x1, tall0), QPointF(x1, tall1), QPointF(x0, short1)})
                              : QPolygonF({QPointF(x0, tall0), QPointF(x1, short0), QPointF(x1, short1), QPointF(x0, tall1)});
    b.path(body, true);
    b.body(body);
    const qreal from = de ? tall0 : tall0, to = tall1;
    for (int i = 0; i < ways; ++i) {
        const qreal y = from + (to - from) * (i + 1) / (ways + 1);
        if (de) {
            b.line(x1, y, w, y);
            b.pin(QString::number(i), w, y, kE);
            b.text(x1 - 4, y, QString::number(i), kRight, 9.5);
        } else {
            b.line(0, y, x0, y);
            b.pin(QString::number(i), 0, y, kW);
            b.text(x0 + 4, y, QString::number(i), kLeft, 9.5);
        }
    }
    const qreal mid = h / 2;
    if (de) {
        b.line(0, mid, x0, mid);
        b.pin(QStringLiteral("D"), 0, mid, kW);
    } else {
        b.line(x1, mid, w, mid);
        b.pin(QStringLiteral("Y"), w, mid, kE);
    }
    // Select lines, from the slanted bottom edge
    const QPointF ea = de ? QPointF(x0, short1) : QPointF(x0, tall1), eb = de ? QPointF(x1, tall1) : QPointF(x1, short1);
    for (int j = 0; j < sel; ++j) {
        const qreal t = qreal(j + 1) / (sel + 1);
        const QPointF on = ea + (eb - ea) * t;
        b.line(on.x(), on.y(), on.x(), h + 0.0);
        b.pin(sel == 1 ? QStringLiteral("S") : QStringLiteral("S%1").arg(j), on.x(), h, kS);
    }
    b.text((x0 + x1) / 2, mid, de ? QStringLiteral("DEMUX") : QStringLiteral("MUX"), kCentre, 8.5, true);
    b.words(QRectF(0, h + 4, w, 22), Qt::AlignHCenter | Qt::AlignTop);
}

QSizeF muxSize(const QJsonObject &s)
{
    const int ways = powerOfTwo(count(s, "ways", 2, 2, 16));
    return QSizeF(80, std::max<qreal>(90, 22 * (ways + 1)));
}

void alu(B &b, const QJsonObject &s, const QString &)
{
    const int bits = count(s, "bits", 32, 1, 128);
    const qreal w = b.w, h = b.h, stub = std::clamp(w * 0.15, 8.0, 18.0), x0 = stub, x1 = w - stub;
    const QPolygonF body({QPointF(x0, 2), QPointF(x1, h * 0.28), QPointF(x1, h * 0.72), QPointF(x0, h - 2), QPointF(x0, h * 0.6),
                          QPointF(x0 + (x1 - x0) * 0.18, h / 2), QPointF(x0, h * 0.4)});
    b.path(body, true);
    b.body(body);
    auto mark = [&](qreal x, qreal y) {
        b.line(x - 4, y + 5, x + 4, y - 5);
        b.text(x, y - 10, QString::number(bits), kCentre, 8.5);
    };
    for (auto [name, y] : {std::pair<const char *, qreal>{"A", h * 0.2}, {"B", h * 0.8}}) {
        b.line(0, y, x0, y);
        b.pin(QLatin1String(name), 0, y, kW, bits);
        mark(x0 / 2, y);
        b.text(x0 + 5, y, QLatin1String(name), kLeft, 10);
    }
    b.line(x1, h / 2, w, h / 2);
    b.pin(QStringLiteral("Y"), w, h / 2, kE, bits);
    mark((x1 + w) / 2, h / 2);
    b.line(x1, h * 0.64, w, h * 0.64);
    b.pin(QStringLiteral("ZERO"), w, h * 0.64, kE);
    b.text(x1 - 4, h * 0.64, QStringLiteral("Z"), kRight, 9);
    const qreal ox = x0 + (x1 - x0) * 0.5, oy = h - 2 - (h - 2 - h * 0.72) * 0.5;
    b.line(ox, oy, ox, h);
    b.pin(QStringLiteral("OP"), ox, h, kS, -1);
    b.text(ox + 9, h - 6, QStringLiteral("OP"), kLeft, 8.5);
    b.text((x0 + x1) / 2 + 6, h / 2, QStringLiteral("ALU"), kCentre, 13, true);
    b.words(QRectF(0, h + 4, w, 22), Qt::AlignHCenter | Qt::AlignTop);
}

// ---- electronics -------------------------------------------------------------------------------

void twoLeads(B &b, qreal x0, qreal x1, const QString &a = QStringLiteral("1"), const QString &k = QStringLiteral("2"))
{
    const qreal y = b.h / 2;
    b.line(0, y, x0, y);
    b.line(x1, y, b.w, y);
    b.pin(a, 0, y, kW);
    b.pin(k, b.w, y, kE);
    b.words(QRectF(-20, b.h + 1, b.w + 40, 22), Qt::AlignHCenter | Qt::AlignTop);
}

void zigzag(B &b, qreal x0, qreal x1, qreal y, qreal a)
{
    QList<QPointF> pts{QPointF(x0, y)};
    for (int i = 0; i < 6; ++i) pts << QPointF(x0 + (x1 - x0) * (i + 0.5) / 6, y + (i % 2 ? a : -a));
    pts << QPointF(x1, y);
    b.path(pts);
}

void diodeBody(B &b, qreal xa, qreal xb, qreal t)
{
    const qreal y = b.h / 2;
    b.path({QPointF(xa, y - t), QPointF(xb, y), QPointF(xa, y + t)}, true);
    b.body(QPolygonF({QPointF(xa, y - t), QPointF(xb, y - t), QPointF(xb, y + t), QPointF(xa, y + t)}));
}

void electronic(B &b, const QJsonObject &s, const QString &id)
{
    const qreal w = b.w, h = b.h, y = h / 2, cx = w / 2;
    const qreal x0 = w * 0.3, x1 = w * 0.7;
    if (id == QLatin1String("resistor") || id == QLatin1String("potentiometer")) {
        const qreal a = std::min(h * 0.22, 9.0);
        const qreal my = id == QLatin1String("potentiometer") ? h * 0.62 : y;
        b.line(0, my, x0, my);
        b.line(x1, my, w, my);
        b.pin(QStringLiteral("1"), 0, my, kW);
        b.pin(QStringLiteral("2"), w, my, kE);
        if (flag(s, "iec")) b.rect(QRectF(x0, my - a * 0.8, x1 - x0, a * 1.6));
        else zigzag(b, x0, x1, my, a);
        if (id == QLatin1String("potentiometer")) {
            b.line(cx, 0, cx, my - a - 6);
            b.head(QPointF(cx, my - a - 1), QPointF(0, 1), 7);
            b.pin(QStringLiteral("W"), cx, 0, kN);
        }
        b.words(QRectF(-20, h + 1, w + 40, 22), Qt::AlignHCenter | Qt::AlignTop);
        return;
    }
    if (id == QLatin1String("capacitor") || id == QLatin1String("polarCapacitor")) {
        const qreal p = h * 0.38, xa = cx - 4, xb = cx + 4;
        twoLeads(b, xa, xb, QStringLiteral("1"), QStringLiteral("2"));
        b.line(xa, y - p, xa, y + p);
        if (id == QLatin1String("polarCapacitor")) {
            b.path(quad(QPointF(xb + 4, y - p), QPointF(xb - 3, y), QPointF(xb + 4, y + p)), false, true);
            b.text(xa - 8, y - p + 3, QStringLiteral("+"), kCentre, 11);
            b.d.pins[0].name = QStringLiteral("+");
            b.d.pins[1].name = QStringLiteral("-");
        } else {
            b.line(xb, y - p, xb, y + p);
        }
        return;
    }
    if (id == QLatin1String("inductor")) {
        twoLeads(b, x0 - 4, x1 + 4);
        QList<QPointF> pts;
        const qreal r = (x1 - x0 + 8) / 8;
        for (int i = 0; i < 4; ++i) pts << arc(QPointF(x0 - 4 + r * (2 * i + 1), y), r, r * 1.1, 180, 360, 8).mid(i ? 1 : 0);
        b.path(pts, false, true);
        return;
    }
    if (id == QLatin1String("diode") || id == QLatin1String("led") || id == QLatin1String("zener") || id == QLatin1String("schottky")
        || id == QLatin1String("photodiode")) {
        const qreal xa = w * 0.38, xb = w * 0.6, t = std::min(h * 0.3, 11.0);
        twoLeads(b, xa, xb, QStringLiteral("A"), QStringLiteral("K"));
        diodeBody(b, xa, xb, t);
        if (id == QLatin1String("zener")) b.path({QPointF(xb - 4, y - t - 3), QPointF(xb, y - t), QPointF(xb, y + t), QPointF(xb + 4, y + t + 3)});
        else if (id == QLatin1String("schottky"))
            b.path({QPointF(xb + 4, y - t + 3), QPointF(xb + 4, y - t), QPointF(xb, y - t), QPointF(xb, y + t), QPointF(xb - 4, y + t),
                    QPointF(xb - 4, y + t - 3)});
        else b.line(xb, y - t, xb, y + t);
        if (id == QLatin1String("led") || id == QLatin1String("photodiode")) {
            const bool out = id == QLatin1String("led");
            for (int k = 0; k < 2; ++k) {
                const QPointF a(xa + 4 + k * 7, y - t - 3), c(xa + 12 + k * 7, y - t - 11);
                b.line(a.x(), a.y(), c.x(), c.y());
                b.head(out ? c : a, out ? c - a : a - c, 5);
            }
        }
        return;
    }
    if (id == QLatin1String("fuse")) {
        twoLeads(b, x0, x1);
        b.rect(QRectF(x0, y - h * 0.16, x1 - x0, h * 0.32));
        b.line(x0, y, x1, y);
        return;
    }
    if (id == QLatin1String("crystal")) {
        twoLeads(b, x0 + 4, x1 - 4);
        b.line(x0 + 4, y - h * 0.35, x0 + 4, y + h * 0.35);
        b.line(x1 - 4, y - h * 0.35, x1 - 4, y + h * 0.35);
        b.rect(QRectF(x0 + 10, y - h * 0.28, x1 - x0 - 20, h * 0.56));
        return;
    }
    if (id == QLatin1String("switch") || id == QLatin1String("pushButton")) {
        const qreal xa = w * 0.32, xb = w * 0.68;
        twoLeads(b, xa - 2.5, xb + 2.5);
        b.ring(QPointF(xa, y), 2.5);
        b.ring(QPointF(xb, y), 2.5);
        if (id == QLatin1String("switch")) {
            b.line(xa + 2, y - 1, xb - 2, y - h * 0.38);
        } else {
            b.line(xa - 2, y - h * 0.3, xb + 2, y - h * 0.3);
            b.line(cx, y - h * 0.3, cx, 1);
        }
        return;
    }
    if (id == QLatin1String("lamp") || id == QLatin1String("motor")) {
        const qreal r = std::min(h * 0.4, w * 0.2);
        twoLeads(b, cx - r, cx + r);
        b.ring(QPointF(cx, y), r);
        if (id == QLatin1String("lamp")) {
            b.line(cx - r * 0.7, y - r * 0.7, cx + r * 0.7, y + r * 0.7);
            b.line(cx - r * 0.7, y + r * 0.7, cx + r * 0.7, y - r * 0.7);
        } else {
            b.text(cx, y, QStringLiteral("M"), kCentre, 13, true);
        }
        return;
    }
    if (id == QLatin1String("battery")) {
        twoLeads(b, cx - 12, cx + 12, QStringLiteral("+"), QStringLiteral("-"));
        const qreal tall = h * 0.4, low = h * 0.2;
        b.line(cx - 12, y - tall, cx - 12, y + tall);
        b.line(cx - 4, y - low, cx - 4, y + low);
        b.line(cx + 4, y - tall, cx + 4, y + tall);
        b.line(cx + 12, y - low, cx + 12, y + low);
        b.text(cx - 20, y - tall + 2, QStringLiteral("+"), kCentre, 11);
        return;
    }
    if (id == QLatin1String("dcSource") || id == QLatin1String("acSource") || id == QLatin1String("currentSource")) {
        const qreal r = std::min(w, h) * 0.34, cy = h / 2;
        b.ring(QPointF(cx, cy), r);
        b.line(cx, 0, cx, cy - r);
        b.line(cx, cy + r, cx, h);
        b.pin(QStringLiteral("+"), cx, 0, kN);
        b.pin(QStringLiteral("-"), cx, h, kS);
        if (id == QLatin1String("dcSource")) {
            b.text(cx, cy - r * 0.45, QStringLiteral("+"), kCentre, 12);
            b.text(cx, cy + r * 0.45, QStringLiteral("−"), kCentre, 12);
        } else if (id == QLatin1String("acSource")) {
            QList<QPointF> wave;
            for (int i = 0; i <= 16; ++i) wave << QPointF(cx - r * 0.6 + r * 1.2 * i / 16, cy - std::sin(i / 16.0 * 2 * kPi) * r * 0.35);
            b.path(wave, false, true);
        } else {
            b.line(cx, cy + r * 0.55, cx, cy - r * 0.3);
            b.head(QPointF(cx, cy - r * 0.6), QPointF(0, -1), 8);
        }
        b.words(QRectF(w + 2, 0, 90, h), Qt::AlignLeft | Qt::AlignVCenter);
        return;
    }
    if (id == QLatin1String("ground")) {
        b.line(cx, 0, cx, h * 0.45);
        b.line(w * 0.1, h * 0.45, w * 0.9, h * 0.45);
        b.line(w * 0.26, h * 0.63, w * 0.74, h * 0.63);
        b.line(w * 0.42, h * 0.81, w * 0.58, h * 0.81);
        b.pin(QStringLiteral("GND"), cx, 0, kN);
        return;
    }
    if (id == QLatin1String("vcc")) {
        b.line(cx, h, cx, h * 0.45);
        b.line(w * 0.15, h * 0.45, w * 0.85, h * 0.45);
        b.pin(QStringLiteral("VCC"), cx, h, kS);
        b.words(QRectF(-30, -4, w + 60, h * 0.42), Qt::AlignHCenter | Qt::AlignBottom);
        return;
    }
    if (id == QLatin1String("npn") || id == QLatin1String("pnp")) {
        const qreal bx = w * 0.38, ex = w * 0.72;
        b.line(0, y, bx, y);
        b.line(bx, h * 0.27, bx, h * 0.73);
        b.path({QPointF(bx, h * 0.4), QPointF(ex, h * 0.2), QPointF(ex, 0)});
        b.path({QPointF(bx, h * 0.6), QPointF(ex, h * 0.8), QPointF(ex, h)});
        const QPointF a(bx, h * 0.6), c(ex, h * 0.8);
        if (id == QLatin1String("npn")) b.head(a + (c - a) * 0.85, c - a, 8);
        else b.head(a + (c - a) * 0.3, a - c, 8);
        b.ring(QPointF(w * 0.56, y), std::min(h * 0.38, w * 0.42));
        b.pin(QStringLiteral("B"), 0, y, kW);
        b.pin(QStringLiteral("C"), ex, 0, kN);
        b.pin(QStringLiteral("E"), ex, h, kS);
        b.words(QRectF(w + 2, 0, 90, h), Qt::AlignLeft | Qt::AlignVCenter);
        return;
    }
    if (id == QLatin1String("nmos") || id == QLatin1String("pmos")) {
        const bool p = id == QLatin1String("pmos");
        const qreal gx = w * 0.32, chx = w * 0.42, dx = w * 0.75;
        if (p) {
            b.ring(QPointF(gx - 3.5, y), 3.5);
            b.line(0, y, gx - 7, y);
        } else {
            b.line(0, y, gx, y);
        }
        b.line(gx, h * 0.3, gx, h * 0.7);
        b.line(chx, h * 0.26, chx, h * 0.4);
        b.line(chx, h * 0.44, chx, h * 0.56);
        b.line(chx, h * 0.6, chx, h * 0.74);
        b.path({QPointF(chx, h * 0.33), QPointF(dx, h * 0.33), QPointF(dx, 0)});
        b.path({QPointF(chx, h * 0.67), QPointF(dx, h * 0.67), QPointF(dx, h)});
        b.path({QPointF(chx, y), QPointF(dx, y), QPointF(dx, h * 0.67)});
        if (p) b.head(QPointF(chx + (dx - chx) * 0.75, y), QPointF(1, 0), 7);
        else b.head(QPointF(chx + 1, y), QPointF(-1, 0), 7);
        b.pin(QStringLiteral("G"), 0, y, kW);
        b.pin(QStringLiteral("D"), dx, 0, kN);
        b.pin(QStringLiteral("S"), dx, h, kS);
        b.words(QRectF(w + 2, 0, 90, h), Qt::AlignLeft | Qt::AlignVCenter);
        return;
    }
    if (id == QLatin1String("opAmp")) {
        const qreal ax = std::clamp(w * 0.16, 8.0, 20.0), bx = w - ax;
        const QPolygonF tri({QPointF(ax, 3), QPointF(bx, y), QPointF(ax, h - 3)});
        b.path(tri, true);
        b.body(tri);
        b.line(0, h * 0.3, ax, h * 0.3);
        b.line(0, h * 0.7, ax, h * 0.7);
        b.line(bx, y, w, y);
        b.text(ax + 7, h * 0.3, QStringLiteral("−"), kLeft, 13);
        b.text(ax + 7, h * 0.7, QStringLiteral("+"), kLeft, 13);
        b.pin(QStringLiteral("IN-"), 0, h * 0.3, kW);
        b.pin(QStringLiteral("IN+"), 0, h * 0.7, kW);
        b.pin(QStringLiteral("OUT"), w, y, kE);
        b.words(QRectF(0, h + 2, w, 22), Qt::AlignHCenter | Qt::AlignTop);
        return;
    }
    if (id == QLatin1String("transformer")) {
        const qreal la = w * 0.36, lb = w * 0.64, t0 = h * 0.18, t1 = h * 0.82, r = (t1 - t0) / 8;
        QList<QPointF> left, right;
        for (int i = 0; i < 4; ++i) {
            left << arc(QPointF(la, t0 + r * (2 * i + 1)), r * 1.1, r, -90, 90, 8).mid(i ? 1 : 0);
            right << arc(QPointF(lb, t0 + r * (2 * i + 1)), r * 1.1, r, 270, 90, 8).mid(i ? 1 : 0);
        }
        b.path(left, false, true);
        b.path(right, false, true);
        b.line(w * 0.47, t0 - 4, w * 0.47, t1 + 4);
        b.line(w * 0.53, t0 - 4, w * 0.53, t1 + 4);
        b.path({QPointF(0, t0), QPointF(la, t0)});
        b.path({QPointF(0, t1), QPointF(la, t1)});
        b.path({QPointF(lb, t0), QPointF(w, t0)});
        b.path({QPointF(lb, t1), QPointF(w, t1)});
        b.pin(QStringLiteral("P1"), 0, t0, kW);
        b.pin(QStringLiteral("P2"), 0, t1, kW);
        b.pin(QStringLiteral("S1"), w, t0, kE);
        b.pin(QStringLiteral("S2"), w, t1, kE);
        b.words(QRectF(0, h + 2, w, 22), Qt::AlignHCenter | Qt::AlignTop);
        return;
    }
    if (id == QLatin1String("antenna")) {
        b.line(cx, h, cx, h * 0.15);
        b.path({QPointF(w * 0.12, h * 0.05), QPointF(cx, h * 0.45), QPointF(w * 0.88, h * 0.05)});
        b.line(w * 0.12, h * 0.05, w * 0.88, h * 0.05);
        b.pin(QStringLiteral("1"), cx, h, kS);
        return;
    }
    if (id == QLatin1String("speaker")) {
        b.rect(QRectF(w * 0.3, h * 0.3, w * 0.16, h * 0.4));
        b.path({QPointF(w * 0.46, h * 0.3), QPointF(w * 0.7, h * 0.08), QPointF(w * 0.7, h * 0.92), QPointF(w * 0.46, h * 0.7)});
        b.line(0, h * 0.4, w * 0.3, h * 0.4);
        b.line(0, h * 0.6, w * 0.3, h * 0.6);
        b.pin(QStringLiteral("1"), 0, h * 0.4, kW);
        b.pin(QStringLiteral("2"), 0, h * 0.6, kW);
        return;
    }
    if (id == QLatin1String("connector")) {
        b.ring(QPointF(w - 6, y), 5);
        b.line(0, y, w - 11, y);
        b.pin(QStringLiteral("1"), 0, y, kW);
        b.words(QRectF(0, -20, w, 18), Qt::AlignHCenter | Qt::AlignBottom);
        return;
    }
}

// ---- chip-architecture blocks -------------------------------------------------------------------

void glyph(B &b, const QString &g, QPointF c, qreal s)
{
    const qreal k = s / 2;
    auto L = [&](qreal x1, qreal y1, qreal x2, qreal y2) { b.line(c.x() + x1 * k, c.y() + y1 * k, c.x() + x2 * k, c.y() + y2 * k); };
    auto R = [&](qreal x1, qreal y1, qreal x2, qreal y2) { b.rect(QRectF(QPointF(c.x() + x1 * k, c.y() + y1 * k), QPointF(c.x() + x2 * k, c.y() + y2 * k))); };
    if (g == QLatin1String("chip")) {
        R(-0.6, -0.6, 0.6, 0.6);
        for (qreal t : {-0.3, 0.0, 0.3}) {
            L(t, -0.6, t, -0.95);
            L(t, 0.6, t, 0.95);
            L(-0.6, t, -0.95, t);
            L(0.6, t, 0.95, t);
        }
    } else if (g == QLatin1String("stack")) {
        R(-0.9, -0.8, 0.9, -0.3);
        R(-0.9, -0.25, 0.9, 0.25);
        R(-0.9, 0.3, 0.9, 0.8);
    } else if (g == QLatin1String("grid")) {
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) R(-0.9 + i * 0.63, -0.9 + j * 0.63, -0.45 + i * 0.63, -0.45 + j * 0.63);
    } else if (g == QLatin1String("wave")) {
        QList<QPointF> pts;
        for (int i = 0; i <= 16; ++i) pts << QPointF(c.x() + (-0.9 + 1.8 * i / 16) * k, c.y() - std::sin(i / 16.0 * 2 * kPi) * 0.6 * k);
        b.path(pts, false, true);
    } else if (g == QLatin1String("lock")) {
        R(-0.65, -0.05, 0.65, 0.9);
        b.path(arc(QPointF(c.x(), c.y() - 0.05 * k), 0.42 * k, 0.6 * k, 180, 360, 8), false, true);
    } else if (g == QLatin1String("bug")) {
        b.oval(QRectF(c.x() - 0.45 * k, c.y() - 0.6 * k, 0.9 * k, 1.4 * k));
        for (qreal t : {-0.2, 0.2, 0.55}) {
            L(-0.45, t, -0.9, t - 0.15);
            L(0.45, t, 0.9, t - 0.15);
        }
    } else if (g == QLatin1String("plug")) {
        R(-0.6, -0.2, 0.6, 0.6);
        L(-0.3, -0.2, -0.3, -0.8);
        L(0.3, -0.2, 0.3, -0.8);
        L(0, 0.6, 0, 0.95);
    } else if (g == QLatin1String("net")) {
        b.ring(QPointF(c.x(), c.y() - 0.6 * k), 0.25 * k);
        b.ring(QPointF(c.x() - 0.65 * k, c.y() + 0.55 * k), 0.25 * k);
        b.ring(QPointF(c.x() + 0.65 * k, c.y() + 0.55 * k), 0.25 * k);
        L(-0.1, -0.38, -0.5, 0.35);
        L(0.1, -0.38, 0.5, 0.35);
        L(-0.4, 0.55, 0.4, 0.55);
    } else if (g == QLatin1String("clock")) {
        b.ring(c, 0.85 * k);
        L(0, 0, 0, -0.55);
        L(0, 0, 0.4, 0.2);
    } else if (g == QLatin1String("bolt")) {
        b.path({QPointF(c.x() + 0.2 * k, c.y() - 0.95 * k), QPointF(c.x() - 0.45 * k, c.y() + 0.1 * k), QPointF(c.x() + 0.05 * k, c.y() + 0.1 * k),
                QPointF(c.x() - 0.2 * k, c.y() + 0.95 * k), QPointF(c.x() + 0.45 * k, c.y() - 0.15 * k), QPointF(c.x() - 0.05 * k, c.y() - 0.15 * k)},
               true);
    } else if (g == QLatin1String("swap")) {
        L(-0.9, -0.35, 0.9, -0.35);
        b.head(QPointF(c.x() + 0.95 * k, c.y() - 0.35 * k), QPointF(1, 0), 0.4 * k);
        L(0.9, 0.35, -0.9, 0.35);
        b.head(QPointF(c.x() - 0.95 * k, c.y() + 0.35 * k), QPointF(-1, 0), 0.4 * k);
    } else if (g == QLatin1String("cross")) {
        R(-0.8, -0.8, 0.8, 0.8);
        L(-0.8, -0.8, 0.8, 0.8);
        L(-0.8, 0.8, 0.8, -0.8);
    } else if (g == QLatin1String("arrows")) {
        for (qreal t : {-0.45, 0.0, 0.45}) {
            L(-0.9, t, 0.6, t);
            b.head(QPointF(c.x() + 0.95 * k, c.y() + t * k), QPointF(1, 0), 0.35 * k);
        }
    } else if (g == QLatin1String("screen")) {
        R(-0.9, -0.7, 0.9, 0.45);
        L(0, 0.45, 0, 0.8);
        L(-0.4, 0.8, 0.4, 0.8);
    } else if (g == QLatin1String("eye")) {
        b.path(quad(QPointF(c.x() - 0.95 * k, c.y()), QPointF(c.x(), c.y() - 0.9 * k), QPointF(c.x() + 0.95 * k, c.y())), false, true);
        b.path(quad(QPointF(c.x() - 0.95 * k, c.y()), QPointF(c.x(), c.y() + 0.9 * k), QPointF(c.x() + 0.95 * k, c.y())), false, true);
        b.ring(c, 0.28 * k);
    } else if (g == QLatin1String("film")) {
        R(-0.9, -0.6, 0.9, 0.6);
        L(-0.45, -0.6, -0.45, 0.6);
        L(0.45, -0.6, 0.45, 0.6);
    } else if (g == QLatin1String("mail")) {
        R(-0.9, -0.6, 0.9, 0.6);
        b.path({QPointF(c.x() - 0.9 * k, c.y() - 0.6 * k), QPointF(c.x(), c.y() + 0.1 * k), QPointF(c.x() + 0.9 * k, c.y() - 0.6 * k)});
    } else if (g == QLatin1String("pins")) {
        for (int i = 0; i < 4; ++i) {
            b.ring(QPointF(c.x() + (-0.75 + i * 0.5) * k, c.y() - 0.3 * k), 0.16 * k);
            L(-0.75 + i * 0.5, -0.1, -0.75 + i * 0.5, 0.7);
        }
    } else if (g == QLatin1String("memory")) {
        R(-0.9, -0.55, 0.9, 0.55);
        for (qreal t : {-0.5, 0.0, 0.5}) {
            L(t, -0.55, t, -0.85);
            L(t, 0.55, t, 0.85);
        }
    } else if (g == QLatin1String("gear")) {
        b.ring(c, 0.45 * k);
        for (int i = 0; i < 8; ++i) {
            const qreal a = i * kPi / 4;
            L(std::cos(a) * 0.55, std::sin(a) * 0.55, std::cos(a) * 0.9, std::sin(a) * 0.9);
        }
    } else if (g == QLatin1String("route")) {
        b.ring(c, 0.3 * k);
        L(0, -0.3, 0, -0.95);
        L(0, 0.3, 0, 0.95);
        L(-0.3, 0, -0.95, 0);
        L(0.3, 0, 0.95, 0);
    }
}

struct Arch {
    const char *glyph;
    char kind;            // b: block; c: container; d: dashed container; x: bar (bus, interconnect); r: router; p: pipeline register
};

const QHash<QString, Arch> &archTable()
{
    static const QHash<QString, Arch> t = {
        {"cpuCore", {"chip", 'b'}}, {"cpuCluster", {"chip", 'c'}}, {"gpu", {"grid", 'b'}}, {"npu", {"grid", 'b'}}, {"dsp", {"wave", 'b'}},
        {"mcu", {"chip", 'b'}}, {"cacheL1", {"stack", 'b'}}, {"cacheL2", {"stack", 'b'}}, {"cacheL3", {"stack", 'b'}},
        {"sram", {"memory", 'b'}}, {"dram", {"memory", 'b'}}, {"bootRom", {"memory", 'b'}}, {"flash", {"memory", 'b'}},
        {"memController", {"memory", 'b'}}, {"ddrPhy", {"wave", 'b'}}, {"mmu", {"route", 'b'}}, {"iommu", {"route", 'b'}},
        {"interconnect", {"", 'x'}}, {"axiBus", {"", 'x'}}, {"ahbBus", {"", 'x'}}, {"apbBus", {"", 'x'}}, {"crossbar", {"cross", 'b'}},
        {"nocRouter", {"route", 'r'}}, {"bridge", {"swap", 'b'}}, {"dma", {"arrows", 'b'}}, {"irqController", {"bolt", 'b'}},
        {"pcie", {"plug", 'b'}}, {"usb", {"plug", 'b'}}, {"ethernet", {"net", 'b'}}, {"uart", {"pins", 'b'}}, {"spi", {"pins", 'b'}},
        {"i2c", {"pins", 'b'}}, {"gpio", {"pins", 'b'}}, {"timer", {"clock", 'b'}}, {"watchdog", {"clock", 'b'}},
        {"display", {"screen", 'b'}}, {"isp", {"eye", 'b'}}, {"videoCodec", {"film", 'b'}}, {"pll", {"wave", 'b'}},
        {"clockGen", {"clock", 'b'}}, {"resetController", {"bolt", 'b'}}, {"pmu", {"bolt", 'b'}}, {"rtc", {"clock", 'b'}},
        {"mailbox", {"mail", 'b'}}, {"crypto", {"lock", 'b'}}, {"debug", {"bug", 'b'}}, {"accelerator", {"gear", 'b'}},
        {"powerDomain", {"bolt", 'd'}}, {"clockDomain", {"clock", 'd'}}, {"soc", {"chip", 'c'}}, {"subsystem", {"", 'c'}},
        {"pipelineRegister", {"", 'p'}}, {"pipelineStage", {"", 'b'}}, {"queue", {"stack", 'b'}}, {"io", {"pins", 'b'}}};
    return t;
}

void arch(B &b, const QJsonObject &s, const QString &id)
{
    const Arch a = archTable().value(id, {"", 'b'});
    const qreal w = b.w, h = b.h;
    if (a.kind == 'x') {
        // A bar: ports along both long sides
        const QRectF body(0, 0, w, h);
        b.rounded(body, std::min<qreal>(8, h / 3));
        b.bodyRect(body);
        const int ports = count(s, "ports", 4, 1, 16);
        for (int i = 0; i < ports; ++i) {
            const qreal x = w * (i + 1) / (ports + 1);
            b.pin(QStringLiteral("T%1").arg(i + 1), x, 0, kN, -1);
            b.pin(QStringLiteral("B%1").arg(i + 1), x, h, kS, -1);
        }
        b.pin(QStringLiteral("W"), 0, h / 2, kW, -1);
        b.pin(QStringLiteral("E"), w, h / 2, kE, -1);
        b.words(body.adjusted(10, 2, -10, -2));
        return;
    }
    if (a.kind == 'p') {
        b.rect(QRectF(0, 0, w, h));
        b.bodyRect(QRectF(0, 0, w, h));
        for (int i = 0; i < 4; ++i) {
            const qreal y = h * (i + 1) / 5;
            b.pin(QStringLiteral("I%1").arg(i + 1), 0, y, kW, -1);
            b.pin(QStringLiteral("O%1").arg(i + 1), w, y, kE, -1);
        }
        b.path({QPointF(w * 0.2, h - 12), QPointF(w * 0.5, h - 4), QPointF(w * 0.8, h - 12)});
        b.words(QRectF(-40, -24, w + 80, 22), Qt::AlignHCenter | Qt::AlignBottom);
        return;
    }
    if (a.kind == 'r') {
        const QRectF body(0, 0, w, h);
        b.rounded(body, 8);
        b.bodyRect(body);
        b.pin(QStringLiteral("N"), w / 2, 0, kN, -1);
        b.pin(QStringLiteral("E"), w, h / 2, kE, -1);
        b.pin(QStringLiteral("S"), w / 2, h, kS, -1);
        b.pin(QStringLiteral("W"), 0, h / 2, kW, -1);
        b.pin(QStringLiteral("L"), w * 0.2, h, kS, -1);
        glyph(b, QLatin1String(a.glyph), QPointF(w / 2, h * 0.38), std::min(w, h) * 0.3);
        b.words(QRectF(4, h * 0.58, w - 8, h * 0.38));
        return;
    }
    const QRectF body(0, 0, w, h);
    const bool container = a.kind == 'c' || a.kind == 'd';
    if (id == QLatin1String("soc")) {
        b.rect(body);
        b.rect(body.adjusted(6, 6, -6, -6));
    } else if (id == QLatin1String("dram") || id == QLatin1String("flash")) {
        b.rect(body.adjusted(0, 6, 0, -6));
        for (int i = 0; i < 6; ++i) {
            const qreal x = w * (i + 1) / 7;
            b.line(x, 0, x, 6);
            b.line(x, h - 6, x, h);
        }
    } else {
        b.rounded(body, std::min<qreal>(container ? 12 : 9, std::min(w, h) / 4), a.kind == 'd');
    }
    b.bodyRect(body);
    for (qreal f : {0.25, 0.5, 0.75}) {
        b.pin(QStringLiteral("N%1").arg(int(f * 4)), w * f, 0, kN);
        b.pin(QStringLiteral("S%1").arg(int(f * 4)), w * f, h, kS);
    }
    for (int i = 0; i < 3; ++i) {
        const qreal f = (i + 1) / 4.0;
        b.pin(QStringLiteral("W%1").arg(i + 1), 0, h * f, kW);
        b.pin(QStringLiteral("E%1").arg(i + 1), w, h * f, kE);
    }
    const qreal g = std::clamp(std::min(w, h) * 0.2, 12.0, 20.0);
    if (container) {
        if (*a.glyph) glyph(b, QLatin1String(a.glyph), QPointF(w - g, g), g * 0.9);
        b.words(QRectF(12, 6, w - 24 - 2 * g, 26), Qt::AlignLeft | Qt::AlignVCenter);
        return;
    }
    if (*a.glyph) glyph(b, QLatin1String(a.glyph), QPointF(w - g * 0.95, g * 0.95), g * 0.8);
    b.words(body.adjusted(8, 6, -8 - (h < 70 ? g : 0), -6));
}

// ---- flowchart, UML, ER, containers, arrows -------------------------------------------------------

void outlined(B &b, const QPolygonF &p, const QRectF &words, bool smooth = false)
{
    b.path(p, true, smooth);
    b.body(p);
    b.words(words);
}

QPolygonF frac(const B &b, std::initializer_list<std::pair<qreal, qreal>> pts)
{
    QPolygonF out;
    for (const auto &p : pts) out << QPointF(p.first * b.w, p.second * b.h);
    return out;
}

// Compartments: the words split at lines of "--" (a class's name, its fields, its methods)
QList<QStringList> compartments(const QString &text)
{
    QList<QStringList> out{{}};
    for (const QString &line : text.split('\n')) {
        if (QRegularExpression(QStringLiteral("^\\s*-{2,}\\s*$")).match(line).hasMatch()) out << QStringList();
        else out.last() << line;
    }
    return out;
}

void general(B &b, const QJsonObject &s, const QString &id, const QString &text)
{
    const qreal w = b.w, h = b.h;
    const QRectF all(0, 0, w, h);
    if (id == QLatin1String("predefined")) {
        b.rect(all);
        b.bodyRect(all);
        b.line(w * 0.1, 0, w * 0.1, h);
        b.line(w * 0.9, 0, w * 0.9, h);
        b.words(all.adjusted(w * 0.12, 4, -w * 0.12, -4));
    } else if (id == QLatin1String("manualInput")) {
        outlined(b, frac(b, {{0, 0.3}, {1, 0}, {1, 1}, {0, 1}}), all.adjusted(8, h * 0.25, -8, -4));
    } else if (id == QLatin1String("manualOperation")) {
        outlined(b, frac(b, {{0, 0}, {1, 0}, {0.82, 1}, {0.18, 1}}), all.adjusted(w * 0.18, 4, -w * 0.18, -4));
    } else if (id == QLatin1String("preparation")) {
        outlined(b, frac(b, {{0.15, 0}, {0.85, 0}, {1, 0.5}, {0.85, 1}, {0.15, 1}, {0, 0.5}}), all.adjusted(w * 0.15, 4, -w * 0.15, -4));
    } else if (id == QLatin1String("offPage")) {
        outlined(b, frac(b, {{0, 0}, {1, 0}, {1, 0.65}, {0.5, 1}, {0, 0.65}}), all.adjusted(6, 4, -6, -h * 0.35));
    } else if (id == QLatin1String("delay")) {
        QPolygonF p({QPointF(w * 0.5, h), QPointF(0, h), QPointF(0, 0), QPointF(w * 0.5, 0)});
        for (const QPointF &q : arc(QPointF(w * 0.5, h / 2), w * 0.5, h / 2, -90, 90, 16).mid(1)) p << q;
        b.path({QPointF(w * 0.5, 0), QPointF(0, 0), QPointF(0, h), QPointF(w * 0.5, h)});
        b.path(arc(QPointF(w * 0.5, h / 2), w * 0.5, h / 2, 90, -90, 16), false, true);
        b.body(p);
        b.words(all.adjusted(6, 4, -w * 0.2, -4));
    } else if (id == QLatin1String("display")) {
        QPolygonF p({QPointF(w * 0.78, h), QPointF(w * 0.2, h), QPointF(0, h / 2), QPointF(w * 0.2, 0), QPointF(w * 0.78, 0)});
        b.path(p);
        b.path(arc(QPointF(w * 0.78, h / 2), w * 0.22, h / 2, -90, 90, 12), false, true);
        for (const QPointF &q : arc(QPointF(w * 0.78, h / 2), w * 0.22, h / 2, -90, 90, 12).mid(1)) p << q;
        b.body(p);
        b.words(all.adjusted(w * 0.2, 4, -w * 0.12, -4));
    } else if (id == QLatin1String("multiDocument")) {
        for (int k = 2; k >= 0; --k) {
            const qreal o = k * 6;
            const QRectF r(o, 12 - o, w - 12, h - 18);
            if (k == 0) {
                QList<QPointF> pts{QPointF(r.left(), r.bottom() - 6), QPointF(r.left(), r.top()), QPointF(r.right(), r.top()), QPointF(r.right(), r.bottom() - 12)};
                b.path(pts);
                b.path(quad(QPointF(r.right(), r.bottom() - 12), QPointF(r.left() + r.width() * 0.6, r.bottom() - 26), QPointF(r.left(), r.bottom() - 6)), false, true);
                b.body(rectPoly(r));
                b.words(r.adjusted(6, 4, -6, -14));
            } else {
                b.path({QPointF(r.left(), r.top() + 4), QPointF(r.left(), r.top()), QPointF(r.right(), r.top()), QPointF(r.right(), r.bottom() - 14)});
            }
        }
    } else if (id == QLatin1String("storedData")) {
        QList<QPointF> left = arc(QPointF(w * 0.15, h / 2), w * 0.15, h / 2, 270, 90, 14);
        QList<QPointF> right = arc(QPointF(w, h / 2), w * 0.12, h / 2, 270, 90, 14);
        b.path(left, false, true);
        b.line(w * 0.15, 0, w, 0);
        b.line(w * 0.15, h, w, h);
        b.path(right, false, true);
        b.bodyRect(all);
        b.words(all.adjusted(w * 0.15, 4, -w * 0.15, -4));
    } else if (id == QLatin1String("merge")) {
        outlined(b, frac(b, {{0, 0}, {1, 0}, {0.5, 1}}), all.adjusted(w * 0.2, 4, -w * 0.2, -h * 0.4));
    } else if (id == QLatin1String("extract")) {
        outlined(b, frac(b, {{0.5, 0}, {1, 1}, {0, 1}}), all.adjusted(w * 0.2, h * 0.4, -w * 0.2, -4));
    } else if (id == QLatin1String("sort")) {
        outlined(b, frac(b, {{0.5, 0}, {1, 0.5}, {0.5, 1}, {0, 0.5}}), all.adjusted(w * 0.2, h * 0.2, -w * 0.2, -h * 0.2));
        b.line(0, h / 2, w, h / 2);
    } else if (id == QLatin1String("collate")) {
        b.path(frac(b, {{0, 0}, {1, 0}, {0, 1}, {1, 1}}), true);
        b.body(frac(b, {{0, 0}, {1, 0}, {0.5, 0.5}, {1, 1}, {0, 1}, {0.5, 0.5}}));
    } else if (id == QLatin1String("loopLimit")) {
        outlined(b, frac(b, {{0.15, 0}, {0.85, 0}, {1, 0.25}, {1, 1}, {0, 1}, {0, 0.25}}), all.adjusted(8, h * 0.15, -8, -4));
    } else if (id == QLatin1String("card")) {
        outlined(b, frac(b, {{0.2, 0}, {1, 0}, {1, 1}, {0, 1}, {0, 0.25}}), all.adjusted(8, h * 0.15, -8, -4));
    } else if (id == QLatin1String("internalStorage")) {
        b.rect(all);
        b.bodyRect(all);
        b.line(w * 0.15, 0, w * 0.15, h);
        b.line(0, h * 0.22, w, h * 0.22);
        b.words(all.adjusted(w * 0.16, h * 0.22, -4, -4));
    } else if (id == QLatin1String("summingJunction") || id == QLatin1String("orJunction")) {
        b.oval(all);
        b.body(Rough::ellipsePts(all, 24));
        const qreal k = id == QLatin1String("summingJunction") ? 0.3535 : 0.5;
        if (id == QLatin1String("summingJunction")) {
            b.line(w * (0.5 - k), h * (0.5 - k), w * (0.5 + k), h * (0.5 + k));
            b.line(w * (0.5 - k), h * (0.5 + k), w * (0.5 + k), h * (0.5 - k));
        } else {
            b.line(0, h / 2, w, h / 2);
            b.line(w / 2, 0, w / 2, h);
        }
    } else if (id == QLatin1String("cube")) {
        const qreal d = std::min(w, h) * 0.22;
        const QPolygonF p({QPointF(0, d), QPointF(d, 0), QPointF(w, 0), QPointF(w, h - d), QPointF(w - d, h), QPointF(0, h)});
        outlined(b, p, QRectF(0, d, w - d, h - d).adjusted(6, 4, -6, -4));
        b.path({QPointF(0, d), QPointF(w - d, d), QPointF(w, 0)});
        b.line(w - d, d, w - d, h);
    } else if (id == QLatin1String("cylinder")) {
        const qreal e = std::min(h * 0.15, 18.0);
        b.oval(QRectF(0, 0, w, 2 * e));
        b.line(0, e, 0, h - e);
        b.line(w, e, w, h - e);
        b.path(arc(QPointF(w / 2, h - e), w / 2, e, 0, 180, 16), false, true);
        b.bodyRect(all);
        b.words(all.adjusted(6, 2 * e + 2, -6, -e));
    } else if (id == QLatin1String("umlClass") || id == QLatin1String("umlInterface") || id == QLatin1String("erEntity")
               || id == QLatin1String("erTable")) {
        b.rect(all);
        b.bodyRect(all);
        b.d.ownText = true;
        const QList<QStringList> parts = compartments(text);
        const bool iface = id == QLatin1String("umlInterface");
        const qreal line = 18, head = iface ? 40 : 30;
        qreal y = 0;
        for (int i = 0; i < parts.size(); ++i) {
            if (i == 0) {
                if (iface) b.text(w / 2, 11, QStringLiteral("«interface»"), kCentre, 10.5);
                const QStringList names = parts[0];
                b.d.labels << Label{QPointF(w / 2, head - 14), names.join(' ').trimmed(), kCentre, 13, true, false, false, true};
                y = head;
                if (parts.size() > 1 || id != QLatin1String("umlClass")) b.line(0, y, w, y);
                continue;
            }
            if (y > 0 && i > 1) b.line(0, y, w, y);
            for (const QString &l : parts[i]) {
                if (y + line > h) break;
                const bool key = l.trimmed().startsWith(QLatin1String("PK")) || l.trimmed().startsWith('#') ;
                b.d.labels << Label{QPointF(8, y + line / 2 + 2), l, kLeft, 11.5, false, false, key && id != QLatin1String("umlClass"), true};
                y += line;
                if (id == QLatin1String("erTable") && y < h - 2) b.line(0, y + 2, w, y + 2);
            }
            y += 6;
        }
        b.words(all.adjusted(6, 4, -6, -4), Qt::AlignLeft | Qt::AlignTop);
    } else if (id == QLatin1String("umlActor")) {
        const qreal hr = std::min(w, h) * 0.13;
        b.ring(QPointF(w / 2, hr + 1), hr);
        b.line(w / 2, 2 * hr + 1, w / 2, h * 0.62);
        b.line(w * 0.12, h * 0.38, w * 0.88, h * 0.38);
        b.line(w / 2, h * 0.62, w * 0.18, h);
        b.line(w / 2, h * 0.62, w * 0.82, h);
        b.words(QRectF(-40, h + 2, w + 80, 22), Qt::AlignHCenter | Qt::AlignTop);
    } else if (id == QLatin1String("umlComponent")) {
        const QRectF body(12, 0, w - 12, h);
        b.rect(body);
        b.bodyRect(body);
        b.rect(QRectF(0, h * 0.22, 24, h * 0.16));
        b.rect(QRectF(0, h * 0.58, 24, h * 0.16));
        b.words(body.adjusted(16, 4, -6, -4));
    } else if (id == QLatin1String("umlPackage")) {
        const qreal t = std::min(h * 0.18, 22.0);
        const QPolygonF p({QPointF(0, 0), QPointF(w * 0.4, 0), QPointF(w * 0.45, t), QPointF(w, t), QPointF(w, h), QPointF(0, h)});
        outlined(b, p, QRectF(8, t + 4, w - 16, 24), false);
        b.d.wordsAlign = Qt::AlignLeft | Qt::AlignTop;
        b.line(0, t, w * 0.45, t);
    } else if (id == QLatin1String("umlLifeline")) {
        const QRectF head(0, 0, w, std::min<qreal>(44, h * 0.3));
        b.rect(head);
        b.bodyRect(head);
        b.path({QPointF(w / 2, head.bottom()), QPointF(w / 2, h)}, false, false, true);
        b.words(head.adjusted(4, 2, -4, -2));
    } else if (id == QLatin1String("umlState")) {
        b.rounded(all, std::min(w, h) * 0.3);
        b.bodyRect(all);
        b.words(all.adjusted(8, 4, -8, -4));
    } else if (id == QLatin1String("umlInitial")) {
        b.dot(all.center(), std::min(w, h) / 2);
        b.body(Rough::ellipsePts(all, 24));
    } else if (id == QLatin1String("umlFinal")) {
        b.oval(all);
        b.dot(all.center(), std::min(w, h) * 0.3);
        b.body(Rough::ellipsePts(all, 24));
    } else if (id == QLatin1String("umlFork")) {
        b.solid(rectPoly(all));
        b.bodyRect(all);
    } else if (id == QLatin1String("erWeakEntity")) {
        b.rect(all);
        b.rect(all.adjusted(5, 5, -5, -5));
        b.bodyRect(all);
        b.words(all.adjusted(8, 6, -8, -6));
    } else if (id == QLatin1String("erWeakRelationship")) {
        outlined(b, frac(b, {{0.5, 0}, {1, 0.5}, {0.5, 1}, {0, 0.5}}), all.adjusted(w * 0.22, h * 0.22, -w * 0.22, -h * 0.22));
        b.path(frac(b, {{0.5, 0.1}, {0.9, 0.5}, {0.5, 0.9}, {0.1, 0.5}}), true);
    } else if (id == QLatin1String("erKeyAttribute") || id == QLatin1String("erMultiValued") || id == QLatin1String("erDerived")) {
        b.oval(all);
        b.body(Rough::ellipsePts(all, 24));
        if (id == QLatin1String("erMultiValued")) b.oval(all.adjusted(5, 5, -5, -5));
        if (id == QLatin1String("erDerived")) {
            b.d.rings.clear();
            b.path(Rough::ellipsePts(all, 36), true, true, true);
        }
        b.words(all.adjusted(w * 0.15, h * 0.15, -w * 0.15, -h * 0.15));
        if (id == QLatin1String("erKeyAttribute")) {
            b.d.ownText = true;
            b.d.labels << Label{all.center(), text, kCentre, 13, false, false, true, true};
        }
    } else if (id == QLatin1String("container") || id == QLatin1String("swimlane")) {
        const qreal band = std::min<qreal>(32, h * 0.2);
        b.rect(all);
        b.bodyRect(all);
        b.line(0, band, w, band);
        b.words(QRectF(10, 0, w - 20, band), id == QLatin1String("swimlane") ? int(Qt::AlignCenter) : int(Qt::AlignLeft | Qt::AlignVCenter));
    } else if (id == QLatin1String("pool")) {
        const int lanes = count(s, "lanes", 3, 1, 12);
        const qreal band = 30, col = std::min<qreal>(110, w * 0.25);
        b.rect(all);
        b.bodyRect(all);
        b.line(0, band, w, band);
        b.line(col, band, col, h);
        b.d.ownText = true;
        const QStringList lines = text.split('\n');
        b.d.labels << Label{QPointF(w / 2, band / 2), lines.value(0), kCentre, 13, true, false, false, true};
        for (int i = 0; i < lanes; ++i) {
            const qreal y0 = band + (h - band) * i / lanes, y1 = band + (h - band) * (i + 1) / lanes;
            if (i) b.line(0, y0, w, y0);
            b.d.labels << Label{QPointF(col / 2, (y0 + y1) / 2), lines.value(i + 1, QCoreApplication::translate("Whiteboard", "Lane %1").arg(i + 1)),
                                kCentre, 12, false, false, false, true};
        }
        b.words(QRectF(4, 2, w - 8, band - 4));
    } else if (id == QLatin1String("group")) {
        b.rounded(all, 12, true);
        b.bodyRect(all);
        b.words(QRectF(12, 4, w - 24, 26), Qt::AlignLeft | Qt::AlignVCenter);
    } else if (id == QLatin1String("infoCard")) {
        b.rounded(all, 10);
        b.bodyRect(all);
        b.words(all.adjusted(12, 10, -12, -10), Qt::AlignLeft | Qt::AlignTop);
    } else if (id == QLatin1String("chevron")) {
        outlined(b, frac(b, {{0, 0}, {0.75, 0}, {1, 0.5}, {0.75, 1}, {0, 1}, {0.25, 0.5}}), all.adjusted(w * 0.25, 4, -w * 0.2, -4));
    } else if (id == QLatin1String("notchedArrow")) {
        outlined(b, frac(b, {{0, 0.3}, {0.6, 0.3}, {0.6, 0.05}, {1, 0.5}, {0.6, 0.95}, {0.6, 0.7}, {0, 0.7}, {0.12, 0.5}}),
                 all.adjusted(w * 0.14, h * 0.3, -w * 0.4, -h * 0.3));
    } else if (id == QLatin1String("upDownArrow")) {
        outlined(b, frac(b, {{0.5, 0}, {0.95, 0.3}, {0.68, 0.3}, {0.68, 0.7}, {0.95, 0.7}, {0.5, 1}, {0.05, 0.7}, {0.32, 0.7}, {0.32, 0.3}, {0.05, 0.3}}),
                 QRectF());
    } else if (id == QLatin1String("quadArrow")) {
        outlined(b, frac(b, {{0.5, 0}, {0.65, 0.15}, {0.57, 0.15}, {0.57, 0.43}, {0.85, 0.43}, {0.85, 0.35}, {1, 0.5}, {0.85, 0.65}, {0.85, 0.57},
                             {0.57, 0.57}, {0.57, 0.85}, {0.65, 0.85}, {0.5, 1}, {0.35, 0.85}, {0.43, 0.85}, {0.43, 0.57}, {0.15, 0.57},
                             {0.15, 0.65}, {0, 0.5}, {0.15, 0.35}, {0.15, 0.43}, {0.43, 0.43}, {0.43, 0.15}, {0.35, 0.15}}),
                 QRectF());
    } else if (id == QLatin1String("thought")) {
        const QRectF cloud(0, 0, w, h * 0.72);
        QPolygonF pts;
        for (int i = 0; i < 24; ++i) {
            const qreal a = i / 24.0 * kPi * 2, k = 0.84 + 0.16 * std::abs(std::sin(a * 3));
            pts << QPointF(cloud.center().x() + std::cos(a) * cloud.width() / 2 * k, cloud.center().y() + std::sin(a) * cloud.height() / 2 * k);
        }
        b.path(pts, true, true);
        b.body(pts);
        b.ring(QPointF(w * 0.28, h * 0.82), std::min(w, h) * 0.06);
        b.ring(QPointF(w * 0.18, h * 0.94), std::min(w, h) * 0.035);
        b.words(cloud.adjusted(w * 0.15, cloud.height() * 0.15, -w * 0.15, -cloud.height() * 0.15));
    } else if (id == QLatin1String("banner")) {
        outlined(b, frac(b, {{0, 0.15}, {1, 0.15}, {0.9, 0.5}, {1, 0.85}, {0, 0.85}, {0.1, 0.5}}), all.adjusted(w * 0.12, h * 0.15, -w * 0.12, -h * 0.15));
    }
}

// ---- the parts table ----------------------------------------------------------------------------

enum class Family { Gate, Flop, Block, Mux, Alu, Electronic, Arch, General, Wave };

struct Def {
    Family family;
    QSizeF size;
    QStringList settings;
    QString ref;
    QString fill;          // a light fill by default ("" none)
    QString text;          // default words
};

const QHash<QString, Def> &defs()
{
    static const QHash<QString, Def> t = [] {
        QHash<QString, Def> d;
        auto add = [&](const char *id, Family f, QSizeF size, QStringList settings = {}, const char *ref = "", const char *fill = "",
                       const char *text = "") {
            d.insert(QLatin1String(id), Def{f, size, settings, QLatin1String(ref), QLatin1String(fill), QString::fromUtf8(text)});
        };
        const QStringList gateSettings{"inputs", "invert", "iec"};
        for (const char *g : {"and", "or", "xor"}) add(g, Family::Gate, {100, 60}, gateSettings, "U");
        add("buffer", Family::Gate, {90, 50}, {"invert", "iec"}, "U");
        add("tristate", Family::Gate, {90, 64}, {"invert", "iec"}, "U");
        for (const char *f : {"dff", "jkff", "tff", "srff"}) add(f, Family::Flop, {110, 120}, {"negClock", "setReset"}, "U");
        for (const char *f : {"dlatch", "srlatch"}) add(f, Family::Flop, {110, 110}, {"setReset"}, "U");
        add("mux", Family::Mux, {80, 90}, {"ways"}, "U");
        add("demux", Family::Mux, {80, 90}, {"ways"}, "U");
        add("encoder", Family::Block, {}, {"ways"}, "U");
        add("decoder", Family::Block, {}, {"ways"}, "U");
        for (const char *b : {"halfAdder", "fullAdder"}) add(b, Family::Block, {}, {}, "U");
        for (const char *b : {"adder", "comparator", "multiplier", "shifter", "register", "shiftRegister", "counter", "ram", "dualPortRam",
                              "rom", "fifo", "registerFile", "pc", "signExtend", "cam", "lfsr"})
            add(b, Family::Block, {}, {"bits"}, "U");
        add("clockDivider", Family::Block, {}, {}, "U");
        add("synchronizer", Family::Block, {}, {}, "U");
        add("alu", Family::Alu, {120, 150}, {"bits"}, "U");

        add("resistor", Family::Electronic, {100, 36}, {"iec"}, "R", "", "10k");
        add("potentiometer", Family::Electronic, {100, 50}, {"iec"}, "RV", "", "10k");
        add("capacitor", Family::Electronic, {80, 44}, {}, "C", "", "100n");
        add("polarCapacitor", Family::Electronic, {80, 44}, {}, "C", "", "10µ");
        add("inductor", Family::Electronic, {100, 36}, {}, "L", "", "10µH");
        for (const char *dd : {"diode", "zener", "schottky", "photodiode"}) add(dd, Family::Electronic, {90, 40}, {}, "D");
        add("led", Family::Electronic, {90, 48}, {}, "D");
        add("fuse", Family::Electronic, {90, 36}, {}, "F");
        add("crystal", Family::Electronic, {90, 44}, {}, "Y", "", "16 MHz");
        add("switch", Family::Electronic, {90, 44}, {}, "SW");
        add("pushButton", Family::Electronic, {90, 44}, {}, "SW");
        add("lamp", Family::Electronic, {90, 44}, {}, "LP");
        add("motor", Family::Electronic, {90, 48}, {}, "M");
        add("battery", Family::Electronic, {90, 48}, {}, "BT", "", "9 V");
        add("dcSource", Family::Electronic, {50, 90}, {}, "V", "", "5 V");
        add("acSource", Family::Electronic, {50, 90}, {}, "V", "", "230 V");
        add("currentSource", Family::Electronic, {50, 90}, {}, "I", "", "1 mA");
        add("ground", Family::Electronic, {40, 40});
        add("vcc", Family::Electronic, {40, 40}, {}, "", "", "VCC");
        add("npn", Family::Electronic, {70, 84}, {}, "Q");
        add("pnp", Family::Electronic, {70, 84}, {}, "Q");
        add("nmos", Family::Electronic, {70, 84}, {}, "Q");
        add("pmos", Family::Electronic, {70, 84}, {}, "Q");
        add("opAmp", Family::Electronic, {110, 90}, {}, "U");
        add("transformer", Family::Electronic, {100, 84}, {}, "T");
        add("antenna", Family::Electronic, {44, 64}, {}, "AE");
        add("speaker", Family::Electronic, {60, 60}, {}, "LS");
        add("connector", Family::Electronic, {70, 24}, {}, "J");

        const char *cpu = "#BFDBFE", *mem = "#BBF7D0", *net = "#E9D5FF", *io = "#FDE68A", *sys = "#FECACA", *acc = "#FBCFE8";
        add("cpuCore", Family::Arch, {150, 90}, {}, "", cpu, "CPU core");
        add("cpuCluster", Family::Arch, {340, 220}, {}, "", "", "CPU cluster");
        add("gpu", Family::Arch, {160, 100}, {}, "", acc, "GPU");
        add("npu", Family::Arch, {160, 100}, {}, "", acc, "NPU");
        add("dsp", Family::Arch, {140, 80}, {}, "", acc, "DSP");
        add("accelerator", Family::Arch, {150, 90}, {}, "", acc, "Accelerator");
        add("mcu", Family::Arch, {140, 80}, {}, "", cpu, "Microcontroller");
        add("cacheL1", Family::Arch, {130, 64}, {}, "", mem, "L1 cache");
        add("cacheL2", Family::Arch, {150, 70}, {}, "", mem, "L2 cache");
        add("cacheL3", Family::Arch, {200, 76}, {}, "", mem, "L3 cache");
        add("sram", Family::Arch, {130, 70}, {}, "", mem, "SRAM");
        add("dram", Family::Arch, {130, 90}, {}, "", mem, "DRAM");
        add("bootRom", Family::Arch, {130, 64}, {}, "", mem, "Boot ROM");
        add("flash", Family::Arch, {130, 84}, {}, "", mem, "Flash");
        add("memController", Family::Arch, {170, 80}, {}, "", mem, "Memory controller");
        add("ddrPhy", Family::Arch, {130, 70}, {}, "", mem, "DDR PHY");
        add("mmu", Family::Arch, {130, 64}, {}, "", cpu, "MMU / TLB");
        add("iommu", Family::Arch, {130, 64}, {}, "", net, "IOMMU");
        add("interconnect", Family::Arch, {460, 56}, {"ports"}, "", net, "Coherent interconnect");
        add("axiBus", Family::Arch, {420, 50}, {"ports"}, "", net, "AXI bus");
        add("ahbBus", Family::Arch, {420, 50}, {"ports"}, "", net, "AHB bus");
        add("apbBus", Family::Arch, {420, 50}, {"ports"}, "", net, "APB bus");
        add("crossbar", Family::Arch, {150, 110}, {}, "", net, "Crossbar");
        add("nocRouter", Family::Arch, {90, 90}, {}, "", net, "R");
        add("bridge", Family::Arch, {130, 60}, {}, "", net, "Bridge");
        add("queue", Family::Arch, {130, 60}, {}, "", net, "Queue");
        add("dma", Family::Arch, {130, 70}, {}, "", sys, "DMA");
        add("irqController", Family::Arch, {170, 70}, {}, "", sys, "Interrupt controller");
        add("pcie", Family::Arch, {130, 70}, {}, "", io, "PCIe");
        add("usb", Family::Arch, {130, 70}, {}, "", io, "USB");
        add("ethernet", Family::Arch, {130, 70}, {}, "", io, "Ethernet");
        add("uart", Family::Arch, {110, 60}, {}, "", io, "UART");
        add("spi", Family::Arch, {110, 60}, {}, "", io, "SPI");
        add("i2c", Family::Arch, {110, 60}, {}, "", io, "I²C");
        add("gpio", Family::Arch, {110, 60}, {}, "", io, "GPIO");
        add("io", Family::Arch, {110, 60}, {}, "", io, "I/O");
        add("timer", Family::Arch, {110, 60}, {}, "", io, "Timers");
        add("watchdog", Family::Arch, {120, 60}, {}, "", io, "Watchdog");
        add("display", Family::Arch, {140, 70}, {}, "", io, "Display controller");
        add("isp", Family::Arch, {130, 70}, {}, "", io, "Camera ISP");
        add("videoCodec", Family::Arch, {130, 70}, {}, "", io, "Video codec");
        add("pll", Family::Arch, {110, 64}, {}, "", sys, "PLL");
        add("clockGen", Family::Arch, {150, 64}, {}, "", sys, "Clock generator");
        add("resetController", Family::Arch, {150, 64}, {}, "", sys, "Reset controller");
        add("pmu", Family::Arch, {150, 70}, {}, "", sys, "Power management");
        add("rtc", Family::Arch, {110, 60}, {}, "", sys, "RTC");
        add("mailbox", Family::Arch, {120, 60}, {}, "", sys, "Mailbox");
        add("crypto", Family::Arch, {140, 70}, {}, "", sys, "Security / crypto");
        add("debug", Family::Arch, {130, 64}, {}, "", sys, "Debug / JTAG");
        add("powerDomain", Family::Arch, {360, 240}, {}, "", "", "Power domain");
        add("clockDomain", Family::Arch, {360, 240}, {}, "", "", "Clock domain");
        add("soc", Family::Arch, {620, 420}, {}, "", "", "SoC");
        add("subsystem", Family::Arch, {340, 220}, {}, "", "", "Subsystem");
        add("pipelineRegister", Family::Arch, {34, 220}, {}, "", "#E2E8F0", "IF/ID");
        add("pipelineStage", Family::Arch, {130, 80}, {}, "", cpu, "Fetch");

        for (const char *g : {"predefined", "manualInput", "manualOperation", "preparation", "offPage", "delay", "storedData",
                              "merge", "extract", "sort", "collate", "loopLimit", "card", "internalStorage"})
            add(g, Family::General, {150, 90});
        add("displayShape", Family::General, {160, 90});
        add("multiDocument", Family::General, {150, 100});
        add("summingJunction", Family::General, {50, 50});
        add("orJunction", Family::General, {50, 50});
        add("cube", Family::General, {130, 110});
        add("cylinder", Family::General, {110, 130});
        add("umlClass", Family::General, {200, 150}, {}, "", "", "ClassName\n--\n+ field: Type\n--\n+ method(): Type");
        add("umlInterface", Family::General, {200, 120}, {}, "", "", "Name\n--\n+ method(): Type");
        add("umlActor", Family::General, {50, 90}, {}, "", "", "Actor");
        add("umlComponent", Family::General, {170, 90}, {}, "", "", "Component");
        add("umlPackage", Family::General, {200, 140}, {}, "", "", "package");
        add("umlLifeline", Family::General, {130, 320}, {}, "", "", "Object");
        add("umlState", Family::General, {150, 80}, {}, "", "", "State");
        add("umlInitial", Family::General, {28, 28});
        add("umlFinal", Family::General, {32, 32});
        add("umlFork", Family::General, {180, 10});
        add("erEntity", Family::General, {190, 140}, {}, "", "", "Entity\n--\nPK id\nname");
        add("erTable", Family::General, {200, 150}, {}, "", "", "table\n--\nPK id: int\nname: text\ncreated: date");
        add("erWeakEntity", Family::General, {160, 80}, {}, "", "", "Weak entity");
        add("erWeakRelationship", Family::General, {150, 100}, {}, "", "", "has");
        add("erKeyAttribute", Family::General, {140, 70}, {}, "", "", "id");
        add("erMultiValued", Family::General, {140, 70}, {}, "", "", "phones");
        add("erDerived", Family::General, {140, 70}, {}, "", "", "age");
        add("container", Family::General, {320, 220}, {}, "", "", "Container");
        add("swimlane", Family::General, {220, 360}, {}, "", "", "Lane");
        add("pool", Family::General, {560, 330}, {"lanes"}, "", "", "Pool\nLane 1\nLane 2\nLane 3");
        add("group", Family::General, {320, 220}, {}, "", "", "Group");
        add("infoCard", Family::General, {200, 120}, {}, "", "", "Title");
        add("chevron", Family::General, {150, 70});
        add("notchedArrow", Family::General, {160, 80});
        add("upDownArrow", Family::General, {70, 150});
        add("timing", Family::Wave, {420, 140}, {}, "", "",
            "clk:  p.......\nreq:  0.1..0..\ndata: x.=.=.x.  addr data\nack:  0..1.0..");
        add("analogWave", Family::Wave, {260, 120}, {"wave", "cycles", "duty", "axes"}, "", "", "v(t)");
        add("quadArrow", Family::General, {130, 130});
        add("thought", Family::General, {170, 130});
        add("banner", Family::General, {200, 70});
        return d;
    }();
    return t;
}

QJsonObject defaultSettings(const QString &part)
{
    QJsonObject s;
    if (part == QLatin1String("encoder") || part == QLatin1String("decoder")) s["ways"] = 4;
    else s["ways"] = 2;
    s["inputs"] = 2;
    s["bits"] = part == QLatin1String("alu") ? 32 : 8;
    s["ports"] = 4;
    s["lanes"] = 3;
    if (part == QLatin1String("analogWave")) {
        s["wave"] = QStringLiteral("sine");
        s["cycles"] = 2;
        s["duty"] = 30;
        s["axes"] = true;
    }
    return s;
}

// ---- the catalog ------------------------------------------------------------------------------

QList<Item> buildCatalog()
{
    QList<Item> c;
    auto add = [&](const char *category, const char *id, const char *name, const char *part = nullptr, QJsonObject settings = {},
                   const char *keywords = "") {
        c << Item{QLatin1String(id), QLatin1String(part ? part : id), QString::fromUtf8(name), QLatin1String(category),
                  QString::fromUtf8(keywords), settings};
    };
    // Basic
    add("Basic", "shape.rect", "Rectangle", nullptr, {}, "box square");
    add("Basic", "shape.round", "Rounded rectangle", nullptr, {}, "box rounded");
    add("Basic", "shape.square", "Square");
    add("Basic", "shape.ellipse", "Ellipse", nullptr, {}, "oval");
    add("Basic", "shape.circle", "Circle", nullptr, {}, "round");
    add("Basic", "shape.diamond", "Diamond", nullptr, {}, "rhombus decision");
    add("Basic", "shape.triangle", "Triangle");
    add("Basic", "poly.rightTriangle", "Right triangle");
    add("Basic", "poly.hexagon", "Hexagon");
    add("Basic", "poly.pentagon", "Pentagon");
    add("Basic", "poly.octagon", "Octagon", nullptr, {}, "stop");
    add("Basic", "poly.parallelogram", "Parallelogram");
    add("Basic", "poly.trapezoid", "Trapezoid");
    add("Basic", "poly.star", "Star");
    add("Basic", "poly.plus", "Plus", nullptr, {}, "cross");
    add("Basic", "cylinder", "Cylinder", nullptr, {}, "database drum");
    add("Basic", "cube", "Cube", nullptr, {}, "box 3d");
    add("Basic", "cloud", "Cloud", nullptr, {}, "internet");
    // Flowchart
    add("Flowchart", "process", "Process", nullptr, {}, "step");
    add("Flowchart", "decision", "Decision", nullptr, {}, "if branch");
    add("Flowchart", "terminal", "Start, end", nullptr, {}, "terminator begin stop");
    add("Flowchart", "data", "Data", nullptr, {}, "input output io");
    add("Flowchart", "document", "Document");
    add("Flowchart", "multiDocument", "Documents", nullptr, {}, "multiple");
    add("Flowchart", "database", "Database", nullptr, {}, "store");
    add("Flowchart", "predefined", "Predefined process", nullptr, {}, "subroutine");
    add("Flowchart", "manualInput", "Manual input");
    add("Flowchart", "manualOperation", "Manual operation");
    add("Flowchart", "preparation", "Preparation", nullptr, {}, "hexagon");
    add("Flowchart", "offPage", "Off-page link", nullptr, {}, "connector");
    add("Flowchart", "delay", "Delay");
    add("Flowchart", "displayShape", "Display");
    add("Flowchart", "storedData", "Stored data");
    add("Flowchart", "internalStorage", "Internal storage");
    add("Flowchart", "merge", "Merge");
    add("Flowchart", "extract", "Extract");
    add("Flowchart", "sort", "Sort");
    add("Flowchart", "collate", "Collate");
    add("Flowchart", "loopLimit", "Loop limit");
    add("Flowchart", "card", "Card");
    add("Flowchart", "summingJunction", "Summing junction");
    add("Flowchart", "orJunction", "Or");
    // Arrows and callouts
    add("Arrows and callouts", "blockArrow", "Arrow");
    add("Arrows and callouts", "doubleArrow", "Both ways");
    add("Arrows and callouts", "upDownArrow", "Up and down");
    add("Arrows and callouts", "quadArrow", "Four ways");
    add("Arrows and callouts", "notchedArrow", "Notched arrow");
    add("Arrows and callouts", "chevron", "Chevron", nullptr, {}, "step");
    add("Arrows and callouts", "curvedArrow", "Curved");
    add("Arrows and callouts", "speech", "Speech");
    add("Arrows and callouts", "thought", "Thought");
    add("Arrows and callouts", "callout", "Callout");
    add("Arrows and callouts", "banner", "Banner");
    add("Arrows and callouts", "note", "Note");
    // Containers
    add("Containers", "container", "Container", nullptr, {}, "box titled");
    add("Containers", "group", "Group", nullptr, {}, "dashed boundary");
    add("Containers", "swimlane", "Lane", nullptr, {}, "swimlane column");
    add("Containers", "pool", "Pool with lanes", nullptr, {}, "swimlanes bpmn");
    add("Containers", "infoCard", "Card");
    // UML
    add("UML", "umlClass", "Class");
    add("UML", "umlInterface", "Interface");
    add("UML", "umlActor", "Actor", nullptr, {}, "person user stick");
    add("UML", "usecase", "Use case", "shape.ellipse");
    add("UML", "umlComponent", "Component");
    add("UML", "umlPackage", "Package", nullptr, {}, "folder namespace");
    add("UML", "umlLifeline", "Lifeline", nullptr, {}, "sequence object");
    add("UML", "umlState", "State");
    add("UML", "umlInitial", "Start state", nullptr, {}, "initial");
    add("UML", "umlFinal", "End state", nullptr, {}, "final");
    add("UML", "umlFork", "Fork, join", nullptr, {}, "bar sync");
    add("UML", "umlNote", "Note", "note");
    // Entity relationship
    add("Entity relationship", "erEntity", "Entity");
    add("Entity relationship", "erTable", "Table", nullptr, {}, "database sql columns");
    add("Entity relationship", "erWeakEntity", "Weak entity");
    add("Entity relationship", "erRelationship", "Relationship", "shape.diamond");
    add("Entity relationship", "erWeakRelationship", "Weak relationship");
    add("Entity relationship", "erAttribute", "Attribute", "shape.ellipse");
    add("Entity relationship", "erKeyAttribute", "Key attribute");
    add("Entity relationship", "erMultiValued", "Multivalued attribute");
    add("Entity relationship", "erDerived", "Derived attribute");
    // Logic gates
    const char *gates = "Logic gates";
    add(gates, "and", "AND", "and", {}, "gate conjunction");
    add(gates, "or", "OR", "or", {}, "gate disjunction");
    add(gates, "not", "NOT", "buffer", {{"invert", true}}, "inverter gate");
    add(gates, "nand", "NAND", "and", {{"invert", true}}, "gate");
    add(gates, "nor", "NOR", "or", {{"invert", true}}, "gate");
    add(gates, "xor", "XOR", "xor", {}, "gate exclusive");
    add(gates, "xnor", "XNOR", "xor", {{"invert", true}}, "gate equivalence");
    add(gates, "buffer", "Buffer", "buffer", {}, "gate driver");
    add(gates, "tristate", "Tri-state buffer", "tristate", {}, "gate enable three state");
    add(gates, "tristateInv", "Tri-state inverter", "tristate", {{"invert", true}}, "gate enable");
    add(gates, "andIec", "AND (IEC)", "and", {{"iec", true}}, "gate rectangular");
    add(gates, "orIec", "OR (IEC)", "or", {{"iec", true}}, "gate rectangular");
    // Latches and flip-flops
    const char *flops = "Latches and flip-flops";
    add(flops, "dff", "D flip-flop", nullptr, {}, "register edge");
    add(flops, "dffReset", "D flip-flop, set/clear", "dff", {{"setReset", true}}, "preset reset");
    add(flops, "jkff", "JK flip-flop");
    add(flops, "tff", "T flip-flop", nullptr, {}, "toggle");
    add(flops, "srff", "SR flip-flop", nullptr, {}, "set reset clocked");
    add(flops, "dlatch", "D latch", nullptr, {}, "transparent enable");
    add(flops, "srlatch", "SR latch", nullptr, {}, "set reset");
    // Datapath
    const char *dp = "Datapath";
    add(dp, "mux", "MUX 2:1", "mux", {{"ways", 2}}, "multiplexer select");
    add(dp, "mux4", "MUX 4:1", "mux", {{"ways", 4}}, "multiplexer");
    add(dp, "mux8", "MUX 8:1", "mux", {{"ways", 8}}, "multiplexer");
    add(dp, "demux", "DEMUX 1:2", "demux", {{"ways", 2}}, "demultiplexer");
    add(dp, "demux4", "DEMUX 1:4", "demux", {{"ways", 4}}, "demultiplexer");
    add(dp, "encoder", "Encoder 4:2", "encoder", {{"ways", 4}}, "priority");
    add(dp, "decoder", "Decoder 2:4", "decoder", {{"ways", 4}}, "address");
    add(dp, "decoder8", "Decoder 3:8", "decoder", {{"ways", 8}});
    add(dp, "halfAdder", "Half adder", nullptr, {}, "sum carry");
    add(dp, "fullAdder", "Full adder", nullptr, {}, "sum carry");
    add(dp, "adder", "Adder", nullptr, {}, "add sum plus n-bit");
    add(dp, "comparator", "Comparator", nullptr, {}, "compare equal greater");
    add(dp, "multiplier", "Multiplier", nullptr, {}, "multiply product");
    add(dp, "shifter", "Shifter", nullptr, {}, "barrel shift");
    add(dp, "alu", "ALU", nullptr, {}, "arithmetic logic unit");
    add(dp, "signExtend", "Sign extend", nullptr, {}, "extend immediate");
    // Memory and registers
    const char *mr = "Memory and registers";
    add(mr, "register", "Register", nullptr, {}, "reg flip-flops n-bit");
    add(mr, "shiftRegister", "Shift register", nullptr, {}, "serial");
    add(mr, "counter", "Counter", nullptr, {}, "count up");
    add(mr, "pc", "Program counter", nullptr, {}, "pc instruction pointer");
    add(mr, "registerFile", "Register file", nullptr, {}, "regfile");
    add(mr, "ram", "RAM", nullptr, {}, "memory single port");
    add(mr, "dualPortRam", "Dual-port RAM", nullptr, {}, "memory");
    add(mr, "rom", "ROM", nullptr, {}, "memory read only");
    add(mr, "fifo", "FIFO", nullptr, {}, "queue buffer");
    add(mr, "cam", "CAM", nullptr, {}, "content addressable");
    add(mr, "lfsr", "LFSR", nullptr, {}, "random");
    add(mr, "clockDivider", "Clock divider", nullptr, {}, "divide");
    add(mr, "synchronizer", "Synchronizer", nullptr, {}, "cdc two flop");
    // Electronics
    const char *el = "Electronics";
    add(el, "resistor", "Resistor", nullptr, {}, "ohm");
    add(el, "resistorIec", "Resistor (IEC)", "resistor", {{"iec", true}}, "ohm");
    add(el, "potentiometer", "Potentiometer", nullptr, {}, "variable resistor pot");
    add(el, "capacitor", "Capacitor", nullptr, {}, "cap");
    add(el, "polarCapacitor", "Electrolytic capacitor", nullptr, {}, "polarized cap");
    add(el, "inductor", "Inductor", nullptr, {}, "coil");
    add(el, "diode", "Diode");
    add(el, "led", "LED", nullptr, {}, "light emitting diode");
    add(el, "zener", "Zener diode");
    add(el, "schottky", "Schottky diode");
    add(el, "photodiode", "Photodiode", nullptr, {}, "light sensor");
    add(el, "npn", "NPN transistor", nullptr, {}, "bjt");
    add(el, "pnp", "PNP transistor", nullptr, {}, "bjt");
    add(el, "nmos", "N-MOSFET", nullptr, {}, "nmos fet transistor");
    add(el, "pmos", "P-MOSFET", nullptr, {}, "pmos fet transistor");
    add(el, "opAmp", "Op-amp", nullptr, {}, "operational amplifier");
    add(el, "ground", "Ground", nullptr, {}, "gnd earth");
    add(el, "vcc", "Supply", nullptr, {}, "vcc vdd power rail");
    add(el, "battery", "Battery", nullptr, {}, "cell");
    add(el, "dcSource", "DC source", nullptr, {}, "voltage supply");
    add(el, "acSource", "AC source", nullptr, {}, "voltage sine");
    add(el, "currentSource", "Current source");
    add(el, "switch", "Switch", nullptr, {}, "spst");
    add(el, "pushButton", "Push button", nullptr, {}, "button");
    add(el, "fuse", "Fuse");
    add(el, "crystal", "Crystal", nullptr, {}, "oscillator xtal");
    add(el, "transformer", "Transformer");
    add(el, "lamp", "Lamp", nullptr, {}, "bulb light");
    add(el, "motor", "Motor");
    add(el, "speaker", "Speaker", nullptr, {}, "audio");
    add(el, "antenna", "Antenna", nullptr, {}, "radio");
    add(el, "connector", "Terminal", nullptr, {}, "connector pin port");
    // Chip architecture
    const char *pm = "Processors and memory";
    add(pm, "cpuCore", "CPU core", nullptr, {}, "processor core");
    add(pm, "cpuCluster", "CPU cluster", nullptr, {}, "multicore container");
    add(pm, "gpu", "GPU", nullptr, {}, "graphics");
    add(pm, "npu", "NPU", nullptr, {}, "neural ai accelerator tpu");
    add(pm, "dsp", "DSP", nullptr, {}, "signal processor");
    add(pm, "accelerator", "Accelerator", nullptr, {}, "hardware engine");
    add(pm, "mcu", "Microcontroller", nullptr, {}, "mcu");
    add(pm, "cacheL1", "L1 cache", nullptr, {}, "icache dcache");
    add(pm, "cacheL2", "L2 cache");
    add(pm, "cacheL3", "L3 cache", nullptr, {}, "llc last level system cache");
    add(pm, "sram", "SRAM", nullptr, {}, "on-chip memory scratchpad");
    add(pm, "dram", "DRAM", nullptr, {}, "ddr lpddr hbm memory");
    add(pm, "bootRom", "Boot ROM");
    add(pm, "flash", "Flash", nullptr, {}, "nand nor storage");
    add(pm, "memController", "Memory controller", nullptr, {}, "ddr dmc");
    add(pm, "ddrPhy", "DDR PHY", nullptr, {}, "phy");
    add(pm, "mmu", "MMU / TLB", nullptr, {}, "translation");
    add(pm, "pipelineStage", "Pipeline stage", nullptr, {}, "fetch decode execute");
    add(pm, "pipelineRegister", "Pipeline register", nullptr, {}, "latch stage");
    const char *ic = "Interconnect";
    add(ic, "interconnect", "Coherent interconnect", nullptr, {}, "cci cmn fabric");
    add(ic, "axiBus", "AXI bus", nullptr, {}, "amba fabric");
    add(ic, "ahbBus", "AHB bus", nullptr, {}, "amba");
    add(ic, "apbBus", "APB bus", nullptr, {}, "amba peripheral");
    add(ic, "crossbar", "Crossbar", nullptr, {}, "switch xbar");
    add(ic, "nocRouter", "NoC router", nullptr, {}, "network on chip mesh");
    add(ic, "bridge", "Bridge", nullptr, {}, "axi to apb");
    add(ic, "iommu", "IOMMU", nullptr, {}, "smmu");
    add(ic, "queue", "Queue", nullptr, {}, "buffer");
    const char *pe = "Peripherals";
    add(pe, "pcie", "PCIe", nullptr, {}, "pci express");
    add(pe, "usb", "USB");
    add(pe, "ethernet", "Ethernet", nullptr, {}, "mac network");
    add(pe, "uart", "UART", nullptr, {}, "serial");
    add(pe, "spi", "SPI");
    add(pe, "i2c", "I²C", nullptr, {}, "i2c iic");
    add(pe, "gpio", "GPIO", nullptr, {}, "pins");
    add(pe, "io", "I/O");
    add(pe, "timer", "Timers");
    add(pe, "watchdog", "Watchdog", nullptr, {}, "wdt");
    add(pe, "display", "Display controller", nullptr, {}, "lcd hdmi");
    add(pe, "isp", "Camera ISP", nullptr, {}, "image");
    add(pe, "videoCodec", "Video codec", nullptr, {}, "encoder decoder");
    const char *sy = "Clocks, power and system";
    add(sy, "pll", "PLL", nullptr, {}, "clock phase locked loop");
    add(sy, "clockGen", "Clock generator", nullptr, {}, "cgu");
    add(sy, "resetController", "Reset controller");
    add(sy, "pmu", "Power management", nullptr, {}, "pmic pmu");
    add(sy, "rtc", "RTC", nullptr, {}, "real time clock");
    add(sy, "dma", "DMA", nullptr, {}, "direct memory access");
    add(sy, "irqController", "Interrupt controller", nullptr, {}, "gic plic irq");
    add(sy, "mailbox", "Mailbox", nullptr, {}, "ipc");
    add(sy, "crypto", "Security / crypto", nullptr, {}, "trustzone secure enclave aes");
    add(sy, "debug", "Debug / JTAG", nullptr, {}, "trace");
    add(sy, "powerDomain", "Power domain", nullptr, {}, "island");
    add(sy, "clockDomain", "Clock domain");
    add(sy, "soc", "SoC boundary", nullptr, {}, "chip die");
    add(sy, "subsystem", "Subsystem", nullptr, {}, "container");
    // Computers and network (the first library)
    const char *cn = "Computers and network";
    add(cn, "laptop", "Laptop");
    add(cn, "desktop", "Desktop", nullptr, {}, "computer pc");
    add(cn, "server", "Server");
    add(cn, "router", "Router", nullptr, {}, "network");
    add(cn, "phone", "Phone", nullptr, {}, "mobile");
    add(cn, "internet", "Internet", "cloud");
    // Waveforms
    const char *wv = "Waveforms";
    add(wv, "timing", "Timing diagram", nullptr, {}, "wavedrom wave digital signal clock bus");
    add(wv, "wave.clock", "Clock and data", "timing", {{"text", "clk:  p.........\ndata: x.3.4.5.x.  A B C"}}, "wavedrom clock");
    add(wv, "wave.handshake", "Handshake", "timing",
        {{"text", "{ signal: [\n  { name: 'clk', wave: 'p.......' },\n  { name: 'valid', wave: '0.1..0..' },\n"
                  "  { name: 'ready', wave: '0..1.0..' },\n  { name: 'data', wave: 'x.=..x..', data: ['D0'] }\n],\n"
                  "  head: { text: 'Valid / ready', tick: 0 } }"}}, "wavedrom axi valid ready");
    add(wv, "wave.sine", "Sine wave", "analogWave", {{"wave", "sine"}}, "analog sinusoid ac");
    add(wv, "wave.square", "Square wave", "analogWave", {{"wave", "square"}}, "analog");
    add(wv, "wave.triangle", "Triangle wave", "analogWave", {{"wave", "triangle"}}, "analog");
    add(wv, "wave.sawtooth", "Sawtooth wave", "analogWave", {{"wave", "sawtooth"}}, "analog ramp");
    add(wv, "wave.pwm", "PWM", "analogWave", {{"wave", "pwm"}, {"cycles", 4}}, "pulse width duty");
    add(wv, "wave.damped", "Damped wave", "analogWave", {{"wave", "damped"}, {"cycles", 5}}, "decay ringing oscillation");
    add(wv, "wave.am", "AM signal", "analogWave", {{"wave", "am"}}, "amplitude modulation envelope radio");
    add(wv, "wave.rc", "RC charge", "analogWave", {{"wave", "rc"}, {"cycles", 2}}, "capacitor charging exponential");
    add(wv, "wave.step", "Step", "analogWave", {{"wave", "step"}, {"cycles", 1}}, "unit step response");
    add(wv, "wave.ramp", "Ramp", "analogWave", {{"wave", "ramp"}, {"cycles", 1}}, "linear rise");
    add(wv, "wave.noise", "Noise", "analogWave", {{"wave", "noise"}, {"cycles", 3}}, "random signal");
    return c;
}

const QHash<QString, QSizeF> &legacySizes()
{
    static const QHash<QString, QSizeF> s = {
        {"process", {160, 96}}, {"decision", {150, 110}}, {"terminal", {150, 90}}, {"data", {160, 90}}, {"document", {140, 100}},
        {"database", {110, 120}}, {"laptop", {140, 104}}, {"desktop", {130, 110}}, {"server", {110, 140}}, {"router", {120, 84}},
        {"phone", {70, 120}}, {"cloud", {160, 110}}, {"blockArrow", {150, 80}}, {"doubleArrow", {160, 80}},
        {"curvedArrow", {140, 100}}, {"speech", {150, 110}}, {"callout", {160, 110}}, {"note", {120, 120}}};
    return s;
}

QList<QPointF> polygonPoints(const QString &kind)
{
    if (kind == QLatin1String("rightTriangle")) return {{0, 0}, {1, 1}, {0, 1}};
    if (kind == QLatin1String("hexagon")) return {{0.25, 0}, {0.75, 0}, {1, 0.5}, {0.75, 1}, {0.25, 1}, {0, 0.5}};
    if (kind == QLatin1String("parallelogram")) return {{0.2, 0}, {1, 0}, {0.8, 1}, {0, 1}};
    if (kind == QLatin1String("trapezoid")) return {{0.2, 0}, {0.8, 0}, {1, 1}, {0, 1}};
    if (kind == QLatin1String("plus")) return {{0.35, 0}, {0.65, 0}, {0.65, 0.35}, {1, 0.35}, {1, 0.65}, {0.65, 0.65}, {0.65, 1}, {0.35, 1}, {0.35, 0.65}, {0, 0.65}, {0, 0.35}, {0.35, 0.35}};
    QList<QPointF> out;
    const int n = kind == QLatin1String("pentagon") ? 5 : kind == QLatin1String("octagon") ? 8 : kind == QLatin1String("star") ? 10 : 6;
    for (int i = 0; i < n; ++i) {
        const qreal a = -kPi / 2 + i * 2 * kPi / n + (kind == QLatin1String("octagon") ? kPi / 8 : 0);
        const qreal r = kind == QLatin1String("star") && i % 2 ? 0.2 : 0.5;
        out << QPointF(0.5 + r * std::cos(a), 0.5 + r * std::sin(a));
    }
    // Fill the box
    qreal x0 = 1, x1 = 0, y0 = 1, y1 = 0;
    for (const QPointF &p : out) {
        x0 = std::min(x0, p.x());
        x1 = std::max(x1, p.x());
        y0 = std::min(y0, p.y());
        y1 = std::max(y1, p.y());
    }
    for (QPointF &p : out) p = QPointF((p.x() - x0) / (x1 - x0), (p.y() - y0) / (y1 - y0));
    return out;
}

Drawing build(const Element &e, bool place)
{
    B b;
    b.w = std::max<qreal>(4, e.box.width());
    b.h = std::max<qreal>(4, e.box.height());
    const auto it = defs().constFind(e.symbol);
    if (it == defs().constEnd()) return {};
    const QJsonObject s = settingsOf(e);
    switch (it->family) {
    case Family::Gate: gate(b, s, e.symbol); break;
    case Family::Flop: flipFlop(b, s, e.symbol); break;
    case Family::Block: block(b, s, e.symbol); break;
    case Family::Mux: mux(b, s, e.symbol); break;
    case Family::Alu: alu(b, s, e.symbol); break;
    case Family::Electronic: electronic(b, s, e.symbol); break;
    case Family::Arch: arch(b, s, e.symbol); break;
    case Family::General: general(b, s, e.symbol == QLatin1String("displayShape") ? QStringLiteral("display") : e.symbol, e.text); break;
    case Family::Wave:
        b.bodyRect(QRectF(0, 0, b.w, b.h));
        if (e.symbol == QLatin1String("timing")) {
            Waves::drawTiming(b.d, b.w, b.h, e.text);
            b.d.ownText = true;
        } else {
            Waves::drawAnalog(b.d, b.w, b.h, s);
            b.words(QRectF(22, 0, std::max<qreal>(20, b.w * 0.6), 16), Qt::AlignLeft | Qt::AlignVCenter);
        }
        break;
    }
    // Its reference (U1, R3…), above it
    const QString ref = s.value("ref").toString();
    if (!ref.isEmpty()) {
        const bool centred = it->family == Family::Electronic && b.d.pins.size() == 2 && b.d.pins[0].dir == kW;
        b.text(centred ? b.w / 2 : 0, -9, ref, centred ? kCentre : kLeft, 11, true);
    }
    // Flips, then into the box
    const bool fh = flag(s, "flipH"), fv = flag(s, "flipV");
    const QPointF o = place ? e.box.topLeft() : QPointF();
    auto m = [&](QPointF p) { return QPointF((fh ? b.w - p.x() : p.x()) + o.x(), (fv ? b.h - p.y() : p.y()) + o.y()); };
    auto mr = [&](const QRectF &r) {
        if (r.isNull()) return r;
        return QRectF(m(r.topLeft()), m(r.bottomRight())).normalized();
    };
    Drawing d = b.d;
    for (Stroke &st : d.strokes)
        for (QPointF &p : st.pts) p = m(p);
    for (QRectF &r : d.rings) r = mr(r);
    for (QRectF &r : d.dots) r = mr(r);
    for (QPolygonF &p : d.solids)
        for (QPointF &q : p) q = m(q);
    for (Tint &t : d.tints)
        for (QPointF &q : t.area) q = m(q);
    for (QPointF &p : d.body) p = m(p);
    for (Label &l : d.labels) {
        // Words keep reading left to right; only where they sit flips
        if (l.text == ref && !ref.isEmpty() && l.at.y() < 0) {
            l.at = QPointF(l.at.x() + o.x(), l.at.y() + o.y());
            continue;
        }
        l.at = m(l.at);
        if (fh && (l.align & kLeft)) l.align = (l.align & ~kLeft) | kRight;
        else if (fh && (l.align & kRight)) l.align = (l.align & ~kRight) | kLeft;
    }
    d.words = mr(b.d.words);
    for (Pin &p : d.pins) {
        p.at = QPointF((fh ? b.w - p.at.x() : p.at.x()) / b.w, (fv ? b.h - p.at.y() : p.at.y()) / b.h);
        if (fh) p.dir.setX(-p.dir.x());
        if (fv) p.dir.setY(-p.dir.y());
    }
    return d;
}

// How well one word of a search fits an item; 0: not at all
int wordScore(const QString &name, const QStringList &nameWords, const QString &id, const QStringList &keys, const QString &cat,
              const QString &w)
{
    int best = 0;
    for (const QString &n : nameWords) {
        if (n == w) best = std::max(best, 30);
        else if (n.startsWith(w)) best = std::max(best, 22);
    }
    if (id == w) best = std::max(best, 30);
    else if (id.startsWith(w)) best = std::max(best, 20);
    else if (id.contains(w)) best = std::max(best, 12);
    if (name.contains(w)) best = std::max(best, 14);
    for (const QString &k : keys) {
        if (k == w) best = std::max(best, 18);
        else if (k.startsWith(w)) best = std::max(best, 14);
    }
    if (cat.contains(w)) best = std::max(best, 6);
    if (best == 0 && w.size() >= 3) {
        // Letters in order ("dfl" finds "D flip-flop")
        int k = 0;
        for (QChar ch : name)
            if (k < w.size() && ch == w[k]) ++k;
        if (k == w.size()) best = 4;
    }
    return best;
}

int score(const Item &it, const QString &query)
{
    if (query.isEmpty()) return 1;
    static const QRegularExpression split(QStringLiteral("[\\s\\-_/,.()]+"));
    QString q = query.toLower();
    q.replace('-', ' ');
    QString name = QCoreApplication::translate("Whiteboard", it.name.toUtf8().constData()).toLower();
    const QString plain = QString(name).replace('-', ' ');
    const QString id = it.id.toLower();
    if (plain == q || id == q) return 1000;
    const QStringList nameWords = name.split(split, Qt::SkipEmptyParts);
    const QStringList keys = it.keywords.toLower().split(split, Qt::SkipEmptyParts);
    const QString cat = it.category.toLower();
    int total = 0;
    for (const QString &w : q.split(split, Qt::SkipEmptyParts)) {
        const int s = wordScore(plain, nameWords, id, keys, cat, w);
        if (s == 0) return 0;   // every word must fit
        total += s;
    }
    if (plain.startsWith(q)) total += 40;
    else if (plain.contains(q)) total += 20;
    return total;
}
}

// ---- public ---------------------------------------------------------------------------------------

const QList<Item> &catalog()
{
    static const QList<Item> c = buildCatalog();
    return c;
}

const Item *item(const QString &id)
{
    static const QHash<QString, int> index = [] {
        QHash<QString, int> h;
        for (int i = 0; i < catalog().size(); ++i) h.insert(catalog()[i].id, i);
        return h;
    }();
    const auto it = index.constFind(id);
    return it == index.constEnd() ? nullptr : &catalog()[*it];
}

QStringList categories()
{
    QStringList out;
    for (const Item &it : catalog())
        if (!out.contains(it.category)) out << it.category;
    return out;
}

QList<Item> search(const QString &query, int limit)
{
    const QString q = query.trimmed().toLower();
    QList<std::pair<int, int>> ranked;
    for (int i = 0; i < catalog().size(); ++i)
        if (const int s = score(catalog()[i], q)) ranked << std::pair{-s, i};
    std::stable_sort(ranked.begin(), ranked.end(), [](auto a, auto b) { return a.first < b.first; });
    QList<Item> out;
    const Item first = quick(q);
    if (!first.id.isEmpty() && item(first.id) && first.settings != item(first.id)->settings) out << first;
    for (const auto &r : ranked) {
        if (out.size() >= limit) break;
        out << catalog()[r.second];
    }
    return out;
}

Item quick(const QString &phrase)
{
    QString p = phrase.trimmed().toLower();
    p.remove(' ');
    p.remove('-');
    if (p.isEmpty()) return {};
    auto byId = [](const QString &id) -> const Item * {
        if (const Item *it = item(id)) return it;
        for (const Item &c : catalog())
            if (c.id.toLower() == id.toLower()) return &c;
        return nullptr;
    };
    // A name with a number on the end: inputs, ways or bits
    static const QRegularExpression re(QStringLiteral("^([a-z]+?)(\\d+)(bit|b)?$"));
    const QRegularExpressionMatch m = re.match(p);
    QString name = m.hasMatch() ? m.captured(1) : p;
    const int n = m.hasMatch() ? m.captured(2).toInt() : 0;
    static const QHash<QString, QString> aliases = {
        {"inv", "not"}, {"inverter", "not"}, {"reg", "register"}, {"ff", "dff"}, {"dflipflop", "dff"}, {"flipflop", "dff"},
        {"latch", "dlatch"}, {"mux", "mux"}, {"demux", "demux"}, {"dec", "decoder"}, {"enc", "encoder"}, {"cnt", "counter"},
        {"count", "counter"}, {"r", "resistor"}, {"res", "resistor"}, {"c", "capacitor"}, {"cap", "capacitor"}, {"l", "inductor"},
        {"d", "diode"}, {"q", "npn"}, {"bjt", "npn"}, {"mos", "nmos"}, {"fet", "nmos"}, {"opamp", "opAmp"}, {"gnd", "ground"},
        {"vdd", "vcc"}, {"cpu", "cpuCore"}, {"core", "cpuCore"}, {"l1", "cacheL1"}, {"l2", "cacheL2"}, {"l3", "cacheL3"},
        {"cache", "cacheL2"}, {"axi", "axiBus"}, {"ahb", "ahbBus"}, {"apb", "apbBus"}, {"noc", "nocRouter"}, {"router", "nocRouter"},
        {"xbar", "crossbar"}, {"rf", "registerFile"}, {"regfile", "registerFile"}, {"sr", "shiftRegister"}, {"sreg", "shiftRegister"},
        {"tri", "tristate"}, {"buf", "buffer"}, {"pll", "pll"}, {"ddr", "memController"}, {"memctrl", "memController"},
        {"irq", "irqController"}, {"gic", "irqController"}, {"plic", "irqController"}, {"dpram", "dualPortRam"}, {"fa", "fullAdder"},
        {"ha", "halfAdder"}, {"add", "adder"}, {"cmp", "comparator"}, {"mul", "multiplier"}, {"jk", "jkff"}, {"t", "tff"}};
    // The whole phrase first ("l2", "i2c", "mux4"), then a name and a number
    if (const Item *whole = byId(aliases.value(p, p))) return *whole;
    const Item *it = byId(aliases.value(name, name));
    if (!it) return {};
    Item out = *it;
    if (n > 0 && isPart(out.part)) {
        const QStringList keys = settingKeys(out.part);
        if (keys.contains(QLatin1String("inputs"))) out.settings["inputs"] = std::clamp(n, 2, 8);
        else if (keys.contains(QLatin1String("ways"))) out.settings["ways"] = std::clamp(n, 2, 16);
        else if (keys.contains(QLatin1String("bits"))) out.settings["bits"] = std::clamp(n, 1, 128);
        else if (keys.contains(QLatin1String("ports"))) out.settings["ports"] = std::clamp(n, 1, 16);
        else if (keys.contains(QLatin1String("lanes"))) out.settings["lanes"] = std::clamp(n, 1, 12);
        out.name = QStringLiteral("%1 (%2)").arg(QCoreApplication::translate("Whiteboard", it->name.toUtf8().constData())).arg(n);
    }
    return out;
}

Element make(const QString &itemId, QPointF centre, const Element &style)
{
    if (const Item *it = item(itemId)) return make(*it, centre, style);
    return make(quick(itemId), centre, style);
}

Element make(const Item &it, QPointF centre, const Element &style)
{
    Element e = style;
    e.id = 0;
    e.seed = 0;
    e.points.clear();
    e.pressure.clear();
    e.text.clear();
    e.angle = 0;
    e.group = 0;
    e.parent = 0;
    e.owner = 0;
    e.key.clear();
    e.extra = QJsonObject();
    e.start = e.end = Bind();
    e.bend = 0;
    e.locked = false;
    e.name.clear();
    e.fillKind = Fill::None;
    QSizeF size(140, 100);
    const QString part = it.part;
    if (part.startsWith(QLatin1String("shape."))) {
        const QString k = part.mid(6);
        static const QHash<QString, std::pair<Type, QSizeF>> shapes = {
            {"rect", {Type::Rect, {160, 100}}}, {"round", {Type::Rect, {160, 100}}}, {"square", {Type::Rect, {110, 110}}},
            {"ellipse", {Type::Ellipse, {160, 100}}}, {"circle", {Type::Ellipse, {110, 110}}}, {"diamond", {Type::Diamond, {150, 110}}},
            {"triangle", {Type::Triangle, {140, 110}}}};
        const auto s = shapes.value(k, {Type::Rect, {160, 100}});
        e.type = s.first;
        size = s.second;
        e.round = k == QLatin1String("round");
        e.symbol.clear();
    } else if (part.startsWith(QLatin1String("poly."))) {
        e.type = Type::Polygon;
        e.points = polygonPoints(part.mid(5));
        size = part.endsWith(QLatin1String("parallelogram")) || part.endsWith(QLatin1String("trapezoid")) ? QSizeF(160, 90) : QSizeF(120, 110);
        e.symbol.clear();
    } else if (legacySizes().contains(part)) {
        e.type = Type::Symbol;
        e.symbol = part;
        size = legacySizes().value(part);
    } else if (isPart(part)) {
        const Def d = defs().value(part);
        e.type = Type::Symbol;
        e.symbol = part;
        for (auto i = it.settings.begin(); i != it.settings.end(); ++i) e.extra.insert(i.key(), i.value());
        // An item may bring its own words (a timing diagram's text)
        e.text = e.extra.contains(QStringLiteral("text")) ? e.extra.take(QStringLiteral("text")).toString() : d.text;
        QJsonObject sized = settingsOf(e);
        sized.insert(QStringLiteral("text"), e.text);
        size = sizeFor(part, sized);
        if (!d.fill.isEmpty()) {
            e.fillKind = Fill::Solid;
            e.fill = QColor(d.fill);
        }
        const Family f = d.family;
        if (f == Family::Arch || f == Family::General) e.fontSize = std::min<qreal>(e.fontSize, 20);
        else e.fontSize = std::min<qreal>(e.fontSize, 18);
        if (f != Family::Arch && f != Family::General) e.fillKind = Fill::None;
    } else {
        e.type = Type::Rect;
    }
    e.box = QRectF(centre - QPointF(size.width(), size.height()) / 2, size);
    return e;
}

bool isPart(const QString &id) { return defs().contains(id); }

QString partName(const QString &id)
{
    for (const Item &it : catalog())
        if (it.part == id && it.settings.isEmpty()) return QCoreApplication::translate("Whiteboard", it.name.toUtf8().constData());
    for (const Item &it : catalog())
        if (it.part == id) return QCoreApplication::translate("Whiteboard", it.name.toUtf8().constData());
    return id;
}

QString nameOf(const Element &e)
{
    const QJsonObject s = settingsOf(e);
    const Item *best = nullptr;
    int most = -1;
    for (const Item &it : catalog()) {
        if (it.part != e.symbol) continue;
        bool fits = true;
        for (auto i = it.settings.begin(); i != it.settings.end() && fits; ++i)
            fits = i.key() == QLatin1String("inputs") || i.key() == QLatin1String("ways") || i.key() == QLatin1String("bits")
                || i.key() == QLatin1String("cycles") || s.value(i.key()) == i.value();
        if (fits && it.settings.size() > most) {
            most = int(it.settings.size());
            best = &it;
        }
    }
    return best ? QCoreApplication::translate("Whiteboard", best->name.toUtf8().constData()) : partName(e.symbol);
}

QStringList settingKeys(const QString &part) { return defs().value(part).settings; }

QJsonObject settingsOf(const Element &e)
{
    QJsonObject s = defaultSettings(e.symbol);
    for (auto i = e.extra.begin(); i != e.extra.end(); ++i) s.insert(i.key(), i.value());
    return s;
}

QSizeF sizeFor(const QString &part, const QJsonObject &settings)
{
    const auto it = defs().constFind(part);
    if (it == defs().constEnd()) return {140, 100};
    switch (it->family) {
    case Family::Gate: {
        if (part == QLatin1String("buffer") || part == QLatin1String("tristate")) return it->size;
        const int n = count(settings, "inputs", 2, 2, 8);
        return {100, std::max<qreal>(60, 20 * (n + 1))};
    }
    case Family::Flop: return {110, it->size.height() + (flag(settings, "setReset") ? 30 : 0) + (part == QLatin1String("jkff") || part == QLatin1String("srff") ? 10 : 0)};
    case Family::Block: return blockSize(part, settings);
    case Family::Mux: return muxSize(settings);
    case Family::Arch:
        if (archTable().value(part).kind == 'x') return {std::max<qreal>(it->size.width(), 100.0 * (count(settings, "ports", 4, 1, 16) + 1)), it->size.height()};
        return it->size;
    case Family::General:
        if (part == QLatin1String("pool")) return {560, 30 + 100.0 * count(settings, "lanes", 3, 1, 12)};
        return it->size;
    case Family::Wave:
        if (part == QLatin1String("timing")) return Waves::timingSize(settings.value("text").toString(it->text));
        return it->size;
    default: return it->size;
    }
}

QString refPrefix(const QString &part) { return defs().value(part).ref; }

Drawing draw(const Element &e) { return build(e, true); }

QList<Pin> pins(const Element &e)
{
    if (!isPart(e.symbol)) return {};
    return build(e, false).pins;
}

QPolygonF unitBody(const Element &e)
{
    if (!isPart(e.symbol)) return {};
    const Drawing d = build(e, false);
    QPolygonF out;
    const qreal w = std::max<qreal>(4, e.box.width()), h = std::max<qreal>(4, e.box.height());
    for (const QPointF &p : d.body) out << QPointF(p.x() / w, p.y() / h);
    return out;
}

QRectF wordsRect(const Element &e, int *align)
{
    const Drawing d = draw(e);
    if (align) *align = d.wordsAlign;
    return d.words;
}

bool ownText(const Element &e) { return isPart(e.symbol) && build(e, false).ownText; }

int pinNear(const Element &e, QPointF board, qreal reach)
{
    const QList<Pin> ps = pins(e);
    if (ps.isEmpty()) return -1;
    const QPointF local = e.angle != 0 ? rotation(e).inverted().map(board) : board;
    int best = -1;
    qreal bestD = reach;
    for (int i = 0; i < ps.size(); ++i) {
        const QPointF p(e.box.x() + ps[i].at.x() * e.box.width(), e.box.y() + ps[i].at.y() * e.box.height());
        const qreal d = std::hypot(p.x() - local.x(), p.y() - local.y());
        if (d < bestD) {
            bestD = d;
            best = i;
        }
    }
    return best;
}

int inputPin(const Element &e)
{
    const QList<Pin> ps = pins(e);
    for (int i = 0; i < ps.size(); ++i)
        if (ps[i].dir.x() < -0.5 && ps[i].name != QLatin1String("CLK") && ps[i].name != QLatin1String("EN")) return i;
    return ps.size() == 2 ? 0 : -1;
}

int outputPin(const Element &e)
{
    const QList<Pin> ps = pins(e);
    for (int i = 0; i < ps.size(); ++i)
        if (ps[i].dir.x() > 0.5) return i;
    return ps.size() == 2 ? 1 : -1;
}
}
