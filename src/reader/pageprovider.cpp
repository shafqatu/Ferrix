#include "pageprovider.h"
#include "doccore.h"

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
    // key: the cache's name for it (the id, and "#n" for night colours)
    PageResponse(const QString &id, bool night) : m_id(id), m_key(night ? id + QStringLiteral("#n") : id), m_night(night) { setAutoDelete(false); }

    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }
    QString errorString() const override { return m_error; }
    void cancel() override { m_cancelled = true; }

    void run() override
    {
        render();
        emit finished();
    }

  private:
    // The document's safe reader draws it; what comes back is checked against
    // the size asked for (the reader is never trusted)
    void render()
    {
        if (m_cancelled) return;
        const QStringList parts = m_id.split('/');
        if (parts.size() < 4) { m_error = QStringLiteral("bad id"); return; }
        const int docId = parts[0].toInt();
        const int pageNo = parts[1].toInt();
        const double scale = qBound(0.01, parts[3].toInt() / 1000.0, 12.0);
        std::shared_ptr<DocCore> core = cores::get(docId);
        if (!core) { m_error = QStringLiteral("closed"); return; }
        const QSizeF pt = core->pageSize(pageNo);
        if (!(pt.width() > 0 && pt.height() > 0)) return;
        int x = 0, y = 0;
        int w = qMax(1, int(pt.width() * scale + 0.5)), h = qMax(1, int(pt.height() * scale + 0.5));
        if (parts.size() >= 8) { x = parts[4].toInt(); y = parts[5].toInt(); w = parts[6].toInt(); h = parts[7].toInt(); }
        // Pictures past the limits aren't asked for (a page of absurd size shows as paper)
        if (x < 0 || y < 0 || w < 1 || h < 1 || w > pdfrender::kMaxSide || h > pdfrender::kMaxSide || qint64(w) * h > pdfrender::kMaxPixels) {
            m_error = QStringLiteral("too big");
            return;
        }
        if (m_cancelled) return;
        const QCborMap args{{QLatin1String("page"), pageNo}, {QLatin1String("scale"), scale}, {QLatin1String("x"), x},
                            {QLatin1String("y"), y}, {QLatin1String("w"), w}, {QLatin1String("h"), h}};
        // A picture that isn't exactly the one asked for kills the reader; a reader
        // that dies puts its document in the error state
        QImage image;
        const pdfrender::Reply r = core->reader.render(args, w, h, false, &image, &m_cancelled);
        if (!r.ok || m_cancelled || image.isNull()) return;
        if (m_night) PageProvider::toNight(&image);
        m_image = image;
        QMutexLocker c(&s_cacheLock);
        s_cache.insert(m_key, new QImage(image), qMax<qsizetype>(1, image.sizeInBytes() / 1024));
    }

    QString m_id, m_key;
    bool m_night = false;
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

PageProvider::PageProvider(bool night) : m_night(night)
{
    // Different documents render side by side; one document's pages take turns.
    m_pool.setMaxThreadCount(qBound(2, QThread::idealThreadCount() - 1, 4));
}

QQuickImageResponse *PageProvider::requestImageResponse(const QString &id, const QSize &)
{
    {
        QMutexLocker c(&s_cacheLock);
        if (QImage *hit = s_cache.object(m_night ? id + QStringLiteral("#n") : id)) return new CachedResponse(*hit);
    }
    auto *response = new PageResponse(id, m_night);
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

// Night colours: each pixel's lightness turned round with its hue and
// saturation kept (white paper goes dark, black ink light, a red stamp stays
// red), then fitted between Night's paper (#17181C) and ink (#DAD6CD), the
// book reader's own Night, so a PDF and a book read alike in the dark.
void PageProvider::toNight(QImage *image)
{
    if (image->format() != QImage::Format_RGB32 && image->format() != QImage::Format_ARGB32) *image = image->convertToFormat(QImage::Format_RGB32);
    static const int lo[3] = {0x17, 0x18, 0x1C}, hi[3] = {0xDA, 0xD6, 0xCD};
    for (int y = 0; y < image->height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(image->scanLine(y));
        for (int x = 0; x < image->width(); ++x) {
            const QRgb p = line[x];
            const int r = qRed(p), g = qGreen(p), b = qBlue(p);
            const int d = 255 - qMax(r, qMax(g, b)) - qMin(r, qMin(g, b));
            const int c[3] = {r + d, g + d, b + d};
            int o[3];
            for (int k = 0; k < 3; ++k) o[k] = lo[k] + (qBound(0, c[k], 255) * (hi[k] - lo[k])) / 255;
            line[x] = qRgb(o[0], o[1], o[2]);
        }
    }
}
