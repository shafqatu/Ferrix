#pragma once
// Pages as pictures for QML, drawn by the document's safe reader
// (doccore.h) for worker threads:
//   image://page/<doc>/<page>/<revision>/<scale×1000>[/<x>/<y>/<w>/<h>]
// scale is pixels per PDF point; the optional rectangle is a tile of the
// page at that scale, so a zoomed-in page only renders what is on screen.
// Finished pictures stay in a cache, so scrolling back costs nothing.
#include <QQuickAsyncImageProvider>
#include <QThreadPool>

class PageProvider : public QQuickAsyncImageProvider
{
  public:
    PageProvider();
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;
    /** Forget cached pictures of a document (closed, or its pages changed). */
    static void forget(int docId);

  private:
    QThreadPool m_pool;
};
