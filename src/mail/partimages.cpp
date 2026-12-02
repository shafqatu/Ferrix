#include "partimages.h"

#include <QImage>

PartImages::PartImages() : QQuickImageProvider(QQuickImageProvider::Image) {}

PartImages *PartImages::instance()
{
    // The engine owns the provider; this is the one Mail made.
    static PartImages *provider = new PartImages;
    return provider;
}

int PartImages::set(const QList<QByteArray> &images)
{
    QMutexLocker lock(&m_mutex);
    m_images = images;
    return ++m_serial;
}

QImage PartImages::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    QByteArray data;
    {
        QMutexLocker lock(&m_mutex);
        const QStringList parts = id.split('/');
        if (parts.size() == 2 && parts[0].toInt() == m_serial) data = m_images.value(parts[1].toInt());
    }
    QImage img = QImage::fromData(data);
    // Keep huge pictures from eating memory
    if (!img.isNull() && (img.width() > 4000 || img.height() > 4000)) img = img.scaled(4000, 4000, Qt::KeepAspectRatio);
    if (requestedSize.isValid() && !img.isNull()) img = img.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (size) *size = img.size();
    return img;
}
