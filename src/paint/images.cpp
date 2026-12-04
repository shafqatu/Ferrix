#include "images.h"

#include "app.h"
#include "brush.h"
#include "ora.h"
#include "pixels.h"

#include <QFile>
#include <QImageReader>
#include <QPainter>
#include <QSvgRenderer>
#include <QUrl>
#include <QtCore/private/qzipreader_p.h>
#include <algorithm>

namespace Paint
{
namespace
{
QSize orDefault(const QSize &requested, QSize fallback)
{
    return requested.width() > 0 && requested.height() > 0 ? requested : fallback;
}

// The part of the picture the filter tiles show: around the selection (or the
// whole picture), in the tiles' shape
QRect tileRegion(Document *d, qreal aspect)
{
    const QSize s = d->size();
    QRectF r = QRectF(d->workRect());
    if (r.isEmpty()) r = QRectF(QPointF(), QSizeF(s));
    if (r.width() / r.height() < aspect) r.setWidth(r.height() * aspect);
    else r.setHeight(r.width() / aspect);
    r.moveCenter(QRectF(d->workRect()).center());
    // A small selection gets some of what's around it
    if (r.width() < s.width() * 0.3) {
        const QPointF c = r.center();
        r.setSize(QSizeF(s.width() * 0.3, s.width() * 0.3 / aspect));
        r.moveCenter(c);
    }
    if (r.width() > s.width()) { r.setWidth(s.width()); r.moveLeft(0); }
    if (r.height() > s.height()) { r.setHeight(s.height()); r.moveTop(0); }
    if (r.left() < 0) r.moveLeft(0);
    if (r.top() < 0) r.moveTop(0);
    if (r.right() > s.width()) r.moveRight(s.width());
    if (r.bottom() > s.height()) r.moveBottom(s.height());
    return r.toAlignedRect() & QRect(QPoint(), s);
}
}

Images::Images() : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage Images::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const QStringList parts = id.split(QLatin1Char('/'));
    QImage img;
    if (parts.value(0) == QLatin1String("brush") && parts.size() >= 3) {
        img = brushTile(brushPreset(parts[1]), orDefault(requestedSize, QSize(176, 80)), QColor(QLatin1Char('#') + parts[2]));
    } else if (parts.value(0) == QLatin1String("blend") && parts.size() >= 2) {
        img = blendTile(parts[1], orDefault(requestedSize, QSize(116, 80)), parts.value(2) != QLatin1String("square"));
    } else if (parts.value(0) == QLatin1String("layer") && parts.size() >= 2) {
        img = layerThumb(parts[1].toUInt(), orDefault(requestedSize, QSize(92, 58)));
    } else if (parts.value(0) == QLatin1String("filter") && parts.size() >= 2) {
        img = filterTile(parts[1], orDefault(requestedSize, QSize(192, 120)));
    } else if (parts.value(0) == QLatin1String("icon") && parts.size() >= 2) {
        const QSize s = orDefault(requestedSize, QSize(72, 72));
        QSvgRenderer r(QStringLiteral(":/paint/icons/%1.svg").arg(parts[1]));
        img = QImage(s, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        if (r.isValid()) {
            QPainter p(&img);
            p.setRenderHint(QPainter::Antialiasing);
            r.render(&p, QRectF(QPointF(), QSizeF(s)));
        }
    }
    if (img.isNull()) {
        img = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
    }
    if (size) *size = img.size();
    return img;
}

QImage blendTile(const QString &mode, QSize size, bool rounded)
{
    // The design's little picture: a dusk sky over dark water, and a sun laid on in the mode
    const qreal sx = size.width() / 58.0, sy = size.height() / 40.0;
    QImage below(size, QImage::Format_ARGB32_Premultiplied);
    {
        QPainter p(&below);
        QLinearGradient g(0, 0, 0, size.height());
        g.setColorAt(0, QColor("#6D28D9"));
        g.setColorAt(0.60, QColor("#F472B6"));
        g.setColorAt(0.61, QColor("#1E1B4B"));
        g.setColorAt(1, QColor("#3B0764"));
        p.fillRect(below.rect(), g);
    }
    QImage sun(size, QImage::Format_ARGB32_Premultiplied);
    sun.fill(Qt::transparent);
    {
        QPainter p(&sun);
        p.setRenderHint(QPainter::Antialiasing);
        const QPointF c(29 * sx, 21 * sy);
        QRadialGradient g(c, 24 * sx);
        g.setColorAt(0, QColor("#FDE68A"));
        g.setColorAt(0.7, QColor("#FB923C"));
        g.setColorAt(1, QColor("#FB923C"));
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawEllipse(c, 17 * sx, 17 * sy);
    }
    blendLayer(below, sun, below.rect(), blendFromId(mode), 1.f);
    // Rounded corners, as the tile's picture
    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(out.rect()), rounded ? 4 * sx : 0, rounded ? 4 * sy : 0);
    p.setClipPath(clip);
    p.drawImage(0, 0, below);
    return out;
}

QImage layerThumb(quint32 id, QSize size)
{
    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    paintChecker(out, std::max(2, size.height() / 10));
    Document *d = PaintApp::instance()->document();
    const Layer *l = d->layerById(id);
    if (!l) return out;
    QPainter p(&out);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const QSizeF fitted = QSizeF(l->image.size()).scaled(QSizeF(size), Qt::KeepAspectRatio);
    const QRectF target(QPointF((size.width() - fitted.width()) / 2, (size.height() - fitted.height()) / 2), fitted);
    p.drawImage(target, l->image.scaled(fitted.toSize() * 2, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    return out;
}

QImage filterTile(const QString &kind, QSize size)
{
    Document *d = PaintApp::instance()->document();
    const QVariantMap s = PaintApp::instance()->settings();
    const QRect region = tileRegion(d, qreal(size.width()) / size.height());
    if (region.isEmpty()) return {};
    const QImage &picture = d->compositeBefore();
    QImage part = picture.copy(region);
    const Filter f = filterFromId(kind);
    const int strength = s.value(QStringLiteral("filter.") + kind).toInt();
    // Blur and pixelate act on the picture as it is; sharpen and grain on the
    // tile, where their fine detail can still be seen
    if (f == Filter::Blur || f == Filter::Pixelate) part = filtered(part, f, std::max(1, strength), part.rect());
    QImage tile = part.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (f == Filter::Sharpen) tile = filtered(tile, f, std::max(1, strength), tile.rect());
    if (f == Filter::Grain) tile = filtered(tile, f, std::max(10, strength), tile.rect());
    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    paintChecker(out, 6);
    QPainter p(&out);
    p.drawImage(0, 0, tile);
    return out;
}

FileThumbs::FileThumbs() : QQuickImageProvider(QQuickImageProvider::Image, QQmlImageProviderBase::ForceAsynchronousImageLoading) {}

QImage FileThumbs::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const QString path = QUrl::fromPercentEncoding(id.toUtf8());
    const QSize want = orDefault(requestedSize, QSize(240, 180));
    QImage img;
    if (fileKindOf(path) == QLatin1String("ora")) {
        QZipReader zip(path);
        img.loadFromData(zip.fileData(QStringLiteral("Thumbnails/thumbnail.png")));
        if (img.isNull()) img.loadFromData(zip.fileData(QStringLiteral("mergedimage.png")));
    } else {
        QImageReader r(path);
        r.setAutoTransform(true);
        const QSize s = r.size();
        if (s.isValid()) r.setScaledSize(s.scaled(want, Qt::KeepAspectRatio));
        img = r.read();
    }
    if (!img.isNull() && (img.width() > want.width() || img.height() > want.height()))
        img = img.scaled(want, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (img.isNull()) {
        img = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
    }
    if (size) *size = img.size();
    return img;
}
}
