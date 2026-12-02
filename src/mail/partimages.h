#pragma once
// Pictures inside the open message (cid: and data: images), served to the
// reader as image://mailpart/<serial>/<index> from memory: decrypted mail
// never lands on disk just to be shown.
#include <QByteArray>
#include <QList>
#include <QMutex>
#include <QQuickImageProvider>

class PartImages : public QQuickImageProvider
{
  public:
    PartImages();
    static PartImages *instance();
    /** Replace the pictures; returns the serial their URLs use. */
    int set(const QList<QByteArray> &images);
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

  private:
    QMutex m_mutex;
    QList<QByteArray> m_images;
    int m_serial = 0;
};
