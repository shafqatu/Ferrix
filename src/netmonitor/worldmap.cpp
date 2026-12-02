#include "worldmap.h"
#include "lookup.h"

#include <QFile>
#include <QFontMetricsF>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineF>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>

#include <algorithm>
#include <cmath>
#include <mutex>

namespace
{
// The board's view of the map: 760 x 372 from y = -14, so the land sits a little
// below the top and the legend has room at the bottom.
constexpr qreal kViewWidth = 760, kViewTop = -14, kViewHeight = 372;

const QList<QPointF> &dotPoints()
{
    static QList<QPointF> points;
    static std::once_flag once;
    std::call_once(once, [] {
        QFile f(QStringLiteral(":/netmonitor/world-dots.json"));
        if (!f.open(QIODevice::ReadOnly)) return;
        for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll()).object().value("dots").toArray()) {
            const QJsonArray lonLat = v.toArray();
            if (lonLat.size() == 2) points.append(netmon::project(lonLat[1].toDouble(), lonLat[0].toDouble()));
        }
    });
    return points;
}

// Several apps' pins in one country sit side by side, and their lines bend
// by different amounts, so each can be seen.
const QPointF kSpread[] = {{0, 0}, {7, 3}, {-7, 3}, {0, -7}, {7, -5}, {-7, -5}, {0, 8}};
const qreal kBend[] = {0.28, 0.20, 0.36, 0.14, 0.42, 0.24, 0.32};
constexpr int kSpreadCount = 7;
}

WorldMap::WorldMap(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    connect(this, &WorldMap::changed, this, [this] { update(); });
    connect(this, &QQuickItem::widthChanged, this, [this] { update(); });
    connect(this, &QQuickItem::heightChanged, this, [this] { update(); });
}

void WorldMap::setLinks(const QVariantList &links)
{
    if (links == m_links) return;
    m_links = links;
    emit changed();
}

void WorldMap::setHome(const QVariantMap &home)
{
    if (home == m_home) return;
    m_home = home;
    emit changed();
}

void WorldMap::setFocusKey(const QString &key)
{
    if (key == m_focus) return;
    m_focus = key;
    emit changed();
}

qreal WorldMap::scale() const
{
    return std::max<qreal>(0.01, std::min(width() / kViewWidth, height() / kViewHeight));
}

QPointF WorldMap::toItem(const QPointF &map) const
{
    const qreal s = scale();
    const qreal ox = (width() - kViewWidth * s) / 2, oy = (height() - kViewHeight * s) / 2 - kViewTop * s;
    return {ox + map.x() * s, oy + map.y() * s};
}

void WorldMap::drawDots(QPainter *p)
{
    const qreal dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    const QSize pixels(int(std::ceil(width() * dpr)), int(std::ceil(height() * dpr)));
    if (pixels.isEmpty()) return;
    if (m_dots.size() != pixels || m_dotsColor != m_dotColor) {
        m_dots = QImage(pixels, QImage::Format_ARGB32_Premultiplied);
        m_dots.setDevicePixelRatio(dpr);
        m_dots.fill(Qt::transparent);
        QPainter dp(&m_dots);
        dp.setRenderHint(QPainter::Antialiasing);
        dp.setPen(Qt::NoPen);
        dp.setBrush(m_dotColor);
        const qreal r = 1.8 * scale();   // the board's 3.6-unit round dots
        for (const QPointF &pt : dotPoints()) dp.drawEllipse(toItem(pt), r, r);
        m_dotsColor = m_dotColor;
    }
    p->drawImage(QPointF(0, 0), m_dots);
}

// A label with a thin halo of the map's colour, so lines under it don't cross the letters
void WorldMap::label(QPainter *p, const QRectF &r, const QString &text, const QFont &font)
{
    const QFontMetricsF fm(font);
    const QPointF baseline(r.left(), r.top() + (r.height() - fm.height()) / 2 + fm.ascent());
    if (m_haloColor.alpha() > 0) {
        QPainterPath path;
        path.addText(baseline, font, text);
        p->strokePath(path, QPen(m_haloColor, 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    }
    p->setFont(font);
    p->setPen(m_labelColor);
    p->drawText(baseline, text);
}

void WorldMap::paint(QPainter *p)
{
    p->setRenderHint(QPainter::Antialiasing);
    p->setRenderHint(QPainter::TextAntialiasing);
    drawDots(p);

    const qreal s = scale();
    const bool haveHome = m_home.value("known").toBool();
    const QPointF home = toItem(QPointF(m_home.value("x").toDouble(), m_home.value("y").toDouble()));

    struct Line
    {
        QPointF base, end;
        QColor color;
        bool dashed, dim;
        qreal bend;
        QString country;
        bool nearHome;   // this computer's own country: "This computer" says it
    };
    QList<Line> lines;
    QHash<QString, int> perCountry;
    for (const QVariant &v : std::as_const(m_links)) {
        const QVariantMap l = v.toMap();
        const QString cc = l.value("cc").toString();
        const int i = perCountry.value(cc, 0);
        perCountry.insert(cc, i + 1);
        QPointF base = toItem(QPointF(l.value("x").toDouble(), l.value("y").toDouble()));
        // A server in this computer's own country (the same spot): a short line out to it
        const bool nearHome = haveHome && QLineF(home, base).length() < 4 * s;
        if (nearHome) base = home + QPointF(-4, -9) * s;   // the board puts it just north-west, on the ring
        const QString state = l.value("state").toString();
        const QColor color = state == "blocked" ? m_blockedColor
                           : state == "waiting" ? m_waitColor
                           : (m_lineColor.alpha() > 0 ? m_lineColor : QColor(l.value("color").toString()));
        lines.append({base, base + kSpread[i % kSpreadCount] * s, color, state != "ok",
                      !m_focus.isEmpty() && l.value("key").toString() != m_focus, kBend[i % kSpreadCount],
                      l.value("country").toString(), nearHome});
    }
    // The chosen app's lines go on top
    std::stable_sort(lines.begin(), lines.end(), [](const Line &a, const Line &b) { return a.dim && !b.dim; });

    if (haveHome) {
        for (const Line &line : std::as_const(lines)) {
            const QPointF mid = (home + line.end) / 2;
            const qreal dist = QLineF(home, line.end).length();
            QPainterPath path(home);
            path.quadTo(QPointF(mid.x(), mid.y() - dist * line.bend), line.end);
            const qreal w = (line.dashed ? 1.8 : 2.0) * s;
            QPen pen(line.color, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
            if (line.dashed) pen.setDashPattern({5 / 1.8, 4 / 1.8});   // the board's "5 4", in widths
            p->setOpacity(line.dim ? 0.15 : 0.95);
            p->setPen(pen);
            p->setBrush(Qt::NoBrush);
            p->drawPath(path);
        }
    }
    for (const Line &line : std::as_const(lines)) {
        p->setOpacity(line.dim ? 0.25 : 1.0);
        p->setPen(QPen(m_pinRing, 1.5 * s));
        p->setBrush(line.color);
        p->drawEllipse(line.end, 4.5 * s, 4.5 * s);
    }
    if (haveHome) {
        p->setOpacity(0.5);
        p->setPen(QPen(m_homeColor, 1.5 * s));
        p->setBrush(Qt::NoBrush);
        p->drawEllipse(home, 9 * s, 9 * s);
        p->setOpacity(1);
        p->setPen(Qt::NoPen);
        p->setBrush(m_homeColor);
        p->drawEllipse(home, 5 * s, 5 * s);
    }

    // Labels: "This computer" where the board has it, then one per country
    // where it covers no other label or pin
    const QRectF bounds = boundingRect().adjusted(4, 2, -4, -2);
    QList<QRectF> taken;
    if (!m_keepClear.isEmpty()) taken.append(m_keepClear);
    const auto fits = [&](const QRectF &r) {
        if (!bounds.contains(r)) return false;
        return std::none_of(taken.cbegin(), taken.cend(), [&r](const QRectF &t) { return t.intersects(r); });
    };
    p->setOpacity(1);
    p->setPen(m_labelColor);
    if (haveHome && !m_homeLabel.isEmpty()) {
        QFont bold = m_font;
        bold.setWeight(QFont::DemiBold);
        const QFontMetricsF fm(bold);
        const QSizeF size(fm.horizontalAdvance(m_homeLabel) + 1, fm.height());
        const QList<QRectF> places{
            QRectF(QPointF(home.x() - 12 * s - size.width(), home.y() - 12 * s - size.height() / 2), size),   // the board's
            QRectF(QPointF(home.x() + 12 * s, home.y() - 12 * s - size.height() / 2), size),
            QRectF(QPointF(home.x() - 12 * s - size.width(), home.y() + 12 * s - size.height() / 2), size),
            QRectF(QPointF(home.x() + 12 * s, home.y() + 12 * s - size.height() / 2), size)};
        QRectF at = places.first();
        for (const QRectF &r : places)
            if (fits(r)) { at = r; break; }
        label(p, at, m_homeLabel, bold);
        taken.append(at);
        taken.append(QRectF(home - QPointF(9, 9) * s, QSizeF(18, 18) * s));
    }
    for (const Line &line : std::as_const(lines))
        taken.append(QRectF(line.end - QPointF(4.5, 4.5) * s, QSizeF(9, 9) * s));
    const QFontMetricsF fm(m_font);
    QStringList labelled;
    QList<Line> byApp = lines;   // the chosen app's countries first, then in the apps' order
    std::stable_sort(byApp.begin(), byApp.end(), [](const Line &a, const Line &b) { return !a.dim && b.dim; });
    for (const Line &line : std::as_const(byApp)) {
        if (line.country.isEmpty() || line.nearHome || labelled.contains(line.country)) continue;
        labelled.append(line.country);
        const QSizeF size(fm.horizontalAdvance(line.country) + 1, fm.height());
        const QPointF b = line.base;
        const auto leftAt = [&](qreal left, qreal cy) { return QRectF(QPointF(left, cy - size.height() / 2), size); };
        const auto rightAt = [&](qreal right, qreal cy) { return QRectF(QPointF(right - size.width(), cy - size.height() / 2), size); };
        const QList<QRectF> places{
            leftAt(b.x() + 8 * s, b.y() - 8 * s), leftAt(b.x() + 8 * s, b.y() + 9 * s),
            rightAt(b.x() - 8 * s, b.y() + 10 * s), rightAt(b.x() - 8 * s, b.y() - 8 * s),
            leftAt(b.x() + 13 * s, b.y()), rightAt(b.x() - 13 * s, b.y()),
            leftAt(b.x() - size.width() / 2, b.y() - 16 * s), leftAt(b.x() - size.width() / 2, b.y() + 16 * s)};
        for (const QRectF &r : places) {
            if (!fits(r)) continue;
            p->setOpacity(line.dim ? 0.25 : 1.0);
            label(p, r, line.country, m_font);
            taken.append(r);
            break;
        }
    }
    p->setOpacity(1);
}
