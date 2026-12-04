#pragma once
// Small pictures from inside videos, made by a second, hidden mpv core that
// draws in memory at low resolution: the seek bar's preview, the episodes and
// chapters in Up next, and finding black bars to crop. One at a time, off the
// GUI thread. It opens local files only, with the same walls as the player
// (no network protocols, references not followed).
//
//   image://videothumb/<seconds>/<path, percent-encoded>[?w=<width>]
#include <QCache>
#include <QImage>
#include <QMutex>
#include <QQuickAsyncImageProvider>
#include <QRect>
#include <QThreadPool>

struct mpv_handle;
struct mpv_render_context;

namespace Video
{
class Thumbnailer
{
  public:
    static Thumbnailer *instance();
    ~Thumbnailer();

    // The frame nearest `seconds` (a keyframe), at most `width` wide; null if it can't
    QImage frame(const QString &path, double seconds, int width = 192);
    // How long the file plays; 0 if it can't tell
    double duration(const QString &path);
    // The picture without the black bars round it, in video pixels; empty when there are none
    QRect contentRect(const QString &path, double duration);

  private:
    Thumbnailer() = default;
    bool ensure();
    bool load(const QString &path);
    QMutex m_lock;
    mpv_handle *m_mpv = nullptr;
    mpv_render_context *m_ctx = nullptr;
    QString m_loaded;
    double m_duration = 0;
    QCache<QString, QImage> m_cache{400};
    QHash<QString, double> m_durations;
};

class ThumbProvider : public QQuickAsyncImageProvider
{
  public:
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

  private:
    QThreadPool m_pool;
};
}
