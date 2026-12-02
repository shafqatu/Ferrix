#pragma once
// The card's small pictures of each window and screen. A worker thread with
// its own capture client takes them one by one while the card is already up
// (each takes about a frame), and the card shows them as they arrive:
// image://portalthumb/<key>.
#include "grabber.h"

#include <QHash>
#include <QImage>
#include <QList>
#include <QMutex>
#include <QQuickImageProvider>
#include <QThread>

namespace portal
{
class ThumbnailProvider : public QQuickImageProvider
{
  public:
    ThumbnailProvider();
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
    void set(const QString &key, const QImage &image);
    void clear();

  private:
    QMutex m_lock;
    QHash<QString, QImage> m_images;
};

class ThumbnailWorker : public QThread
{
    Q_OBJECT

  public:
    struct Job { QString key; Target target; };
    ThumbnailWorker(GrabberFactory factory, QList<Job> jobs, ThumbnailProvider *provider, QObject *parent = nullptr);

  signals:
    void arrived(const QString &key);

  protected:
    void run() override;

  private:
    GrabberFactory m_factory;
    QList<Job> m_jobs;
    ThumbnailProvider *m_provider;
};

/** A drawn stand-in for a window (demo cards and snapshots): a page with a title bar and lines. */
QImage drawnWindow(QSize size, bool sidebar, int lines, QColor accent);
}
