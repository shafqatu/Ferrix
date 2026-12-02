#include "element.h"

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
    {Type::Symbol, "symbol"}, {Type::Polygon, "polygon"}, {Type::Mermaid, "mermaid"},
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
bool canRotate(Type t) { return isBoxType(t) && t != Type::Frame && t != Type::Mermaid; }
bool takesLabel(Type t)
{
    return t == Type::Rect || t == Type::Ellipse || t == Type::Diamond || t == Type::Triangle || t == Type::Symbol
        || t == Type::Sticky || t == Type::Text || t == Type::Polygon || t == Type::Line || t == Type::Arrow;
}
bool canBind(Type t) { return isBoxType(t) && t != Type::Frame && t != Type::Mermaid; }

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
        const QPolygonF s = Rough::symbolOutline(e.symbol, b);
        return s.isEmpty() ? Rough::rectPts(b) : s;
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
    const QPointF dir = unit(e.points.last() - e.points.first());
    const bool startOk = e.startNormal.isNull() || dot(e.startNormal, dir) > 0.97;
    const bool endOk = e.endNormal.isNull() || dot(e.endNormal, -dir) > 0.97;
    return startOk && endOk;
}

QList<QPointF> linearPath(const Element &e, int steps)
{
    if (e.points.size() < 2) return e.points;
    const QPointF p0 = e.points.first(), p1 = e.points.last();
    if (linearIsStraight(e)) return {p0, p1};
    QList<QPointF> out;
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
    // Where a ray from the middle towards each side meets the outline
    QPolygonF poly;
    if (target.type == Type::Triangle || target.type == Type::Polygon) poly = unitPolygon(target);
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

QPointF anchorPoint(const Element &target, QPointF at)
{
    const QRectF &b = target.box;
    return rotation(target).map(QPointF(b.x() + at.x() * b.width(), b.y() + at.y() * b.height()));
}

QPointF anchorNormal(const Element &target, QPointF at)
{
    const QPointF d((at.x() - 0.5) * std::max<qreal>(1, target.box.width()),
                    (at.y() - 0.5) * std::max<qreal>(1, target.box.height()));
    QPointF n;
    if (std::abs(d.x()) >= std::abs(d.y())) n = QPointF(d.x() >= 0 ? 1 : -1, 0);
    else n = QPointF(0, d.y() >= 0 ? 1 : -1);
    if (target.angle != 0 && canRotate(target.type)) {
        QTransform t;
        t.rotate(target.angle);
        n = t.map(n);
    }
    return n;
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
QJsonObject bindJson(const Bind &b)
{
    return QJsonObject{{"id", b.id}, {"x", r2(b.at.x())}, {"y", r2(b.at.y())}};
}
Bind bindFrom(const QJsonValue &v)
{
    Bind b;
    if (!v.isObject()) return b;
    const QJsonObject o = v.toObject();
    b.id = o.value("id").toInt();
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
    e.group = o.value("group").toInt();
    e.locked = o.value("locked").toBool();
    e.parent = o.value("parent").toInt();
    e.owner = o.value("owner").toInt();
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
