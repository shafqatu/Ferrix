#pragma once
// The pictures QML shows, kept in memory: "image://shot/<key>".
//   frozen/<output>   the screen as it was when the bar opened
//   thumb             the last picture taken (the thumbnail)
//   pin/<id>          a pinned picture
//   scroll            the scrolling capture so far (small)
//   checker           Mono's one-bit shade pattern
// QML adds "?<n>" to a URL to show a newer picture under the same key.
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>

class ShotImages : public QQuickImageProvider
{
  public:
    ShotImages();
    static ShotImages *instance();
    void set(const QString &key, const QImage &image);
    void remove(const QString &key);
    void removePrefix(const QString &prefix);
    QImage get(const QString &key) const;
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

  private:
    mutable QMutex m_lock;
    QHash<QString, QImage> m_images;
};
