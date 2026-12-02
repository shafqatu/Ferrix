#include "thumbnails.h"

#include <QMutexLocker>
#include <QPainter>

namespace portal
{
namespace
{
// Twice the card's tile, so they stay sharp at scale 2
const QSize kThumb(480, 300);
}

ThumbnailProvider::ThumbnailProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage ThumbnailProvider::requestImage(const QString &id, QSize *size, const QSize &)
{
    // id: "<key>?<n>": the number only makes the card ask again when a picture arrives
    const QString key = id.section('?', 0, 0);
    QMutexLocker lock(&m_lock);
    const QImage image = m_images.value(key);
    if (size) *size = image.size();
    return image;
}

void ThumbnailProvider::set(const QString &key, const QImage &image)
{
    QMutexLocker lock(&m_lock);
    m_images.insert(key, image);
}

void ThumbnailProvider::clear()
{
    QMutexLocker lock(&m_lock);
    m_images.clear();
}

ThumbnailWorker::ThumbnailWorker(GrabberFactory factory, QList<Job> jobs, ThumbnailProvider *provider, QObject *parent)
    : QThread(parent), m_factory(std::move(factory)), m_jobs(std::move(jobs)), m_provider(provider)
{
}

void ThumbnailWorker::run()
{
    std::unique_ptr<Grabber> grabber = m_factory ? m_factory() : nullptr;
    if (!grabber || !grabber->available()) return;
    for (const Job &job : std::as_const(m_jobs)) {
        if (isInterruptionRequested()) return;
        const Grab g = grabber->grab(job.target, 0);
        if (!g.ok()) continue;   // the card shows the app's icon instead
        QImage small = g.image.scaled(kThumb, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        small.setDevicePixelRatio(1);
        m_provider->set(job.key, small);
        emit arrived(job.key);
    }
}

QImage drawnWindow(QSize size, bool sidebar, int lines, QColor accent)
{
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::white);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal bar = size.height() * 0.1;
    p.fillRect(QRectF(0, 0, size.width(), bar), QColor(0xF1, 0xF5, 0xF9));
    p.fillRect(QRectF(0, bar - 1, size.width(), 1), QColor(15, 23, 42, 20));
    const qreal side = sidebar ? size.width() * 0.28 : 0;
    if (sidebar) p.fillRect(QRectF(0, bar, side, size.height() - bar), QColor(0xF1, 0xF5, 0xF9));
    const qreal x = side + size.width() * 0.08;
    qreal y = bar + size.height() * 0.1;
    for (int i = 0; i < lines; ++i) {
        const qreal w = (size.width() - x - size.width() * 0.1) * (i == 0 ? 0.5 : 0.7 + 0.25 * ((i * 37) % 10) / 10.0);
        p.setBrush(i == 0 ? accent : QColor(15, 23, 42, 50));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(x, y, w, size.height() * 0.04), 3, 3);
        y += size.height() * 0.11;
    }
    return img;
}
}
