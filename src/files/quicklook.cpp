#include "quicklook.h"
#include "fileops.h"
#include "folder.h"
#include "archives.h"

#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QImage>
#include <QImageReader>
#include <QLocale>
#include <QMimeDatabase>
#include <QStringDecoder>
#include <QUrl>
#include <QtConcurrent>
#include <memory>
#ifdef FERRIX_HAVE_POPPLER
#include <poppler-qt6.h>
#endif

namespace
{
constexpr qint64 kTextLimit = 192 * 1024;   // the start of a long text file

#ifdef FERRIX_HAVE_POPPLER
std::unique_ptr<Poppler::Document> openPdf(const QString &path)
{
    static const bool quiet = [] { Poppler::setDebugErrorFunction([](const QString &, const QVariant &) {}, QVariant()); return true; }();
    Q_UNUSED(quiet);
    std::unique_ptr<Poppler::Document> doc = Poppler::Document::load(path);
    if (!doc || doc->isLocked()) return {};
    doc->setRenderHint(Poppler::Document::Antialiasing);
    doc->setRenderHint(Poppler::Document::TextAntialiasing);
    return doc;
}
#endif

QImage renderPage(const QString &path, int number, int width)
{
#ifdef FERRIX_HAVE_POPPLER
    std::unique_ptr<Poppler::Document> doc = openPdf(path);
    if (!doc || number < 0 || number >= doc->numPages()) return {};
    std::unique_ptr<Poppler::Page> page = doc->page(number);
    if (!page) return {};
    const QSizeF points = page->pageSizeF();
    if (points.isEmpty()) return {};
    const double dpi = std::min(300.0, 72.0 * width / points.width());
    return page->renderToImage(dpi, dpi);
#else
    Q_UNUSED(path) Q_UNUSED(number) Q_UNUSED(width)
    return {};
#endif
}

class PageResponse : public QQuickImageResponse
{
  public:
    PageResponse(const QString &path, int page, int width)
    {
        connect(&m_watch, &QFutureWatcher<QImage>::finished, this, [this] {
            m_image = m_watch.result();
            emit finished();
        });
        m_watch.setFuture(QtConcurrent::run([path, page, width] { return renderPage(path, page, width); }));
    }
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }

  private:
    QFutureWatcher<QImage> m_watch;
    QImage m_image;
};

/** Mostly letters, no NULs: shown as text */
bool looksLikeText(const QByteArray &head)
{
    if (head.isEmpty()) return true;
    if (head.contains('\0')) return false;
    int odd = 0;
    for (const char c : head) {
        const uchar u = uchar(c);
        if (u < 0x20 && c != '\n' && c != '\r' && c != '\t' && c != '\f') ++odd;
    }
    return odd * 50 < head.size();
}
}

QQuickImageResponse *PageProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    const int slash = id.indexOf('/');
    const int page = id.left(slash).toInt();
    const QString path = QUrl::fromPercentEncoding(id.mid(slash + 1).toUtf8());
    const int width = requestedSize.width() > 0 ? std::min(requestedSize.width(), 2400) : 1200;
    return new PageResponse(path, page, width);
}

QVariantMap FileOps::peek(const QString &path) const
{
    const QFileInfo info(path);
    QVariantMap out{{"path", path}, {"name", info.fileName()}, {"exists", info.exists()}};
    if (!info.exists()) return out;
    static QMimeDatabase mimes;
    const QMimeType mime = mimes.mimeTypeForFile(info);   // by what's inside, not the name alone
    const QString name = mime.name();
    QString kind = "other";
    if (info.isDir()) kind = "folder";
    else if (name.startsWith("image/") && QImageReader::supportedMimeTypes().contains(name.toUtf8())) kind = "image";
    else if (name == QLatin1String("application/pdf")) kind = "pdf";
    else if (name.startsWith("video/")) kind = "video";
    else if (name.startsWith("audio/")) kind = "audio";
    out.insert("mime", mime.comment());
    out.insert("modified", QLocale().toString(info.lastModified(), QLocale::ShortFormat));
    out.insert("sizeText", info.isDir() ? QString() : FolderModel::sizeText(info.size()));

    if (kind == "other" && archives::isArchive(path)) {
        kind = "archive";
        out.insert("archive", archives::list(path, 400));
    }
    if (kind == "pdf") {
#ifdef FERRIX_HAVE_POPPLER
        std::unique_ptr<Poppler::Document> doc = openPdf(path);
        out.insert("pages", doc ? doc->numPages() : 0);
        if (!doc) kind = "other";
#else
        kind = "other";
#endif
    }
    // Text: anything that reads as text (a script is shown, never run)
    if (kind == "other" && !info.isDir() && info.isReadable() && info.size() < 64LL * 1024 * 1024) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) {
            const QByteArray head = f.read(kTextLimit);
            if (mime.inherits("text/plain") || looksLikeText(head.left(8192))) {
                kind = "text";
                QStringDecoder utf8(QStringDecoder::Utf8);
                out.insert("text", QString(utf8(head)));
                out.insert("cut", info.size() > kTextLimit);
            }
        }
    }
    out.insert("kind", kind);
    return out;
}
