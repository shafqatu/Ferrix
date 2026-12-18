// SPDX-License-Identifier: GPL-3.0-or-later
#include "vp8out.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <poll.h>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

#include <vpx/vp8cx.h>
#include <vpx/vpx_encoder.h>

namespace
{
using clock_t_ = std::chrono::steady_clock;

// BT.601, limited range, as VP8 has it; the colours of four pixels are one
void toI420(const QImage &p, vpx_image_t *o)
{
    const int w = int(o->d_w), h = int(o->d_h);
    for (int y = 0; y < h; y += 2) {
        const uchar *a = p.constScanLine(y), *b = p.constScanLine(std::min(y + 1, h - 1));
        uchar *ya = o->planes[0] + y * o->stride[0], *yb = ya + o->stride[0];
        uchar *u = o->planes[1] + (y / 2) * o->stride[1], *v = o->planes[2] + (y / 2) * o->stride[2];
        for (int x = 0; x < w; x += 2, a += 8, b += 8) {
            const auto luma = [](const uchar *q) { return uchar(((66 * q[2] + 129 * q[1] + 25 * q[0] + 128) >> 8) + 16); };
            ya[x] = luma(a);
            ya[x + 1] = luma(a + 4);
            yb[x] = luma(b);
            yb[x + 1] = luma(b + 4);
            const int B = (a[0] + a[4] + b[0] + b[4] + 2) >> 2, G = (a[1] + a[5] + b[1] + b[5] + 2) >> 2, R = (a[2] + a[6] + b[2] + b[6] + 2) >> 2;
            u[x / 2] = uchar(((-38 * R - 74 * G + 112 * B + 128) >> 8) + 128);
            v[x / 2] = uchar(((112 * R - 94 * G - 18 * B + 128) >> 8) + 128);
        }
    }
}

bool writeAll(const void *from, size_t n)
{
    const auto *p = static_cast<const uchar *>(from);
    while (n) {
        const ssize_t r = ::write(1, p, n);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return false;
        p += r;
        n -= size_t(r);
    }
    return true;
}

struct Encoder {
    vpx_codec_ctx_t codec{};
    vpx_codec_enc_cfg_t cfg{};
    vpx_image_t *image = nullptr;
    QSize size;

    ~Encoder() { drop(); }
    void drop()
    {
        if (image) {
            vpx_codec_destroy(&codec);
            vpx_img_free(image);
            image = nullptr;
        }
    }
    bool start(QSize s, int kbps)
    {
        drop();
        if (vpx_codec_enc_config_default(vpx_codec_vp8_cx(), &cfg, 0) != VPX_CODEC_OK) return false;
        cfg.g_w = unsigned(s.width());
        cfg.g_h = unsigned(s.height());
        cfg.g_timebase = {1, 1000};
        cfg.g_lag_in_frames = 0;
        cfg.g_error_resilient = VPX_ERROR_RESILIENT_DEFAULT;
        cfg.g_threads = std::clamp(std::thread::hardware_concurrency() / 2, 1u, 4u);
        cfg.rc_end_usage = VPX_CBR;
        cfg.rc_target_bitrate = unsigned(kbps);
        cfg.rc_min_quantizer = 4;
        cfg.rc_max_quantizer = 56;
        cfg.rc_undershoot_pct = 100;
        cfg.rc_overshoot_pct = 30;
        cfg.rc_buf_sz = 1000;
        cfg.rc_buf_initial_sz = 500;
        cfg.rc_buf_optimal_sz = 600;
        cfg.kf_mode = VPX_KF_DISABLED;   // whole pictures only when asked for
        if (vpx_codec_enc_init(&codec, vpx_codec_vp8_cx(), &cfg, 0) != VPX_CODEC_OK) return false;
        vpx_codec_control(&codec, VP8E_SET_CPUUSED, -9);
        vpx_codec_control(&codec, VP8E_SET_STATIC_THRESHOLD, 100u);
        vpx_codec_control(&codec, VP8E_SET_SCREEN_CONTENT_MODE, 1u);
        vpx_codec_control(&codec, VP8E_SET_TOKEN_PARTITIONS, VP8_TWO_TOKENPARTITION);
        image = vpx_img_alloc(nullptr, VPX_IMG_FMT_I420, cfg.g_w, cfg.g_h, 32);
        if (!image) {
            vpx_codec_destroy(&codec);
            return false;
        }
        size = s;
        return true;
    }
    void rate(int kbps)
    {
        cfg.rc_target_bitrate = unsigned(kbps);
        if (image) vpx_codec_enc_config_set(&codec, &cfg);
    }
    // false: nobody reads any more
    bool send(const QImage &p, quint32 msecs, bool whole)
    {
        toI420(p, image);
        if (vpx_codec_encode(&codec, image, msecs, 66, whole ? VPX_EFLAG_FORCE_KF : 0, VPX_DL_REALTIME) != VPX_CODEC_OK) return true;
        vpx_codec_iter_t it = nullptr;
        while (const vpx_codec_cx_pkt_t *k = vpx_codec_get_cx_data(&codec, &it)) {
            if (k->kind != VPX_CODEC_CX_FRAME_PKT || k->data.frame.sz == 0) continue;
            const quint32 head[2] = {quint32(k->data.frame.sz), msecs};
            if (!writeAll(head, 8) || !writeAll(k->data.frame.buf, k->data.frame.sz)) return false;
        }
        return true;
    }
};

bool same(const QImage &a, const QImage &b)
{
    if (a.size() != b.size() || a.format() != b.format()) return false;
    for (int y = 0; y < a.height(); ++y)
        if (std::memcmp(a.constScanLine(y), b.constScanLine(y), size_t(a.width()) * 4) != 0) return false;
    return true;
}
}

namespace friendmirror
{
int stream(const std::function<QImage()> &next, int fps, std::atomic<bool> &stop, std::atomic<bool> &paused)
{
    Encoder encoder;
    QImage last;
    int kbps = 2500, settle = 0;
    bool whole = true;
    std::string words;
    const auto begun = clock_t_::now();
    auto due = begun;
    while (!stop) {
        // What the desktop wants, until the next picture is due
        due += std::chrono::microseconds(1000000 / fps);
        if (due < clock_t_::now()) due = clock_t_::now();
        for (;;) {
            const auto rest = std::chrono::duration_cast<std::chrono::milliseconds>(due - clock_t_::now()).count();
            pollfd in{0, POLLIN, 0};
            if (::poll(&in, 1, int(std::max<long long>(0, rest))) <= 0) break;
            char buffer[256];
            const ssize_t n = ::read(0, buffer, sizeof buffer);
            if (n <= 0) return 0;
            words.append(buffer, size_t(n));
            for (size_t end; (end = words.find('\n')) != std::string::npos; words.erase(0, end + 1)) {
                const std::string line = words.substr(0, end);
                if (line == "key") whole = true;
                else if (line.rfind("rate ", 0) == 0) {
                    kbps = std::clamp(std::atoi(line.c_str() + 5), 100, 8000);
                    encoder.rate(kbps);
                }
            }
            if (words.size() > 4096) return 2;
        }
        if (paused) continue;
        QImage p = next();
        if (p.isNull()) return 0;
        if (p.width() < 16 || p.height() < 16) continue;
        if (p.format() != QImage::Format_RGB32 && p.format() != QImage::Format_ARGB32_Premultiplied) p = p.convertToFormat(QImage::Format_RGB32);
        const QSize even(p.width() & ~1, p.height() & ~1);
        if (even != p.size()) p = p.copy(QRect(QPoint(0, 0), even));
        // Nothing moved: a second's worth of pictures makes the last one sharp,
        // and then there's nothing to say
        if (same(p, last)) ++settle;
        else settle = 0;
        last = p;
        if (encoder.size != even) {
            if (!encoder.start(even, kbps)) return 6;
            whole = true;
        }
        if (settle > fps && !whole) continue;
        const auto msecs = quint32(std::chrono::duration_cast<std::chrono::milliseconds>(clock_t_::now() - begun).count() + 1);
        if (!encoder.send(p, msecs, whole)) return 0;
        whole = false;
    }
    return 0;
}
}
