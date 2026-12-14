#include "element.h"

#include "parts.h"
#include "roughpen.h"

#include <QJsonArray>
#include <QObject>
#include <algorithm>
#include <cmath>

namespace Wb
{
namespace
{
struct TypeInfo { Type type; const char *name; };
constexpr TypeInfo kTypes[] = {
    {Type::Rect, "rect"}, {Type::Ellipse, "ellipse"}, {Type::Diamond, "diamond"}, {Type::Triangle, "triangle"},
    {Type::Line, "line"}, {Type::Arrow, "arrow"}, {Type::Pen, "pen"}, {Type::Highlighter, "highlighter"},
    {Type::Text, "text"}, {Type::Sticky, "sticky"}, {Type::Picture, "picture"}, {Type::Frame, "frame"},
    {Type::Symbol, "symbol"}, {Type::Polygon, "polygon"}, {Type::Mermaid, "mermaid"}, {Type::Page, "page"},
};

qreal r2(qreal v) { return std::round(v * 100) / 100; }
qreal len(QPointF p) { return std::hypot(p.x(), p.y()); }
qreal dot(QPointF a, QPointF b) { return a.x() * b.x() + a.y() * b.y(); }
QPointF unit(QPointF p)
{
    const qreal l = len(p);
    return l < 1e-9 ? QPointF() : p / l;
}

QString colourName(const QColor &c)
{
    return c.alpha() == 255 ? c.name(QColor::HexRgb) : c.name(QColor::HexArgb);
}
}

QString typeName(Type t)
{
    for (const auto &i : kTypes)
        if (i.type == t) return QString::fromLatin1(i.name);
    return QStringLiteral("rect");
}

Type typeFromName(const QString &name, bool *ok)
{
    for (const auto &i : kTypes)
        if (name == QLatin1String(i.name)) {
            if (ok) *ok = true;
            return i.type;
        }
    if (ok) *ok = false;
    return Type::Rect;
}

QString typeLabel(Type t)
{
    switch (t) {
    case Type::Rect: return QObject::tr("Rectangle");
    case Type::Ellipse: return QObject::tr("Ellipse");
    case Type::Diamond: return QObject::tr("Diamond");
    case Type::Triangle: return QObject::tr("Triangle");
    case Type::Line: return QObject::tr("Line");
    case Type::Arrow: return QObject::tr("Arrow");
    case Type::Pen: return QObject::tr("Pen");
    case Type::Highlighter: return QObject::tr("Highlighter");
    case Type::Text: return QObject::tr("Text");
    case Type::Sticky: return QObject::tr("Sticky note");
    case Type::Picture: return QObject::tr("Picture");
    case Type::Frame: return QObject::tr("Frame");
    case Type::Symbol: return QObject::tr("Shape");
    case Type::Polygon: return QObject::tr("Shape");
    case Type::Mermaid: return QObject::tr("Mermaid diagram");
    case Type::Page: return QObject::tr("Page");
    }
    return {};
}

bool isLinear(Type t) { return t == Type::Line || t == Type::Arrow; }
bool isFreehand(Type t) { return t == Type::Pen || t == Type::Highlighter; }
bool isBoxType(Type t) { return !isLinear(t) && !isFreehand(t); }
bool canFill(Type t)
{
    return t == Type::Rect || t == Type::Ellipse || t == Type::Diamond || t == Type::Triangle || t == Type::Symbol
        || t == Type::Polygon;
}
bool canRotate(Type t) { return isBoxType(t) && t != Type::Frame && t != Type::Mermaid && t != Type::Page; }
bool takesLabel(Type t)
{
    return t == Type::Rect || t == Type::Ellipse || t == Type::Diamond || t == Type::Triangle || t == Type::Symbol
        || t == Type::Sticky || t == Type::Text || t == Type::Polygon || t == Type::Line || t == Type::Arrow;
}
bool canBind(Type t) { return isBoxType(t) && t != Type::Frame && t != Type::Mermaid && t != Type::Page; }

QPointF centre(const Element &e) { return e.box.center(); }

QTransform rotation(const Element &e)
{
    QTransform t;
    if (e.angle == 0 || !canRotate(e.type)) return t;
    const QPointF c = e.box.center();
    t.translate(c.x(), c.y());
    t.rotate(e.angle);
    t.translate(-c.x(), -c.y());
    return t;
}

QPolygonF corners(const Element &e)
{
    return rotation(e).map(QPolygonF(Rough::rectPts(e.box)));
}

QRectF bounds(const Element &e)
{
    QRectF b = corners(e).boundingRect();
    qreal pad = e.width / 2 + 2;
    if (e.type == Type::Arrow) pad += 12 + e.width * 2;
    if (e.type == Type::Highlighter) pad += e.width * 3;
    if (e.type == Type::Pen && !e.pressure.isEmpty()) pad += e.width;
    if (e.sketchy && (canFill(e.type) || isLinear(e.type))) pad += 4 * e.rough;
    b.adjust(-pad, -pad, pad, pad);
    if (e.type == Type::Frame) b.adjust(0, -26, 0, 0);
    if (e.type == Type::Sticky) b.adjust(-6, -4, 8, 12);
    return b;
}

QPolygonF unitPolygon(const Element &e)
{
    if (e.points.size() >= 3) return QPolygonF(e.points);
    if (e.type == Type::Triangle || e.type == Type::Polygon) return QPolygonF({{0.5, 0}, {1, 1}, {0, 1}});
    if (e.type == Type::Diamond) return QPolygonF({{0.5, 0}, {1, 0.5}, {0.5, 1}, {0, 0.5}});
    return QPolygonF({{0, 0}, {1, 0}, {1, 1}, {0, 1}});
}

QPolygonF outline(const Element &e)
{
    const QRectF &b = e.box;
    switch (e.type) {
    case Type::Ellipse: return Rough::ellipsePts(b, 48);
    case Type::Diamond:
    case Type::Triangle:
    case Type::Polygon: {
        QPolygonF out;
        for (const QPointF &p : unitPolygon(e)) out << QPointF(b.x() + p.x() * b.width(), b.y() + p.y() * b.height());
        return out;
    }
    case Type::Symbol: {
        const QPolygonF s = Parts::isPart(e.symbol) ? Parts::draw(e).body : Rough::symbolOutline(e.symbol, b);
        return s.size() < 3 ? Rough::rectPts(b) : s;
    }
    default: return Rough::rectPts(b);
    }
}

void fitBoxToPoints(Element &e)
{
    if (isBoxType(e.type)) return;
    QPolygonF pts;
    if (isLinear(e.type)) pts = QPolygonF(linearPath(e, 16));
    else pts = QPolygonF(e.points);
    if (pts.isEmpty()) return;
    QRectF r = pts.boundingRect();
    e.box = r;
}

bool linearIsStraight(const Element &e)
{
    if (e.points.size() < 2) return true;
    if (e.bend != 0) return false;
    if (e.elbow) {
        const QPointF d = e.points.last() - e.points.first();
        return std::abs(d.x()) < 0.5 || std::abs(d.y()) < 0.5 ? (e.startNormal.isNull() || std::abs(std::abs(dot(e.startNormal, unit(d))) - 1) < 1e-3)
                                                                   && (e.endNormal.isNull() || std::abs(std::abs(dot(e.endNormal, unit(d))) - 1) < 1e-3)
                                                              : false;
    }
    if (!e.curved) return true;   // straight unless asked to curve
    const QPointF dir = unit(e.points.last() - e.points.first());
    const bool startOk = e.startNormal.isNull() || dot(e.startNormal, dir) > 0.97;
    const bool endOk = e.endNormal.isNull() || dot(e.endNormal, -dir) > 0.97;
    return startOk && endOk;
}

// A wire's course: out of each end square to its shape (or pin), then right
// angles only, the corners midway
QList<QPointF> elbowPath(QPointF p0, QPointF p1, QPointF n0, QPointF n1, qreal mid, char detour, qreal at)
{
    auto axis = [](QPointF n) {
        return std::abs(n.x()) >= std::abs(n.y()) ? QPointF(n.x() >= 0 ? 1 : -1, 0) : QPointF(0, n.y() >= 0 ? 1 : -1);
    };
    const QPointF d = p1 - p0;
    const bool across = std::abs(d.x()) >= std::abs(d.y());
    const QPointF d0 = n0.isNull() ? axis(across ? QPointF(d.x(), 0) : QPointF(0, d.y())) : axis(n0);
    const QPointF d1 = n1.isNull() ? -d0 : axis(n1);
    const qreal stub0 = n0.isNull() ? 0 : 18, stub1 = n1.isNull() ? 0 : 18;
    const QPointF a = p0 + d0 * stub0, b = p1 + d1 * stub1;
    QList<QPointF> pts{p0, a};
    const bool h0 = d0.y() == 0, h1 = d1.y() == 0;
    if (detour == 'y') {
        // Round what's in the way: a level run at `at`
        pts << QPointF(a.x(), at) << QPointF(b.x(), at);
    } else if (detour == 'x') {
        pts << QPointF(at, a.y()) << QPointF(at, b.y());
    } else if (d0 == d1 && !n0.isNull() && !n1.isNull()) {
        // Both leave the same way: out to the further one, across, and back
        if (h0) {
            const qreal x = d0.x() > 0 ? std::max(a.x(), b.x()) : std::min(a.x(), b.x());
            pts << QPointF(x, a.y()) << QPointF(x, b.y());
        } else {
            const qreal y = d0.y() > 0 ? std::max(a.y(), b.y()) : std::min(a.y(), b.y());
            pts << QPointF(a.x(), y) << QPointF(b.x(), y);
        }
    } else if (h0 && h1) {
        if ((b.x() - a.x()) * d0.x() >= 0) {
            const qreal mx = a.x() + (b.x() - a.x()) * mid;
            pts << QPointF(mx, a.y()) << QPointF(mx, b.y());
        } else {
            const qreal my = a.y() + (b.y() - a.y()) * mid;
            pts << QPointF(a.x(), my) << QPointF(b.x(), my);
        }
    } else if (!h0 && !h1) {
        if ((b.y() - a.y()) * d0.y() >= 0) {
            const qreal my = a.y() + (b.y() - a.y()) * mid;
            pts << QPointF(a.x(), my) << QPointF(b.x(), my);
        } else {
            const qreal mx = a.x() + (b.x() - a.x()) * mid;
            pts << QPointF(mx, a.y()) << QPointF(mx, b.y());
        }
    } else if (h0) {
        pts << ((b.x() - a.x()) * d0.x() >= 0 ? QPointF(b.x(), a.y()) : QPointF(a.x(), b.y()));
    } else {
        pts << ((b.y() - a.y()) * d0.y() >= 0 ? QPointF(a.x(), b.y()) : QPointF(b.x(), a.y()));
    }
    pts << b << p1;
    // No repeats, no corners in a straight run
    QList<QPointF> out;
    for (const QPointF &p : pts) {
        if (!out.isEmpty() && len(p - out.last()) < 0.01) continue;
        if (out.size() >= 2) {
            const QPointF u = out.last() - out[out.size() - 2], v = p - out.last();
            if (std::abs(u.x() * v.y() - u.y() * v.x()) < 0.01 && dot(u, v) >= 0) out.removeLast();
        }
        out << p;
    }
    return out;
}

QList<QPointF> linearPath(const Element &e, int steps)
{
    if (e.points.size() < 2) return e.points;
    const QPointF p0 = e.points.first(), p1 = e.points.last();
    if (linearIsStraight(e)) return {p0, p1};
    QList<QPointF> out;
    if (e.elbow && e.bend == 0) {
        // Ends joined to nothing leave and arrive the way they were drawn ("leave",
        // "arrive": h or v), else as the route finds best
        QPointF n0 = e.startNormal, n1 = e.endNormal;
        const QPointF d = p1 - p0;
        auto way = [&](const QString &key, qreal s) {
            const QString w = e.extra.value(key).toString();
            return w == QLatin1String("h") ? QPointF(s * (d.x() >= 0 ? 1 : -1), 0)
                 : w == QLatin1String("v") ? QPointF(0, s * (d.y() >= 0 ? 1 : -1)) : QPointF();
        };
        if (n0.isNull()) n0 = way(QStringLiteral("leave"), 1);
        if (n1.isNull()) n1 = way(QStringLiteral("arrive"), -1);
        const qreal mid = e.extra.contains(QStringLiteral("mid")) ? e.extra.value(QStringLiteral("mid")).toDouble(0.5)
                        : e.autoMid >= 0 ? e.autoMid : 0.5;
        return elbowPath(p0, p1, n0, n1, std::clamp(mid, 0.0, 1.0), e.extra.contains(QStringLiteral("mid")) ? 0 : e.autoAxis, e.autoAt);
    }
    if (e.bend != 0) {
        const QPointF d = p1 - p0;
        const QPointF n = unit(QPointF(-d.y(), d.x()));
        const QPointF mid = (p0 + p1) / 2 + n * e.bend;
        const QPointF c = 2 * mid - (p0 + p1) / 2;
        for (int i = 0; i <= steps; ++i) {
            const qreal t = qreal(i) / steps, u = 1 - t;
            out << u * u * p0 + 2 * u * t * c + t * t * p1;
        }
        return out;
    }
    // Joined ends leave their shapes square to the edge, bending as needed
    const qreal k = std::clamp(len(p1 - p0) * 0.4, 24.0, 160.0);
    const QPointF c0 = e.startNormal.isNull() ? p0 + (p1 - p0) / 3 : p0 + e.startNormal * k;
    const QPointF c1 = e.endNormal.isNull() ? p1 + (p0 - p1) / 3 : p1 + e.endNormal * k;
    for (int i = 0; i <= steps; ++i) {
        const qreal t = qreal(i) / steps, u = 1 - t;
        out << u * u * u * p0 + 3 * u * u * t * c0 + 3 * u * t * t * c1 + t * t * t * p1;
    }
    return out;
}

QList<QPointF> anchorsOf(const Element &target)
{
    const QList<QPointF> dirs = {{0.5, 0}, {1, 0.5}, {0.5, 1}, {0, 0.5}};
    if (target.type != Type::Triangle && target.type != Type::Symbol && target.type != Type::Polygon) return dirs;
    // A part's pins
    if (target.type == Type::Symbol && Parts::isPart(target.symbol)) {
        QList<QPointF> pins;
        for (const Parts::Pin &p : Parts::pins(target)) pins << p.at;
        if (!pins.isEmpty()) return pins;
    }
    // Where a ray from the middle towards each side meets the outline
    QPolygonF poly;
    if (target.type == Type::Triangle || target.type == Type::Polygon) poly = unitPolygon(target);
    else if (Parts::isPart(target.symbol)) poly = Parts::unitBody(target);
    else poly = Rough::symbolOutline(target.symbol, QRectF(0, 0, 1, 1));
    if (poly.size() < 3) return dirs;
    QList<QPointF> out;
    const QPointF c(0.5, 0.5);
    for (const QPointF &d : dirs) {
        const QPointF ray = d - c;
        qreal best = 1e9;
        for (int i = 0; i < poly.size(); ++i) {
            const QPointF a = poly[i], b = poly[(i + 1) % poly.size()];
            const QPointF s = b - a;
            const qreal den = ray.x() * s.y() - ray.y() * s.x();
            if (std::abs(den) < 1e-12) continue;
            const QPointF ac = a - c;
            const qreal t = (ac.x() * s.y() - ac.y() * s.x()) / den;     // along the ray
            const qreal u = (ac.x() * ray.y() - ac.y() * ray.x()) / den; // along the edge
            if (t > 0 && u >= 0 && u <= 1) best = std::min(best, t);
        }
        out << (best < 1e8 ? c + ray * best : d);
    }
    return out;
}

bool isPin(const Element &target, QPointF at)
{
    if (target.type != Type::Symbol || !Parts::isPart(target.symbol)) return false;
    for (const Parts::Pin &p : Parts::pins(target))
        if (std::abs(p.at.x() - at.x()) < 1e-3 && std::abs(p.at.y() - at.y()) < 1e-3) return true;
    return false;
}

qreal joinGap(const Element &target, QPointF at, const Element &line) { return isPin(target, at) ? 0 : 4 + line.width / 2; }

QPointF anchorPoint(const Element &target, QPointF at)
{
    const QRectF &b = target.box;
    return rotation(target).map(QPointF(b.x() + at.x() * b.width(), b.y() + at.y() * b.height()));
}

namespace
{
// The side a point of the box faces most (the first rule, kept for the four
// side middles and spots off the outline: Mermaid's drawings count on it)
QPointF sideNormal(QPointF at, qreal w, qreal h)
{
    const QPointF d((at.x() - 0.5) * w, (at.y() - 0.5) * h);
    if (std::abs(d.x()) >= std::abs(d.y())) return QPointF(d.x() >= 0 ? 1 : -1, 0);
    return QPointF(0, d.y() >= 0 ? 1 : -1);
}

QPointF nearestOn(QPointF p, QPointF a, QPointF b)
{
    const QPointF ab = b - a;
    const qreal l2 = dot(ab, ab);
    if (l2 < 1e-12) return a;
    return a + ab * std::clamp(dot(p - a, ab) / l2, 0.0, 1.0);
}

// The outline's corners as fractions of the box (Diamond, Triangle, Polygon, Symbol)
QPolygonF unitOutline(const Element &e)
{
    if (e.type == Type::Symbol) return Parts::isPart(e.symbol) ? Parts::unitBody(e) : Rough::symbolOutline(e.symbol, QRectF(0, 0, 1, 1));
    return unitPolygon(e);
}

QPointF fractionOf(const Element &e, QPointF local)
{
    const QRectF &b = e.box;
    const qreal fx = b.width() > 1e-9 ? (local.x() - b.x()) / b.width() : 0.5;
    const qreal fy = b.height() > 1e-9 ? (local.y() - b.y()) / b.height() : 0.5;
    return QPointF(std::clamp(fx, 0.0, 1.0), std::clamp(fy, 0.0, 1.0));
}

QPointF unturned(const Element &e, QPointF board)
{
    return e.angle != 0 && canRotate(e.type) ? rotation(e).inverted().map(board) : board;
}

QPointF anchorNormalTurned(const Element &target, QPointF n)
{
    if (target.angle != 0 && canRotate(target.type)) {
        QTransform t;
        t.rotate(target.angle);
        n = t.map(n);
    }
    return n;
}
}

QPointF anchorNormal(const Element &target, QPointF at)
{
    const qreal w = std::max<qreal>(1, target.box.width()), h = std::max<qreal>(1, target.box.height());
    // A part's pin: the way its wire leaves
    if (target.type == Type::Symbol && Parts::isPart(target.symbol))
        for (const Parts::Pin &p : Parts::pins(target))
            if (std::abs(p.at.x() - at.x()) < 1e-3 && std::abs(p.at.y() - at.y()) < 1e-3) return anchorNormalTurned(target, p.dir);
    QPointF n = sideNormal(at, w, h);
    switch (target.type) {
    case Type::Ellipse: {
        // On the ellipse: square to it there
        const qreal ex = (at.x() - 0.5) * 2, ey = (at.y() - 0.5) * 2;
        if (std::abs(ex * ex + ey * ey - 1) < 0.04) n = unit(QPointF(ex / w, ey / h));
        break;
    }
    case Type::Diamond:
    case Type::Triangle:
    case Type::Polygon:
    case Type::Symbol: {
        // On an edge, away from its corners: square to that edge. The side
        // middles keep the side they face (Mermaid draws with those).
        for (const QPointF &a : anchorsOf(target))
            if (std::abs(a.x() - at.x()) < 1e-3 && std::abs(a.y() - at.y()) < 1e-3) return anchorNormalTurned(target, n);
        const QPolygonF u = unitOutline(target);
        if (u.size() < 3) break;
        const QPointF p(at.x() * w, at.y() * h);
        qreal best = 1e18;
        QPointF edge, from;
        bool nearCorner = false;
        for (int i = 0; i < u.size(); ++i) {
            const QPointF a(u[i].x() * w, u[i].y() * h), b(u[(i + 1) % u.size()].x() * w, u[(i + 1) % u.size()].y() * h);
            const qreal d = len(nearestOn(p, a, b) - p);
            if (d < best) {
                best = d;
                edge = b - a;
                from = a;
            }
        }
        for (const QPointF &c : u) nearCorner = nearCorner || len(QPointF(c.x() * w, c.y() * h) - p) < 1.5;
        if (best > 1.5 || nearCorner || len(edge) < 1e-6) break;
        QPointF en = unit(QPointF(edge.y(), -edge.x()));
        // Outward: away from the middle of the outline
        QPointF mid;
        for (const QPointF &c : u) mid += QPointF(c.x() * w, c.y() * h);
        mid /= u.size();
        if (dot(en, p - mid) < 0) en = -en;
        n = en;
        break;
    }
    default: {
        // Box shapes: the side the spot is on (nearest), not the one it faces most
        const qreal top = at.y() * h, bottom = (1 - at.y()) * h, left = at.x() * w, right = (1 - at.x()) * w;
        const qreal m = std::min({top, bottom, left, right});
        int count = 0;
        for (qreal v : {top, bottom, left, right}) count += v - m < 0.5;
        if (count != 1) break;
        n = m == top ? QPointF(0, -1) : m == bottom ? QPointF(0, 1) : m == left ? QPointF(-1, 0) : QPointF(1, 0);
        break;
    }
    }
    return anchorNormalTurned(target, n);
}

// ---- joining spots anywhere on the outline ----------------------------------------

qreal cornerRadius(const Element &e) { return std::min<qreal>(24, std::min(e.box.width(), e.box.height()) * 0.2); }

QPolygonF joinOutline(const Element &e)
{
    if (e.type == Type::Ellipse) return Rough::ellipsePts(e.box, 120);
    const QPolygonF pts = outline(e);
    if (e.round && (e.type == Type::Rect || e.type == Type::Diamond || e.type == Type::Triangle || e.type == Type::Polygon))
        return Rough::roundPolyOutline(pts, cornerRadius(e));
    return pts;
}

QPointF spotNear(const Element &target, QPointF board)
{
    const QPointF p = unturned(target, board);
    const QPolygonF poly = joinOutline(target);
    QPointF best = target.box.center();
    qreal bestD = 1e18;
    for (int i = 0; i < poly.size(); ++i) {
        const QPointF q = nearestOn(p, poly[i], poly[(i + 1) % poly.size()]);
        if (len(q - p) < bestD) {
            bestD = len(q - p);
            best = q;
        }
    }
    return fractionOf(target, best);
}

bool spotAlong(const Element &target, QPointF inside, QPointF toward, QPointF *at)
{
    const QPointF p = unturned(target, inside), ray = unturned(target, toward) - p;
    if (len(ray) < 1e-6) return false;
    const QPolygonF poly = joinOutline(target);
    qreal best = 1e18;
    for (int i = 0; i < poly.size(); ++i) {
        const QPointF a = poly[i], s = poly[(i + 1) % poly.size()] - a;
        const qreal den = ray.x() * s.y() - ray.y() * s.x();
        if (std::abs(den) < 1e-12) continue;
        const QPointF ap = a - p;
        const qreal t = (ap.x() * s.y() - ap.y() * s.x()) / den;     // along the ray
        const qreal u = (ap.x() * ray.y() - ap.y() * ray.x()) / den; // along the edge
        if (t > 1e-9 && u >= 0 && u <= 1) best = std::min(best, t);
    }
    if (best > 1e17) return false;
    *at = fractionOf(target, p + ray * best);
    return true;
}

qreal outlineDepth(const Element &target, QPointF board)
{
    const QPointF p = unturned(target, board);
    const QPolygonF poly = joinOutline(target);
    qreal d = 1e18;
    for (int i = 0; i < poly.size(); ++i) d = std::min(d, len(nearestOn(p, poly[i], poly[(i + 1) % poly.size()]) - p));
    return poly.containsPoint(p, Qt::OddEvenFill) ? d : -d;
}

// ---- wire jumps ---------------------------------------------------------------------

qreal hopRadius(const Element &e) { return 5 + 1.5 * e.width; }

QList<QPointF> hopSpans(const Element &e, const QList<QPointF> &path, const QList<QList<QPointF>> &under)
{
    if (path.size() < 2) return {};
    QList<qreal> along{0};
    for (int i = 1; i < path.size(); ++i) along << along.last() + len(path[i] - path[i - 1]);
    const qreal total = along.last(), r = hopRadius(e);
    // Never under an arrowhead, nor so near an end that the hop would leave it
    const bool heads = e.type == Type::Arrow || !e.headStart.isEmpty() || !e.headEnd.isEmpty();
    const qreal room = r + 4 + (heads ? 9 + 2 * e.width : 0);
    QList<qreal> at;
    for (const QList<QPointF> &o : under) {
        if (o.size() < 2) continue;
        qreal oAlong = 0, oTotal = 0;
        for (int j = 1; j < o.size(); ++j) oTotal += len(o[j] - o[j - 1]);
        for (int j = 0; j + 1 < o.size(); ++j) {
            const QPointF c = o[j], dc = o[j + 1] - o[j];
            const qreal lc = len(dc);
            for (int i = 0; i + 1 < path.size(); ++i) {
                const QPointF a = path[i], da = path[i + 1] - path[i];
                const qreal la = len(da);
                const qreal den = da.x() * dc.y() - da.y() * dc.x();
                // Lines lying along each other don't cross
                if (la < 1e-9 || lc < 1e-9 || std::abs(den) < 0.15 * la * lc) continue;
                const QPointF ac = c - a;
                const qreal t = (ac.x() * dc.y() - ac.y() * dc.x()) / den;
                const qreal u = (ac.x() * da.y() - ac.y() * da.x()) / den;
                if (t < 0 || t >= 1 || u < 0 || u >= 1) continue;
                const qreal s = along[i] + t * la, so = oAlong + u * lc;
                // Lines meeting at an end (one joined where the other starts) touch, they don't cross
                if (so < 6 || oTotal - so < 6) continue;
                if (s < room || s > total - room) continue;
                at << s;
            }
            oAlong += lc;
        }
    }
    std::sort(at.begin(), at.end());
    // Crossings close together share one longer hop
    QList<QPointF> spans;
    for (qreal s : at) {
        if (!spans.isEmpty() && s - r <= spans.last().y() + r * 0.5) spans.last().setY(s + r);
        else spans << QPointF(s - r, s + r);
    }
    return spans;
}

QList<QPointF> hoppedPath(const QList<QPointF> &path, const QList<QPointF> &spans, qreal radius)
{
    if (path.size() < 2 || spans.isEmpty()) return path;
    QList<qreal> along{0};
    for (int i = 1; i < path.size(); ++i) along << along.last() + len(path[i] - path[i - 1]);
    auto pointAt = [&](qreal s, QPointF *dir) {
        int i = 0;
        while (i + 2 < path.size() && along[i + 1] < s) ++i;
        const qreal l = std::max<qreal>(1e-9, along[i + 1] - along[i]);
        const qreal t = std::clamp((s - along[i]) / l, 0.0, 1.0);
        if (dir) *dir = unit(path[i + 1] - path[i]);
        return path[i] + (path[i + 1] - path[i]) * t;
    };
    QList<QPointF> out;
    int next = 0;   // the path's next point not yet written
    for (const QPointF &span : spans) {
        const qreal a = span.x(), b = span.y();
        while (next < path.size() && along[next] < a - radius * 0.6) out << path[next++];
        // A short straight run into the hop, so the curve through the points stays on the line
        out << pointAt(a - radius * 0.6, nullptr);
        QPointF dir;
        pointAt((a + b) / 2, &dir);
        // The hop rises up the page (or to the left, for a line going straight down)
        QPointF n(dir.y(), -dir.x());
        if (n.y() > 1e-9 || (std::abs(n.y()) <= 1e-9 && n.x() > 0)) n = -n;
        const int k = std::max(8, int((b - a) / radius * 5));
        for (int j = 0; j <= k; ++j) {
            const qreal f = qreal(j) / k;
            out << pointAt(a + (b - a) * f, nullptr) + n * radius * std::sin(M_PI * f);
        }
        out << pointAt(b + radius * 0.6, nullptr);
        while (next < path.size() && along[next] <= b + radius * 0.6) ++next;
    }
    while (next < path.size()) out << path[next++];
    return out;
}

// ---- JSON -----------------------------------------------------------------------

namespace
{
QString fillName(Fill f) { return f == Fill::Solid ? "solid" : f == Fill::Hatched ? "hatched" : "none"; }
Fill fillFrom(const QString &s) { return s == "solid" ? Fill::Solid : s == "hatched" ? Fill::Hatched : Fill::None; }
QString dashName(Dash d) { return d == Dash::Dashed ? "dashed" : d == Dash::Dotted ? "dotted" : "solid"; }
Dash dashFrom(const QString &s) { return s == "dashed" ? Dash::Dashed : s == "dotted" ? Dash::Dotted : Dash::Solid; }
QString endsName(Ends e) { return e == Ends::None ? "none" : e == Ends::Both ? "both" : "end"; }
Ends endsFrom(const QString &s) { return s == "none" ? Ends::None : s == "both" ? Ends::Both : Ends::End; }

QJsonArray pointsJson(const QList<QPointF> &pts)
{
    QJsonArray a;
    for (const QPointF &p : pts) {
        a.append(r2(p.x()));
        a.append(r2(p.y()));
    }
    return a;
}
QList<QPointF> pointsFrom(const QJsonArray &a)
{
    QList<QPointF> pts;
    for (int i = 0; i + 1 < a.size(); i += 2) pts << QPointF(a[i].toDouble(), a[i + 1].toDouble());
    return pts;
}
qreal r4(qreal v) { return std::round(v * 10000) / 10000; }
QJsonObject bindJson(const Bind &b)
{
    if (!b.placed()) return QJsonObject{{"id", b.id}};
    return QJsonObject{{"id", b.id}, {"x", r4(b.at.x())}, {"y", r4(b.at.y())}};
}
Bind bindFrom(const QJsonValue &v)
{
    Bind b;
    if (!v.isObject()) return b;
    const QJsonObject o = v.toObject();
    b.id = o.value("id").toInt();
    // Only the shape named (no spot): placed by the board, where the end is
    if (!o.value("x").isDouble() || !o.value("y").isDouble() || !std::isfinite(o.value("x").toDouble())
        || !std::isfinite(o.value("y").toDouble())) {
        b.at = QPointF(-1, -1);
        return b;
    }
    b.at = QPointF(std::clamp(o.value("x").toDouble(), 0.0, 1.0), std::clamp(o.value("y").toDouble(), 0.0, 1.0));
    return b;
}
QColor colourFrom(const QJsonValue &v, const QColor &fallback)
{
    const QColor c = QColor::fromString(v.toString());
    return c.isValid() ? c : fallback;
}
qreal finite(qreal v, qreal fallback) { return std::isfinite(v) ? v : fallback; }
}

QJsonObject toJson(const Element &e)
{
    QJsonObject o{{"id", e.id}, {"type", typeName(e.type)}};
    if (e.page) o["page"] = e.page;
    if (e.type == Type::Page) {
        o["name"] = e.name;
        o["order"] = e.order;
        return o;
    }
    if (isBoxType(e.type)) {
        o["x"] = r2(e.box.x());
        o["y"] = r2(e.box.y());
        o["w"] = r2(e.box.width());
        o["h"] = r2(e.box.height());
        if (e.angle != 0) o["angle"] = r2(e.angle);
    }
    if (!e.points.isEmpty()) o["points"] = pointsJson(e.points);
    if (!e.pressure.isEmpty()) {
        QJsonArray p;
        for (qreal v : e.pressure) p.append(std::round(v * 1000) / 1000);
        o["pressure"] = p;
    }
    if (isLinear(e.type)) {
        if (e.bend != 0) o["bend"] = r2(e.bend);
        if (e.start.id) o["start"] = bindJson(e.start);
        if (e.end.id) o["end"] = bindJson(e.end);
        if (e.type == Type::Arrow) o["ends"] = endsName(e.ends);
        if (e.jumps) o["jumps"] = true;
        // Said either way for a Mermaid diagram's lines (older files' curve by themselves)
        if (e.curved || e.owner) o["curved"] = e.curved;
        if (e.elbow) o["elbow"] = true;
    }
    o["stroke"] = colourName(e.stroke);
    if (canFill(e.type) || e.type == Type::Sticky) {
        o["fill"] = colourName(e.fill);
        o["fillKind"] = fillName(e.fillKind);
    }
    o["sketchy"] = e.sketchy;
    o["rough"] = e.rough;
    o["width"] = r2(e.width);
    if (e.dash != Dash::Solid) o["dash"] = dashName(e.dash);
    if (e.round) o["round"] = true;
    if (e.opacity != 1) o["opacity"] = r2(e.opacity);
    if (!e.text.isEmpty() || e.type == Type::Text || e.type == Type::Mermaid) {
        o["text"] = e.text;
        o["hand"] = e.hand;
        o["fontSize"] = r2(e.fontSize);
    } else if (takesLabel(e.type)) {
        o["hand"] = e.hand;
        o["fontSize"] = r2(e.fontSize);
    }
    if (!e.symbol.isEmpty()) o["symbol"] = e.symbol;
    if (!e.picture.isEmpty()) o["picture"] = e.picture;
    if (!e.crop.isEmpty()) o["crop"] = QJsonArray{r2(e.crop.x()), r2(e.crop.y()), r2(e.crop.width()), r2(e.crop.height())};
    if (e.type == Type::Frame) {
        o["name"] = e.name;
        o["order"] = e.order;
    }
    if (e.group) o["group"] = e.group;
    if (e.locked) o["locked"] = true;
    if (e.parent) o["parent"] = e.parent;
    if (e.owner) o["owner"] = e.owner;
    if (!e.key.isEmpty()) o["key"] = e.key;
    if (!e.headStart.isEmpty()) o["headStart"] = e.headStart;
    if (!e.headEnd.isEmpty()) o["headEnd"] = e.headEnd;
    if (!e.extra.isEmpty()) o["extra"] = e.extra;
    if (e.type == Type::Mermaid) o["name"] = e.name;
    o["seed"] = qint64(e.seed);
    return o;
}

bool fromJson(const QJsonObject &o, Element *out)
{
    bool ok = false;
    Element e;
    e.type = typeFromName(o.value("type").toString(), &ok);
    if (!ok) return false;
    e.id = o.value("id").toInt();
    if (e.id <= 0) return false;
    e.box = QRectF(finite(o.value("x").toDouble(), 0), finite(o.value("y").toDouble(), 0),
                   std::max(0.0, finite(o.value("w").toDouble(), 0)), std::max(0.0, finite(o.value("h").toDouble(), 0)));
    e.angle = finite(o.value("angle").toDouble(), 0);
    e.points = pointsFrom(o.value("points").toArray());
    for (const QPointF &p : e.points)
        if (!std::isfinite(p.x()) || !std::isfinite(p.y())) return false;
    for (const QJsonValue &v : o.value("pressure").toArray()) e.pressure << std::clamp(v.toDouble(), 0.0, 1.0);
    if (e.pressure.size() != e.points.size()) e.pressure.clear();
    e.bend = finite(o.value("bend").toDouble(), 0);
    e.start = bindFrom(o.value("start"));
    e.end = bindFrom(o.value("end"));
    e.ends = endsFrom(o.value("ends").toString());
    e.jumps = isLinear(e.type) && o.value("jumps").toBool();
    e.stroke = colourFrom(o.value("stroke"), e.stroke);
    e.fill = colourFrom(o.value("fill"), e.fill);
    e.fillKind = fillFrom(o.value("fillKind").toString());
    e.sketchy = o.value("sketchy").toBool(true);
    e.rough = std::clamp(o.value("rough").toDouble(1), 0.1, 3.0);
    e.width = std::clamp(o.value("width").toDouble(2), 0.5, 60.0);
    e.dash = dashFrom(o.value("dash").toString());
    e.round = o.value("round").toBool();
    e.opacity = std::clamp(o.value("opacity").toDouble(1), 0.05, 1.0);
    e.text = o.value("text").toString();
    e.hand = o.value("hand").toBool(true);
    e.fontSize = std::clamp(o.value("fontSize").toDouble(24), 6.0, 400.0);
    e.symbol = o.value("symbol").toString();
    e.picture = o.value("picture").toString();
    const QJsonArray c = o.value("crop").toArray();
    if (c.size() == 4) e.crop = QRectF(c[0].toDouble(), c[1].toDouble(), c[2].toDouble(), c[3].toDouble());
    e.name = o.value("name").toString();
    e.order = o.value("order").toInt();
    e.page = std::max(0, o.value("page").toInt());
    e.group = o.value("group").toInt();
    e.locked = o.value("locked").toBool();
    e.parent = o.value("parent").toInt();
    e.owner = o.value("owner").toInt();
    // Lines curved by themselves before 13 Dec 2026; now only when asked. A Mermaid
    // diagram's lines still do (its layout plans the curves): older files don't say
    e.curved = isLinear(e.type) && (o.contains("curved") ? o.value("curved").toBool() : e.owner != 0);
    e.elbow = isLinear(e.type) && o.value("elbow").toBool();
    e.key = o.value("key").toString().left(200);
    e.headStart = o.value("headStart").toString().left(20);
    e.headEnd = o.value("headEnd").toString().left(20);
    e.extra = o.value("extra").toObject();
    e.seed = quint32(o.value("seed").toInteger(1));
    if (isLinear(e.type) && e.points.size() < 2) return false;
    if (isFreehand(e.type) && e.points.isEmpty()) return false;
    if (isLinear(e.type) || isFreehand(e.type)) {
        e.angle = 0;
        fitBoxToPoints(e);
    }
    *out = e;
    return true;
}
}
