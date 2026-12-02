#include "loupe.h"

#include "colours.h"
#include "images.h"

#include <QPainter>
#include <QPainterPath>

Loupe::Loupe(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
}

void Loupe::load()
{
    m_image = ShotImages::instance() ? ShotImages::instance()->get(m_source) : QImage();
    if (m_image.format() != QImage::Format_ARGB32_Premultiplied && !m_image.isNull())
        m_image = m_image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    emit sourceChanged();
    emit pixelChanged();
    update();
}

void Loupe::setSource(const QString &s)
{
    if (s == m_source) return;
    m_source = s;
    load();
}

void Loupe::setGeneration(int g)
{
    if (g == m_generation) return;
    m_generation = g;
    load();
}

void Loupe::setPixel(const QPoint &p)
{
    if (p == m_pixel) return;
    m_pixel = p;
    emit pixelChanged();
    update();
}

void Loupe::setCells(int c)
{
    c = qMax(3, c | 1);
    if (c == m_cells) return;
    m_cells = c;
    emit lookChanged();
    update();
}

void Loupe::setRing(const QColor &c) { if (c != m_ring) { m_ring = c; emit lookChanged(); update(); } }
void Loupe::setRound(bool r) { if (r != m_round) { m_round = r; emit lookChanged(); update(); } }
void Loupe::setDimRect(const QRect &r) { if (r != m_dimRect) { m_dimRect = r; emit lookChanged(); update(); } }
void Loupe::setDimColor(const QColor &c) { if (c != m_dimColor) { m_dimColor = c; emit lookChanged(); update(); } }

QColor Loupe::colour() const
{
    if (!m_image.rect().contains(m_pixel)) return QColor();
    // Screens are opaque; un-premultiply anyway, for pictures with see-through parts
    return QColor::fromRgba(qUnpremultiply(m_image.pixel(m_pixel)));
}

QString Loupe::hex() const
{
    const QColor c = colour();
    return c.isValid() ? colours::hex(c) : QString();
}

void Loupe::paint(QPainter *p)
{
    const qreal side = qMin(width(), height());
    if (side <= 0) return;
    const qreal cell = side / m_cells;
    if (m_round) {
        QPainterPath clip;
        clip.addEllipse(QRectF(0, 0, side, side));
        p->setClipPath(clip);
    }
    p->setRenderHint(QPainter::Antialiasing, false);
    const int half = m_cells / 2;
    for (int r = 0; r < m_cells; ++r) {
        for (int k = 0; k < m_cells; ++k) {
            const QPoint at(m_pixel.x() - half + k, m_pixel.y() - half + r);
            QColor c = m_image.rect().contains(at) ? QColor::fromRgba(qUnpremultiply(m_image.pixel(at))) : QColor(40, 40, 40);
            const QRectF box(k * cell, r * cell, cell + 0.5, cell + 0.5);
            p->fillRect(box, c);
            // Outside the selection the overlay is shaded; the magnifier shows it the same way
            if (m_dimRect.isValid() && !m_dimRect.contains(at)) p->fillRect(box, m_dimColor);
        }
    }
    // The centre pixel, ringed
    p->setRenderHint(QPainter::Antialiasing, true);
    QPen pen(m_ring, qMax(2.0, cell / 7));
    pen.setJoinStyle(Qt::MiterJoin);
    p->setPen(pen);
    p->setBrush(Qt::NoBrush);
    const qreal inset = pen.widthF() / 2;
    p->drawRect(QRectF(half * cell + inset, half * cell + inset, cell - 2 * inset, cell - 2 * inset));
}
