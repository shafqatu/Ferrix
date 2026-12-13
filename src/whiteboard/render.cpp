#include "render.h"

#include "board.h"
#include "roughpen.h"
#include "sketch.h"   // Ferrix.Draw: smooth freehand paths

#include <QFontMetricsF>
#include <QPainter>
#include <algorithm>
#include <cmath>

namespace Wb
{
namespace
{
qreal dist(QPointF a, QPointF b) { return std::hypot(a.x() - b.x(), a.y() - b.y()); }

// The point `back` along a polyline from its end (an arrowhead's direction)
QPointF pointBack(const QList<QPointF> &pts, qreal back, bool fromEnd)
{
    if (pts.size() < 2) return pts.isEmpty() ? QPointF() : pts.first();
    qreal walked = 0;
    const int n = pts.size();
    for (int k = 1; k < n; ++k) {
        const QPointF a = fromEnd ? pts[n - k] : pts[k - 1];
        const QPointF b = fromEnd ? pts[n - k - 1] : pts[k];
        const qreal d = dist(a, b);
        if (walked + d >= back && d > 1e-9) return a + (b - a) * ((back - walked) / d);
        walked += d;
    }
    return fromEnd ? pts.first() : pts.last();
}

QPolygonF subsample(const QPolygonF &p, int every)
{
    QPolygonF out;
    for (int i = 0; i < p.size(); i += every) out << p[i];
    return out;
}

// Points every `step` along a closed outline: a smooth curve through them keeps to
// the outline (uneven points, long straight sides between busy corners, overshoot)
QPolygonF resample(const QPolygonF &p, qreal step)
{
    QPolygonF out;
    if (p.size() < 3 || step <= 0) return p;
    qreal carry = 0;
    for (int i = 0; i < p.size(); ++i) {
        const QPointF a = p[i], b = p[(i + 1) % p.size()];
        const qreal len = std::hypot(b.x() - a.x(), b.y() - a.y());
        qreal at = carry;
        while (at < len && out.size() < 4000) {
            out << a + (b - a) * (at / len);
            at += step;
        }
        carry = at - len;
    }
    return out.size() >= 3 ? out : p;
}
}

QColor Renderer::ink(const QColor &c, bool dark)
{
    if (!dark) return c;
    float h, s, l, a;
    c.getHslF(&h, &s, &l, &a);
    l = 1.0f - l;
    // Keep strong colours strong: pull the middle a little towards light
    l = std::clamp(l * 0.9f + 0.08f, 0.06f, 0.94f);
    return QColor::fromHslF(h, s, l, a);
}

QColor Renderer::paperColour(bool dark) { return dark ? QColor(0x17, 0x1D, 0x29) : QColor(Qt::white); }

QColor Renderer::dotColour(bool dark)
{
    return dark ? QColor::fromRgbF(1, 1, 1, 0.16f) : QColor::fromRgbF(15 / 255.f, 23 / 255.f, 42 / 255.f, 0.18f);
}

QColor Renderer::hatchColour(const Element &e)
{
    float h, s, l, a;
    e.fill.getHslF(&h, &s, &l, &a);
    // White or black fills (the one-bit theme's) hatch in the line's colour
    if (s < 0.08f && (l > 0.9f || l < 0.1f)) return e.stroke;
    return QColor::fromHslF(h < 0 ? 0 : h, std::min(1.0f, s * 1.05f), l * 0.66f, a);
}

QFont Renderer::font(const Element &e, const Look &look)
{
    QFont f;
    if (e.hand) {
        f.setFamilies({look.handFont, QStringLiteral("Caveat"), QStringLiteral("Comic Neue"), QStringLiteral("DejaVu Sans")});
        f.setWeight(QFont::DemiBold);
        f.setPixelSize(std::max(1, int(std::round(e.fontSize))));
    } else {
        f.setFamilies({look.normalFont, QStringLiteral("Inter"), QStringLiteral("DejaVu Sans")});
        f.setWeight(e.type == Type::Text && e.fontSize >= 36 ? QFont::DemiBold : QFont::Normal);
        f.setPixelSize(std::max(1, int(std::round(e.fontSize * 0.62))));
    }
    f.setStyleStrategy(QFont::PreferAntialias);
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

bool Renderer::labelBelow(const Element &e)
{
    static const QStringList below = {"laptop", "desktop", "server", "router", "phone"};
    return e.type == Type::Symbol && below.contains(e.symbol);
}

QRectF Renderer::textRect(const Element &e, const Look &look)
{
    const QRectF b = e.box;
    if (isLinear(e.type)) {
        // Words on a line or arrow sit on its middle
        const QList<QPointF> pts = linearPath(e, 24);
        QPointF mid = pts.isEmpty() ? b.center() : pts.size() == 2 ? (pts[0] + pts[1]) / 2 : pts[pts.size() / 2];
        const QSizeF s = measure(e.text, font(e, look), 200);
        return QRectF(mid - QPointF(s.width() / 2, s.height() / 2), s);
    }
    switch (e.type) {
    case Type::Text: return b;
    case Type::Sticky: return b.adjusted(16, 14, -16, -14);
    case Type::Ellipse: {
        const qreal k = (1 - 0.7071) / 2;
        return b.adjusted(b.width() * k + 4, b.height() * k, -b.width() * k - 4, -b.height() * k);
    }
    case Type::Diamond: return b.adjusted(b.width() * 0.2, b.height() * 0.2, -b.width() * 0.2, -b.height() * 0.2);
    case Type::Triangle: return b.adjusted(b.width() * 0.22, b.height() * 0.42, -b.width() * 0.22, -b.height() * 0.04);
    case Type::Symbol:
        if (labelBelow(e)) {
            const QFontMetricsF fm(font(e, look));
            return QRectF(b.left() - 60, b.bottom() + 2, b.width() + 120, fm.height() * 2.4);
        }
        return b.adjusted(b.width() * 0.14, b.height() * 0.16, -b.width() * 0.14, -b.height() * 0.16);
    default: return b.adjusted(8, 6, -8, -6);
    }
}

int Renderer::textFlags(const Element &e)
{
    if (isLinear(e.type)) return Qt::AlignCenter | Qt::TextWordWrap;
    if (e.type == Type::Text) return Qt::AlignLeft | Qt::AlignTop;
    if (e.type == Type::Sticky) return Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap;
    if (labelBelow(e)) return Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap;
    return Qt::AlignCenter | Qt::TextWordWrap;
}

QSizeF Renderer::measure(const QString &text, const QFont &f, qreal wrapWidth)
{
    const QFontMetricsF fm(f);
    const QString t = text.isEmpty() ? QStringLiteral(" ") : text;
    const QRectF r = fm.boundingRect(QRectF(0, 0, wrapWidth > 0 ? wrapWidth : 1e6, 1e6),
                                     Qt::AlignLeft | Qt::AlignTop | (wrapWidth > 0 ? Qt::TextWordWrap : 0), t);
    return QSizeF(std::ceil(r.width()) + 2, std::ceil(std::max(r.height(), fm.height())));
}

qreal Renderer::cornerRadius(const Element &e)
{
    return Wb::cornerRadius(e);
}

namespace
{
// An arrowhead of a named kind at `tip`, coming from `from`
void headShape(QPainterPath &open, QPainterPath &inkFill, QPainterPath &paperFill, const QString &kind,
               QPointF from, QPointF tip, qreal size, quint32 seed, qreal rough)
{
    if (kind.isEmpty() || kind == QLatin1String("none")) return;
    QPointF d = tip - from;
    const qreal l = std::hypot(d.x(), d.y());
    if (l < 1e-6) return;
    d /= l;
    const QPointF n(-d.y(), d.x());
    auto at = [&](qreal back, qreal side) { return tip - d * back + n * side; };
    const qreal w = size * 0.5;
    if (kind == QLatin1String("arrow")) {
        Rough::arrowHead(open, tip - d * size, tip, size, seed, rough);
    } else if (kind.startsWith(QLatin1String("triangle"))) {
        const QPolygonF tri({tip, at(size * 1.1, w), at(size * 1.1, -w)});
        QPainterPath shape;
        shape.addPolygon(tri);
        shape.closeSubpath();
        (kind.endsWith(QLatin1String("Filled")) ? inkFill : paperFill).addPath(shape);
        Rough::poly(open, tri, seed, rough * 0.6);
    } else if (kind.startsWith(QLatin1String("diamond"))) {
        const QPolygonF dia({tip, at(size * 0.9, w * 0.8), at(size * 1.8, 0), at(size * 0.9, -w * 0.8)});
        QPainterPath shape;
        shape.addPolygon(dia);
        shape.closeSubpath();
        (kind.endsWith(QLatin1String("Filled")) ? inkFill : paperFill).addPath(shape);
        Rough::poly(open, dia, seed, rough * 0.6);
    } else if (kind.startsWith(QLatin1String("circle"))) {
        const QRectF r(tip - d * (w * 0.9) - QPointF(w * 0.9, w * 0.9), QSizeF(w * 1.8, w * 1.8));
        QPainterPath shape;
        shape.addEllipse(r);
        (kind.endsWith(QLatin1String("Filled")) ? inkFill : paperFill).addPath(shape);
        Rough::ellipse(open, r, seed, rough * 0.6);
    } else if (kind == QLatin1String("cross")) {
        const QPointF c = tip - d * w;
        Rough::line(open, c + (d + n) * w * 0.7, c - (d + n) * w * 0.7, seed, rough * 0.6, 1);
        Rough::line(open, c + (d - n) * w * 0.7, c - (d - n) * w * 0.7, seed + 1, rough * 0.6, 1);
    } else {
        // Crow's feet (entity relationships): bars, rings and forks near the end
        const bool many = kind.endsWith(QLatin1String("OrMore"));
        const bool zero = kind.startsWith(QLatin1String("zero"));
        const qreal fork = size;
        if (many) {
            Rough::line(open, at(fork, 0), at(0, w * 1.1), seed, rough * 0.6, 1);
            Rough::line(open, at(fork, 0), at(0, -w * 1.1), seed + 2, rough * 0.6, 1);
        }
        // the bar: "exactly one" has two, "one or more" and "zero or one" one
        const qreal barAt = many ? fork + 4 : 6;
        if (kind == QLatin1String("one")) {
            Rough::line(open, at(6, w), at(6, -w), seed + 3, rough * 0.6, 1);
            Rough::line(open, at(11, w), at(11, -w), seed + 4, rough * 0.6, 1);
        } else if (!zero) {
            Rough::line(open, at(barAt, w), at(barAt, -w), seed + 3, rough * 0.6, 1);
        }
        if (zero) {
            const qreal r = w * 0.55;
            const QPointF c = tip - d * (barAt + (many ? r : 6 + r));
            const QRectF rect(c - QPointF(r, r), QSizeF(2 * r, 2 * r));
            QPainterPath ring;
            ring.addEllipse(rect);
            paperFill.addPath(ring);
            Rough::ellipse(open, rect, seed + 5, rough * 0.5);
            if (!many) Rough::line(open, at(6, w), at(6, -w), seed + 6, rough * 0.6, 1);
        }
    }
}
}

void Renderer::addHead(Paths &c, const QString &kind, QPointF from, QPointF tip, qreal size, quint32 seed, qreal rough)
{
    headShape(c.stroke, c.inkFill, c.paperFill, kind, from, tip, size, seed, rough);
}

const Renderer::Paths &Renderer::paths(const Element &e)
{
    Paths &c = m_cache[e.id];
    if (c.rev == e.rev && e.rev != 0) return c;
    c = Paths();
    c.rev = e.rev;
    const qreal rough = e.roughness();
    const QRectF b = e.box;
    switch (e.type) {
    case Type::Rect:
    case Type::Diamond:
    case Type::Triangle:
    case Type::Polygon: {
        const QPolygonF pts = outline(e);
        if (e.round) {
            Rough::roundPoly(c.stroke, pts, cornerRadius(e), e.seed, rough);
            const QPolygonF o = Rough::roundPolyOutline(pts, cornerRadius(e));
            if (e.fillKind == Fill::Solid)
                c.fill = rough > 0 ? Rough::blobRound(resample(o, std::clamp(cornerRadius(e) * 0.8, 6.0, 22.0)), e.seed + 9, rough) : Rough::blob(o, 0, 0);
            if (e.fillKind == Fill::Hatched) Rough::hatch(c.hatch, o, 6 + e.width * 1.5, e.seed + 13, rough);
        } else {
            Rough::poly(c.stroke, pts, e.seed, rough);
            if (e.fillKind == Fill::Solid) c.fill = Rough::blob(pts, e.seed + 9, rough);
            if (e.fillKind == Fill::Hatched) Rough::hatch(c.hatch, pts, 6 + e.width * 1.5, e.seed + 13, rough);
        }
        break;
    }
    case Type::Ellipse: {
        Rough::ellipse(c.stroke, b, e.seed, rough);
        if (e.fillKind == Fill::Solid) {
            if (rough > 0) c.fill = Rough::blobRound(Rough::ellipsePts(b, 18), e.seed + 9, rough);
            else c.fill.addEllipse(b);
        }
        if (e.fillKind == Fill::Hatched) Rough::hatch(c.hatch, Rough::ellipsePts(b, 36), 6 + e.width * 1.5, e.seed + 13, rough);
        break;
    }
    case Type::Symbol: {
        Rough::symbol(c.stroke, e.symbol, b, e.seed, rough);
        const QPolygonF o = Rough::symbolOutline(e.symbol, b);
        if (!o.isEmpty()) {
            if (e.fillKind == Fill::Solid) c.fill = rough > 0 && o.size() > 12 ? Rough::blobRound(subsample(o, 2), e.seed + 9, rough)
                                                                               : Rough::blob(o, e.seed + 9, rough);
            if (e.fillKind == Fill::Hatched) Rough::hatch(c.hatch, o, 6 + e.width * 1.5, e.seed + 13, rough);
        }
        break;
    }
    case Type::Line:
    case Type::Arrow: {
        const QList<QPointF> pts = linearPath(e);
        // Wire jumps: the line hops over the lines it crosses (the board works out where)
        Rough::curve(c.stroke, e.hops.isEmpty() ? pts : hoppedPath(linearPath(e, 24), e.hops, hopRadius(e)), e.seed, rough);
        if (pts.size() >= 2) {
            const qreal head = 9 + 2 * e.width;
            const bool styledHeads = !e.headStart.isEmpty() || !e.headEnd.isEmpty();
            if (styledHeads) {
                addHead(c, e.headEnd, pointBack(pts, head, true), pts.last(), head, e.seed + 23, rough);
                addHead(c, e.headStart, pointBack(pts, head, false), pts.first(), head, e.seed + 29, rough);
            } else if (e.type == Type::Arrow) {
                if (e.ends != Ends::None) Rough::arrowHead(c.stroke, pointBack(pts, head, true), pts.last(), head, e.seed, rough);
                if (e.ends == Ends::Both) Rough::arrowHead(c.stroke, pointBack(pts, head, false), pts.first(), head, e.seed + 17, rough);
            }
        }
        break;
    }
    case Type::Pen:
        if (!e.pressure.isEmpty()) {
            QList<qreal> widths;
            for (qreal p : e.pressure) widths << e.width * (0.3 + 1.2 * p);
            c.stroke = Rough::ink(e.points, widths);
            c.fillIsStroke = true;
        } else {
            c.stroke = FerrixDraw::Sketch::smoothPath(e.points);
        }
        break;
    case Type::Highlighter:
        c.stroke = FerrixDraw::Sketch::smoothPath(e.points);
        break;
    default: break;
    }
    return c;
}

void Renderer::paintBranch(QPainter *p, const Board &board, const Element &child, const Look &look)
{
    const Element *parent = board.find(child.parent);
    if (!parent) return;
    const bool right = child.box.center().x() >= parent->box.center().x();
    const QPointF a = right ? QPointF(parent->box.right(), parent->box.center().y()) : QPointF(parent->box.left(), parent->box.center().y());
    const QPointF b = right ? QPointF(child.box.left(), child.box.center().y()) : QPointF(child.box.right(), child.box.center().y());
    QPainterPath path;
    Rough::bend(path, a, b, child.seed + 501, child.roughness());
    QPen pen(ink(child.stroke, look.darkPaper), board.mindLevel(child.id) <= 1 ? 2.2 : 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p->save();
    p->setOpacity(look.faded.contains(child.id) ? 0.25 : child.opacity);
    p->setPen(pen);
    p->setBrush(Qt::NoBrush);
    p->drawPath(path);
    p->restore();
}

void Renderer::paint(QPainter *p, const Board &board, const Look &look)
{
    const QList<Element> &all = board.elements();
    auto wanted = [&](const Element &e) {
        if (!look.only.isEmpty() && !look.only.contains(e.id)) return false;
        if (look.hidden.contains(e.id)) return false;
        if (!look.visible.isEmpty() && !bounds(e).intersects(look.visible)) return false;
        return true;
    };
    // Frames under everything, then mind map branches, then the rest bottom to top
    for (const Element &e : all)
        if (e.type == Type::Frame && wanted(e)) paintElement(p, board, e, look);
    for (const Element &e : all)
        if (e.parent && wanted(e)) paintBranch(p, board, e, look);
    for (const Element &e : all)
        if (e.type != Type::Frame && wanted(e)) paintElement(p, board, e, look);
}

void Renderer::paintElement(QPainter *p, const Board &board, const Element &e, const Look &look)
{
    const bool dark = look.darkPaper;
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setRenderHint(QPainter::SmoothPixmapTransform);
    qreal opacity = e.opacity * (look.faded.contains(e.id) ? 0.25 : 1);
    p->setOpacity(opacity);
    p->setTransform(rotation(e), true);

    auto strokePen = [&](const QColor &colour, qreal width, bool withDash) {
        QPen pen(ink(colour, dark), width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        if (withDash && e.dash == Dash::Dashed) pen.setDashPattern({3.5, 3});
        if (withDash && e.dash == Dash::Dotted) pen.setDashPattern({0.01, 2.6});
        return pen;
    };
    auto drawWords = [&](const QColor &colour) {
        if (e.text.isEmpty() || look.hideTextOf == e.id) return;
        p->setPen(ink(colour, dark));
        p->setFont(font(e, look));
        p->drawText(textRect(e, look), textFlags(e) | Qt::TextDontClip, e.text);
    };

    switch (e.type) {
    case Type::Rect:
    case Type::Ellipse:
    case Type::Diamond:
    case Type::Triangle:
    case Type::Polygon:
    case Type::Symbol: {
        const Paths &c = paths(e);
        if (!c.fill.isEmpty()) {
            p->setPen(Qt::NoPen);
            p->setBrush(ink(e.fill, dark));
            p->drawPath(c.fill);
        }
        if (!c.hatch.isEmpty()) {
            p->setBrush(Qt::NoBrush);
            QPen hp = strokePen(hatchColour(e), std::max<qreal>(1, e.width * 0.7), false);
            p->setPen(hp);
            p->setOpacity(opacity * 0.9);
            p->drawPath(c.hatch);
            p->setOpacity(opacity);
        }
        p->setBrush(Qt::NoBrush);
        p->setPen(strokePen(e.stroke, e.width, true));
        p->drawPath(c.stroke);
        drawWords(e.stroke);
        break;
    }
    case Type::Line:
    case Type::Arrow: {
        const Paths &c = paths(e);
        p->setBrush(Qt::NoBrush);
        p->setPen(strokePen(e.stroke, e.width, true));
        p->drawPath(c.stroke);
        // Styled heads: hollow ones cover the line with paper, filled ones with ink
        if (!c.paperFill.isEmpty() || !c.inkFill.isEmpty()) {
            p->setPen(strokePen(e.stroke, e.width, false));
            if (!c.paperFill.isEmpty()) {
                p->setBrush(paperColour(dark));
                p->drawPath(c.paperFill);
            }
            if (!c.inkFill.isEmpty()) {
                p->setBrush(ink(e.stroke, dark));
                p->drawPath(c.inkFill);
            }
        }
        // Words on the arrow, on a patch of paper
        if (!e.text.isEmpty() && look.hideTextOf != e.id) {
            const QRectF tr = textRect(e, look).adjusted(-5, -2, 5, 2);
            p->setPen(Qt::NoPen);
            p->setBrush(paperColour(dark));
            p->drawRoundedRect(tr, 4, 4);
            drawWords(e.stroke);
        }
        break;
    }
    case Type::Mermaid:
        break;   // its shapes are drawn as themselves
    case Type::Pen: {
        const Paths &c = paths(e);
        if (c.fillIsStroke) {
            p->setPen(Qt::NoPen);
            p->setBrush(ink(e.stroke, dark));
            p->drawPath(c.stroke);
        } else {
            p->setBrush(Qt::NoBrush);
            p->setPen(strokePen(e.stroke, e.width, false));
            p->drawPath(c.stroke);
        }
        break;
    }
    case Type::Highlighter: {
        const Paths &c = paths(e);
        QColor colour = ink(e.stroke, dark);
        colour.setAlphaF(dark ? 0.38f : 0.5f);
        if (!dark) p->setCompositionMode(QPainter::CompositionMode_Multiply);
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(colour, e.width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->drawPath(c.stroke);
        break;
    }
    case Type::Text:
        drawWords(e.stroke);
        break;
    case Type::Sticky: {
        const QRectF b = e.box;
        // A soft shadow under the note
        p->setPen(Qt::NoPen);
        for (int i = 3; i >= 1; --i) {
            p->setBrush(QColor(15, 23, 42, dark ? 40 : 14 + i * 4));
            p->drawRect(b.translated(0.5 * i, 2.0 * i).adjusted(i * 0.6, 0, -i * 0.6, 0));
        }
        p->setBrush(ink(e.fill, dark));
        if (e.fill.lightnessF() > 0.97 || e.stroke == e.fill) p->setPen(QPen(ink(e.stroke, dark), 1));
        p->drawRect(b);
        drawWords(e.stroke);
        break;
    }
    case Type::Picture: {
        const QRectF b = e.box;
        const QImage img = look.exporting ? board.pictureImage(e.picture) : board.screenImage(e.picture);
        p->setPen(Qt::NoPen);
        p->setBrush(QColor(15, 23, 42, 30));
        p->drawRect(b.translated(0, 2).adjusted(-1, 0, 1, 1));
        if (img.isNull()) {
            p->setBrush(QColor(148, 163, 184, 80));
            p->drawRect(b);
            break;
        }
        const QSize full = board.pictureSize(e.picture);
        QRectF src = e.crop.isEmpty() ? QRectF(QPointF(0, 0), QSizeF(full)) : e.crop;
        if (full.width() > 0 && img.width() != full.width()) {
            const qreal k = qreal(img.width()) / full.width();
            src = QRectF(src.x() * k, src.y() * k, src.width() * k, src.height() * k);
        }
        p->drawImage(b, img, src);
        break;
    }
    case Type::Frame: {
        if (!look.frameChrome) break;
        const QRectF b = e.box;
        p->setBrush(Qt::NoBrush);
        QPen pen(ink(QColor(0x94, 0xA3, 0xB8), dark), 1.5 / std::max(0.2, look.zoom) * std::min(1.0, look.zoom * 1.0));
        pen.setCosmetic(false);
        pen.setWidthF(std::max(1.0, 1.5 / std::max(0.25, look.zoom)));
        p->setPen(pen);
        p->drawRect(b);
        // Its name, above the top-left corner, readable at any zoom
        const qreal z = std::clamp(look.zoom, 0.25, 4.0);
        QFont f;
        f.setFamilies({look.normalFont, QStringLiteral("Inter")});
        f.setPixelSize(std::max(1, int(std::round(12 / z))));
        f.setWeight(QFont::DemiBold);
        const int number = board.slides().indexOf(e.id) + 1;
        const QString label = e.name.isEmpty() ? QString::number(number) : QStringLiteral("%1 · %2").arg(number).arg(e.name);
        const QFontMetricsF fm(f);
        const QRectF chip(b.left(), b.top() - fm.height() - 10 / z, fm.horizontalAdvance(label) + 16 / z, fm.height() + 6 / z);
        p->setPen(Qt::NoPen);
        p->setBrush(ink(QColor(0xE2, 0xE8, 0xF0), dark));
        p->drawRoundedRect(chip, 5 / z, 5 / z);
        p->setPen(ink(QColor(0x33, 0x41, 0x55), dark));
        p->setFont(f);
        p->drawText(chip, Qt::AlignCenter, label);
        break;
    }
    }
    p->restore();
}
}
