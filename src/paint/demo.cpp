#include "demo.h"

#include <QCoreApplication>
#include <QPainter>
#include <QSvgRenderer>
#include <cmath>

namespace Paint
{
namespace
{
const QSize kSize(800, 500);

QString n(qreal v) { return QString::number(v, 'g', 6); }

QString circ(qreal cx, qreal cy, qreal r)
{
    return QStringLiteral("M%1 %2a%3 %3 0 1 0 %4 0a%3 %3 0 1 0 %5 0z").arg(n(cx - r), n(cy), n(r), n(2 * r), n(-2 * r));
}

QString tree(qreal x, qreal b, qreal h, qreal wd)
{
    return QStringLiteral("M%1 %2L%3 %4H%5Z M%1 %6L%7 %8H%9Z M%10 %11h6v8h-6z")
        .arg(n(x), n(b - h), n(x - wd), n(b - h * 0.38), n(x + wd), n(b - h * 0.7), n(x - wd * 1.35), n(b - 4), n(x + wd * 1.35))
        .arg(n(x - 3), n(b - 6));
}

struct Shape {
    QString d, fill = QStringLiteral("none"), stroke = QStringLiteral("none");
    qreal width = 0, opacity = 1;
    QString dash;
};

QImage drawLayer(const QList<Shape> &shapes)
{
    QString svg = QStringLiteral(
        "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 800 500' width='800' height='500'><defs>"
        "<linearGradient id='pSky' x1='0' y1='0' x2='0' y2='1'><stop offset='0' stop-color='#1E1B4B'/><stop offset='0.38' stop-color='#6D28D9'/>"
        "<stop offset='0.72' stop-color='#F472B6'/><stop offset='1' stop-color='#FDBA74'/></linearGradient>"
        "<linearGradient id='pLake' x1='0' y1='0' x2='0' y2='1'><stop offset='0' stop-color='#F9A8D4'/><stop offset='0.45' stop-color='#7C3AED'/>"
        "<stop offset='1' stop-color='#1E1B4B'/></linearGradient>"
        "<radialGradient id='pGlow' cx='0.5' cy='0.5' r='0.5'><stop offset='0' stop-color='#FDE68A' stop-opacity='0.95'/>"
        "<stop offset='1' stop-color='#FB923C' stop-opacity='0'/></radialGradient></defs>");
    for (const Shape &s : shapes) {
        svg += QStringLiteral("<path d='%1' fill='%2' stroke='%3' stroke-width='%4' stroke-linecap='round' stroke-linejoin='round' opacity='%5'%6/>")
                   .arg(s.d, s.fill, s.stroke, n(s.width), n(s.opacity),
                        s.dash.isEmpty() ? QString() : QStringLiteral(" stroke-dasharray='%1'").arg(s.dash));
    }
    svg += QStringLiteral("</svg>");
    QImage img(kSize, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QSvgRenderer r(svg.toUtf8());
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    r.render(&p, QRectF(QPointF(), QSizeF(kSize)));
    return img;
}

Shape fillShape(const QString &d, const QString &fill, qreal opacity = 1) { Shape s; s.d = d; s.fill = fill; s.opacity = opacity; return s; }
Shape strokeShape(const QString &d, const QString &stroke, qreal width, qreal opacity = 1, const QString &dash = QString())
{
    Shape s; s.d = d; s.stroke = stroke; s.width = width; s.opacity = opacity; s.dash = dash; return s;
}

QString tr(const char *text) { return QCoreApplication::translate("Paint::Demo", text); }
}

Picture eveningLake()
{
    const QString night = QStringLiteral("#1E1033");
    const QList<QPointF> ridge{{0, 300}, {90, 232}, {160, 268}, {250, 190}, {340, 258}, {420, 212}, {520, 282}, {610, 222}, {700, 268}, {800, 228}};
    QString ridgePath = QStringLiteral("M");
    for (int i = 0; i < ridge.size(); ++i) ridgePath += (i ? QStringLiteral("L") : QString()) + n(ridge[i].x()) + QLatin1Char(' ') + n(ridge[i].y());
    ridgePath += QStringLiteral("V340H0Z");

    auto layer = [](const QString &name, const QList<Shape> &shapes, Blend blend = Blend::Normal, qreal opacity = 1) {
        Layer l;
        l.name = name;
        l.image = drawLayer(shapes);
        l.blend = blend;
        l.opacity = opacity;
        return l;
    };
    Layer sky = layer(tr("Sky and lake"), {fillShape(QStringLiteral("M0 0H800V340H0Z"), QStringLiteral("url(#pSky)")),
                                           fillShape(circ(560, 262, 40), QStringLiteral("#FDE68A")),
                                           fillShape(QStringLiteral("M0 330H800V500H0Z"), QStringLiteral("url(#pLake)"))});
    sky.locked = true;
    const Layer hills = layer(tr("Hills"), {fillShape(ridgePath, QStringLiteral("#5B21B6"), 0.9),
                                            fillShape(QStringLiteral("M0 336C120 300 220 312 320 326S540 304 640 322S760 306 800 314V352H0Z"), QStringLiteral("#3B0764")),
                                            strokeShape(QStringLiteral("M520 362h80 M532 378h56 M544 394h32 M552 410h16"), QStringLiteral("#FDE68A"), 6, 0.7)});
    const Layer glow = layer(tr("Glow"), {fillShape(circ(560, 262, 120), QStringLiteral("url(#pGlow)"))}, Blend::Screen, 0.7);
    const Layer trees = layer(tr("Boat and trees"),
                              {fillShape(QStringList{tree(60, 344, 124, 22), tree(104, 348, 92, 18), tree(140, 346, 70, 14), tree(718, 342, 112, 20), tree(758, 348, 80, 16)}.join(QLatin1Char(' ')), night),
                               fillShape(QStringLiteral("M290 424h84l-14 16h-56z"), night), strokeShape(QStringLiteral("M330 424V370"), night, 4),
                               fillShape(QStringLiteral("M334 374L368 418H334Z"), QStringLiteral("#F8FAFC"))});
    const Layer clouds = layer(tr("Clouds"), {strokeShape(QStringLiteral("M90 120C160 100 230 128 300 108"), QStringLiteral("#FBCFE8"), 16, 0.8),
                                              strokeShape(QStringLiteral("M120 150C190 140 250 156 330 140"), QStringLiteral("#F9A8D4"), 10, 0.6),
                                              strokeShape(QStringLiteral("M440 92C500 78 560 98 624 84"), QStringLiteral("#FBCFE8"), 16, 0.85)});
    Layer sketch = layer(tr("Sketch"), {strokeShape(QStringLiteral("M40 300L120 220L200 290 M250 300L330 210L410 280 M520 300a40 40 0 1 1 80 0 M290 420h80"),
                                                    QStringLiteral("#334155"), 3, 1, QStringLiteral("8 6"))},
                         Blend::Multiply, 0.4);
    sketch.visible = false;

    Picture pic;
    pic.size = kSize;
    pic.layers = {sky, hills, glow, trees, clouds, sketch};
    pic.current = 4;   // Clouds
    return pic;
}

QList<QPointF> wobblyCircle(QPointF centre, qreal radius)
{
    // As drawn on the board: a little over one turn, its radius wandering
    QList<QPointF> pts;
    const int steps = 96;
    for (int i = 0; i <= steps; ++i) {
        const qreal t = qreal(i) / steps * 24;
        const qreal a = t / 24 * M_PI * 2.08 - 1.4;
        const qreal r = radius + std::sin(t * 2.1) * 4 + std::cos(t * 1.3) * 3;
        pts << QPointF(centre.x() + std::cos(a) * r, centre.y() + std::sin(a) * r * 0.92);
    }
    return pts;
}
}
