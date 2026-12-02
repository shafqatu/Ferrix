#include "pageprovider.h"
#include "doccore.h"

#include <poppler-qt6.h>

#include <QCache>
#include <QMutex>
#include <QRunnable>
#include <atomic>

namespace
{
// Rendered pages and tiles, by id; cost in kilobytes (about 200 MB in all).
QMutex s_cacheLock;
QCache<QString, QImage> s_cache(200 * 1024);

class PageResponse : public QQuickImageResponse, public QRunnable
{
  public:
    explicit PageResponse(const QString &id) : m_id(id) { setAutoDelete(false); }

    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }
    QString errorString() const override { return m_error; }
    void cancel() override { m_cancelled = true; }

    static bool shouldAbort(const QVariant &closure)
    {
        auto *self = static_cast<PageResponse *>(closure.value<void *>());
        return self && self->m_cancelled.load();
    }

    void run() override
    {
        render();
        emit finished();
    }

  private:
    void render()
    {
        if (m_cancelled) return;
        const QStringList parts = m_id.split('/');
        if (parts.size() < 4) { m_error = QStringLiteral("bad id"); return; }
        const int docId = parts[0].toInt();
        const int pageNo = parts[1].toInt();
        const double scale = qBound(0.01, parts[3].toInt() / 1000.0, 12.0);
        int x = -1, y = -1, w = -1, h = -1;
        if (parts.size() >= 8) { x = parts[4].toInt(); y = parts[5].toInt(); w = parts[6].toInt(); h = parts[7].toInt(); }

        std::shared_ptr<DocCore> core = cores::get(docId);
        if (!core) { m_error = QStringLiteral("closed"); return; }
        QMutexLocker lock(&core->mutex);
        if (m_cancelled || !core->doc || pageNo < 0 || pageNo >= core->doc->numPages()) return;
        std::unique_ptr<Poppler::Page> page = core->doc->page(pageNo);
        if (!page) return;
        const double dpi = 72.0 * scale;
        QImage image = page->renderToImage(dpi, dpi, x, y, w, h, Poppler::Page::Rotate0, nullptr, nullptr,
                                           &PageResponse::shouldAbort, QVariant::fromValue(static_cast<void *>(this)));
        lock.unlock();
        if (m_cancelled || image.isNull()) return;
        if (image.format() != QImage::Format_ARGB32_Premultiplied && image.format() != QImage::Format_RGB32)
            image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        m_image = image;
        QMutexLocker c(&s_cacheLock);
        s_cache.insert(m_id, new QImage(image), qMax<qsizetype>(1, image.sizeInBytes() / 1024));
    }

    QString m_id;
    QImage m_image;
    QString m_error;
    std::atomic<bool> m_cancelled{false};
};

// An answer from the cache, delivered on the next turn of the event loop.
class CachedResponse : public QQuickImageResponse
{
  public:
    explicit CachedResponse(const QImage &image) : m_image(image)
    {
        QMetaObject::invokeMethod(this, &QQuickImageResponse::finished, Qt::QueuedConnection);
    }
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }

  private:
    QImage m_image;
};
}

PageProvider::PageProvider()
{
    // Different documents render side by side; one document's pages take turns.
    m_pool.setMaxThreadCount(qBound(2, QThread::idealThreadCount() - 1, 4));
}

QQuickImageResponse *PageProvider::requestImageResponse(const QString &id, const QSize &)
{
    {
        QMutexLocker c(&s_cacheLock);
        if (QImage *hit = s_cache.object(id)) return new CachedResponse(*hit);
    }
    auto *response = new PageResponse(id);
    m_pool.start(response);
    // The response deletes itself once QML is done with it, which is after
    // run() returns: QML only lets go after `finished`.
    return response;
}

void PageProvider::forget(int docId)
{
    QMutexLocker c(&s_cacheLock);
    const QString prefix = QString::number(docId) + '/';
    const QList<QString> keys = s_cache.keys();
    for (const QString &k : keys)
        if (k.startsWith(prefix)) s_cache.remove(k);
}
