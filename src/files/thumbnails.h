#pragma once
// image://thumb/<mtime ms>/<percent-encoded path>: a preview of a picture,
// or of a PDF's first page, made off the window's thread. Kept in memory
// while Files runs and in the freedesktop.org thumbnail cache
// (~/.cache/thumbnails/large and x-large, as other apps keep theirs), so a
// folder of photos is drawn once. The mtime in the id makes a changed file
// draw again.
#include <QQuickAsyncImageProvider>

/** The same preview, at most `edge` px, made now and kept nowhere (older versions of a file); off the window's thread. */
QImage drawPreview(const QString &path, int edge);

class ThumbnailProvider : public QQuickAsyncImageProvider
{
  public:
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;
};
