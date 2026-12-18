// SPDX-License-Identifier: GPL-3.0-or-later
#include "roundpicture.h"

#include <QBuffer>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QThreadPool>

namespace
{
// Small pictures only: these are thumbnails, never somebody's 100-megapixel file
constexpr int kMost = 1400;

QImage load(const QString &source)
{
    QImageReader reader;
    QByteArray bytes;
    QBuffer buffer(&bytes);
    if (source.startsWith(QLatin1String("data:"))) {
        bytes = QByteArray::fromBase64(QStringView(source).mid(source.indexOf(QLatin1Char(',')) + 1).toLatin1());
        buffer.open(QIODevice::ReadOnly);
        reader.setDevice(&buffer);
    } else {
        reader.setFileName(source.startsWith(QLatin1String("file://")) ? source.mid(7) : source);
    }
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (size.width() > kMost || size.height() > kMost) reader.setScaledSize(size.scaled(kMost, kMost, Qt::KeepAspectRatio));
    return reader.read();
}
}

RoundPicture::RoundPicture(QQuickItem *parent) : QQuickPaintedItem(parent) { setAntialiasing(true); }

void RoundPicture::setSource(const QString &s)
{
    if (s == m_source) return;
    m_source = s;
    const quint64 turn = ++m_turn;
    if (s.isEmpty()) {
        m_image = {};
        update();
        emit changed();
        return;
    }
    QThreadPool::globalInstance()->start([self = QPointer<RoundPicture>(this), s, turn] {
        const QImage image = load(s);
        QMetaObject::invokeMethod(qApp, [self, image, turn] {
            if (!self || turn != self->m_turn) return;
            self->m_image = image;
            self->update();
            emit self->changed();
        });
    });
    emit changed();
}

void RoundPicture::paint(QPainter *p)
{
    if (m_image.isNull() || width() < 1 || height() < 1) return;
    p->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QRectF box(0, 0, width(), height());
    const QSizeF image = m_image.size();
    QRectF from(QPointF(0, 0), image);
    if (m_whole) {
        const QSizeF s = image.scaled(box.size(), Qt::KeepAspectRatio);
        box = QRectF(QPointF((box.width() - s.width()) / 2, (box.height() - s.height()) / 2), s);
    } else {
        const QSizeF s = box.size().scaled(image, Qt::KeepAspectRatio);
        from = QRectF(QPointF((image.width() - s.width()) / 2, (image.height() - s.height()) / 2), s);
    }
    // Scaled down in one go, then painted with the corners round: a brush, as a clip has rough edges
    const qreal dpr = qMax<qreal>(1, p->device()->devicePixelRatioF() * p->worldTransform().m11());
    QImage fit = m_image.copy(from.toAlignedRect()).scaled((box.size() * dpr).toSize().expandedTo({1, 1}), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QBrush brush(fit);
    QTransform t;
    t.translate(box.x(), box.y());
    t.scale(box.width() / fit.width(), box.height() / fit.height());
    brush.setTransform(t);
    const qreal half = m_edge.alpha() ? 0.5 : 0;
    p->setPen(Qt::NoPen);
    p->setBrush(brush);
    p->drawRoundedRect(box, m_radius, m_radius);
    if (m_edge.alpha()) {
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(m_edge, 1));
        p->drawRoundedRect(box.adjusted(half, half, -half, -half), m_radius, m_radius);
    }
}
