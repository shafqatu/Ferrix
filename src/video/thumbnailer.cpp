#include "thumbnailer.h"

#include <mpv/client.h>
#include <mpv/render.h>

#include <QElapsedTimer>
#include <QFileInfo>
#include <QUrl>
#include <clocale>
#include <cmath>

namespace Video
{
Thumbnailer *Thumbnailer::instance()
{
    static Thumbnailer *one = new Thumbnailer;
    return one;
}

Thumbnailer::~Thumbnailer()
{
    if (m_ctx) mpv_render_context_free(m_ctx);
    if (m_mpv) mpv_terminate_destroy(m_mpv);
}

bool Thumbnailer::ensure()
{
    if (m_mpv) return m_ctx != nullptr;
    std::setlocale(LC_NUMERIC, "C");
    m_mpv = mpv_create();
    if (!m_mpv) return false;
    const char *opts[][2] = {
        {"vo", "libmpv"}, {"ao", "null"}, {"aid", "no"}, {"sid", "no"}, {"hwdec", "no"}, {"pause", "yes"}, {"idle", "yes"},
        {"keep-open", "always"}, {"hr-seek", "no"}, {"config", "no"}, {"terminal", "no"}, {"ytdl", "no"}, {"osd-level", "0"},
        {"sub-auto", "no"}, {"audio-file-auto", "no"}, {"load-unsafe-playlists", "no"}, {"access-references", "no"},
        {"demuxer-lavf-o", "protocol_whitelist=[file,crypto,data]"}, {"stream-lavf-o", "protocol_whitelist=[file,crypto,data]"},
        {"vd-lavc-skiploopfilter", "all"}, {"vd-lavc-fast", "yes"}, {"vd-lavc-threads", "2"}, {"cache", "no"},
        {"demuxer-readahead-secs", "0"}, {"sws-scaler", "fast-bilinear"}};
    for (const auto &o : opts) mpv_set_option_string(m_mpv, o[0], o[1]);
    if (mpv_initialize(m_mpv) < 0) return false;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_SW)},
        {MPV_RENDER_PARAM_INVALID, nullptr}};
    if (mpv_render_context_create(&m_ctx, m_mpv, params) < 0) m_ctx = nullptr;
    return m_ctx != nullptr;
}

bool Thumbnailer::load(const QString &path)
{
    if (path == m_loaded) return true;
    m_loaded.clear();
    const QByteArray p = path.toUtf8();
    const char *cmd[] = {"loadfile", p.constData(), "replace", nullptr};
    if (mpv_command(m_mpv, cmd) < 0) return false;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 6000) {
        mpv_event *e = mpv_wait_event(m_mpv, 0.1);
        if (e->event_id == MPV_EVENT_FILE_LOADED) {
            double d = 0;
            mpv_get_property(m_mpv, "duration", MPV_FORMAT_DOUBLE, &d);
            m_duration = d;
            m_durations.insert(path, d);
            m_loaded = path;
            return true;
        }
        if (e->event_id == MPV_EVENT_END_FILE && static_cast<mpv_event_end_file *>(e->data)->reason == MPV_END_FILE_REASON_ERROR)
            return false;
    }
    return false;
}

QImage Thumbnailer::frame(const QString &path, double seconds, int width)
{
    QMutexLocker lock(&m_lock);
    const QString key = QStringLiteral("%1|%2|%3").arg(path).arg(qRound(seconds * 4)).arg(width);
    if (QImage *hit = m_cache.object(key)) return *hit;
    if (!QFileInfo(path).isFile() || !ensure() || !load(path)) return {};
    const QByteArray at = QByteArray::number(std::max(0.0, std::min(seconds, m_duration > 1 ? m_duration - 0.5 : seconds)), 'f', 3);
    const char *seek[] = {"seek", at.constData(), "absolute+keyframes", nullptr};
    mpv_command(m_mpv, seek);
    QElapsedTimer timer;
    timer.start();
    bool restarted = false;
    while (timer.elapsed() < 3000 && !restarted) {
        mpv_event *e = mpv_wait_event(m_mpv, 0.05);
        if (e->event_id == MPV_EVENT_PLAYBACK_RESTART) restarted = true;
        if (e->event_id == MPV_EVENT_END_FILE) { m_loaded.clear(); return {}; }
    }
    // The new frame reaches the drawing side a moment later
    timer.restart();
    while (timer.elapsed() < 1200) {
        if (mpv_render_context_update(m_ctx) & MPV_RENDER_UPDATE_FRAME) break;
        mpv_wait_event(m_mpv, 0.01);
    }
    mpv_node node;
    int dw = 0, dh = 0;
    if (mpv_get_property(m_mpv, "video-params", MPV_FORMAT_NODE, &node) >= 0) {
        if (node.format == MPV_FORMAT_NODE_MAP)
            for (int i = 0; i < node.u.list->num; ++i) {
                const QByteArray k(node.u.list->keys[i]);
                if (k == "dw") dw = int(node.u.list->values[i].u.int64);
                if (k == "dh") dh = int(node.u.list->values[i].u.int64);
            }
        mpv_free_node_contents(&node);
    }
    if (dw <= 0 || dh <= 0) return {};
    const int w = std::max(16, width);
    const int h = std::max(2, int(std::lround(double(w) * dh / dw)));
    QImage image(w, h, QImage::Format_RGB32);
    int size[2] = {w, h};
    size_t stride = size_t(image.bytesPerLine());
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_SW_SIZE, size},
        {MPV_RENDER_PARAM_SW_FORMAT, const_cast<char *>("bgr0")},
        {MPV_RENDER_PARAM_SW_STRIDE, &stride},
        {MPV_RENDER_PARAM_SW_POINTER, image.bits()},
        {MPV_RENDER_PARAM_INVALID, nullptr}};
    if (mpv_render_context_render(m_ctx, params) < 0) return {};
    for (int y = 0; y < image.height(); ++y) {
        auto *line = reinterpret_cast<quint32 *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) line[x] |= 0xff000000u;
    }
    m_cache.insert(key, new QImage(image));
    return image;
}

double Thumbnailer::duration(const QString &path)
{
    QMutexLocker lock(&m_lock);
    if (m_durations.contains(path)) return m_durations.value(path);
    if (!QFileInfo(path).isFile() || !ensure() || !load(path)) return 0;
    return m_duration;
}

QRect Thumbnailer::contentRect(const QString &path, double duration)
{
    // Rows and columns that are black in all three frames are bars
    int top = 1 << 30, bottom = 1 << 30, left = 1 << 30, right = 1 << 30;
    int imgW = 0, imgH = 0;
    for (const double f : {0.25, 0.5, 0.75}) {
        const QImage img = frame(path, duration * f, 320);
        if (img.isNull()) return {};
        imgW = img.width();
        imgH = img.height();
        auto darkRow = [&img](int y) {
            int dark = 0;
            const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
            for (int x = 0; x < img.width(); ++x) if (qGray(line[x]) < 22) ++dark;
            return dark > img.width() * 0.97;
        };
        auto darkCol = [&img](int x) {
            int dark = 0;
            for (int y = 0; y < img.height(); ++y) if (qGray(img.pixel(x, y)) < 22) ++dark;
            return dark > img.height() * 0.97;
        };
        int t = 0; while (t < imgH / 3 && darkRow(t)) ++t;
        int b = 0; while (b < imgH / 3 && darkRow(imgH - 1 - b)) ++b;
        int l = 0; while (l < imgW / 3 && darkCol(l)) ++l;
        int r = 0; while (r < imgW / 3 && darkCol(imgW - 1 - r)) ++r;
        top = std::min(top, t); bottom = std::min(bottom, b); left = std::min(left, l); right = std::min(right, r);
    }
    if (imgW == 0 || (top + bottom < imgH * 0.03 && left + right < imgW * 0.03)) return {};
    // In the video's own pixels
    int vw = 0, vh = 0;
    {
        QMutexLocker lock(&m_lock);
        int64_t w = 0, h = 0;
        mpv_get_property(m_mpv, "video-params/w", MPV_FORMAT_INT64, &w);
        mpv_get_property(m_mpv, "video-params/h", MPV_FORMAT_INT64, &h);
        vw = int(w); vh = int(h);
    }
    if (vw <= 0 || vh <= 0) return {};
    const double sx = double(vw) / imgW, sy = double(vh) / imgH;
    // A pixel more of margin each side, rounded to even numbers (video likes those)
    auto even = [](double v) { return int(std::floor(v / 2)) * 2; };
    const int x = even((left + 1) * sx), y = even((top + 1) * sy);
    const int w = even(vw - x - (right + 1) * sx), h = even(vh - y - (bottom + 1) * sy);
    if (w < vw / 3 || h < vh / 3) return {};
    return QRect(x, y, w, h);
}

// ---- for QML -------------------------------------------------------------------------------------

namespace
{
class ThumbResponse : public QQuickImageResponse, public QRunnable
{
  public:
    ThumbResponse(const QString &id, const QSize &requested) : m_id(id), m_requested(requested) { setAutoDelete(false); }
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }
    void run() override
    {
        // <seconds>/<path>[?w=<width>]
        QString id = m_id;
        int width = m_requested.width() > 0 ? m_requested.width() : 192;
        const int q = id.lastIndexOf(QLatin1String("?w="));
        if (q > 0) { width = id.mid(q + 3).toInt(); id = id.left(q); }
        const int slash = id.indexOf(QLatin1Char('/'));
        if (slash > 0) {
            const double at = id.left(slash).toDouble();
            QString path = QUrl::fromPercentEncoding(id.mid(slash + 1).toUtf8());
            if (path.startsWith(QLatin1String("file:"))) path = QUrl(path).toLocalFile();
            m_image = Thumbnailer::instance()->frame(path, at, std::clamp(width, 32, 640));
        }
        emit finished();
    }

  private:
    QString m_id;
    QSize m_requested;
    QImage m_image;
};
}

QQuickImageResponse *ThumbProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    m_pool.setMaxThreadCount(1);
    auto *response = new ThumbResponse(id, requestedSize);
    m_pool.start(response);
    return response;
}
}
