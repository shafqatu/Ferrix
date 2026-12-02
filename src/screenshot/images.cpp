#include "images.h"

#include <QMutexLocker>

namespace
{
ShotImages *s_images = nullptr;
}

ShotImages::ShotImages() : QQuickImageProvider(QQuickImageProvider::Image)
{
    s_images = this;
    // Mono shades with a one-bit pattern (every other pixel black), like the design
    QImage checker(4, 4, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            checker.setPixel(x, y, ((x / 2 + y / 2) % 2) ? qRgba(0, 0, 0, 0) : qRgba(0, 0, 0, 90));
    m_images.insert(QStringLiteral("checker"), checker);
}

ShotImages *ShotImages::instance() { return s_images; }

void ShotImages::set(const QString &key, const QImage &image)
{
    QMutexLocker l(&m_lock);
    m_images.insert(key, image);
}

void ShotImages::remove(const QString &key)
{
    QMutexLocker l(&m_lock);
    m_images.remove(key);
}

void ShotImages::removePrefix(const QString &prefix)
{
    QMutexLocker l(&m_lock);
    for (auto it = m_images.begin(); it != m_images.end();)
        it = it.key().startsWith(prefix) ? m_images.erase(it) : std::next(it);
}

QImage ShotImages::get(const QString &key) const
{
    QMutexLocker l(&m_lock);
    return m_images.value(key);
}

QImage ShotImages::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const QString key = id.section(QLatin1Char('?'), 0, 0);
    QImage img = get(key);
    if (size) *size = img.size();
    if (!img.isNull() && requestedSize.isValid() && (requestedSize.width() < img.width() || requestedSize.height() < img.height()))
        img = img.scaled(requestedSize.width() > 0 ? requestedSize.width() : img.width(),
                         requestedSize.height() > 0 ? requestedSize.height() : img.height(),
                         Qt::KeepAspectRatio, Qt::SmoothTransformation);
    // QML sizes Images by their own width and height; the picture's scale would only confuse it
    img.setDevicePixelRatio(1);
    return img;
}
