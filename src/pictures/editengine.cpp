#include "editengine.h"

#include <QColorSpace>
#include <QPainter>
#include <QPolygonF>
#include <QThread>
#include <QThreadPool>
#include <QTransform>
#include <QMutex>
#include <QWaitCondition>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <vector>

namespace Pictures
{
namespace
{
// ---- small helpers ----------------------------------------------------------------------------

inline float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
inline float smoothstep(float a, float b, float x)
{
    const float t = clamp01((x - a) / (b - a));
    return t * t * (3.f - 2.f * t);
}
inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
inline int toByte(float v) { return v <= 0.f ? 0 : (v >= 1.f ? 255 : int(v * 255.f + 0.5f)); }

QImage premultiplied(const QImage &src)
{
    if (src.format() == QImage::Format_ARGB32_Premultiplied) return src;
    return src.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

// The engine's own threads: the app may call the engine from the global pool (a
// background save, many at once), and waiting there on the same pool could stall
QThreadPool *enginePool()
{
    static QThreadPool *pool = [] {
        auto *p = new QThreadPool;
        p->setMaxThreadCount(std::max(1, QThread::idealThreadCount()));
        p->setExpiryTimeout(30000);
        return p;
    }();
    return pool;
}

// fn(i) for every i in [0, n) on the engine's threads, the caller taking a share
// too; returns once all are done. Helpers that start late find nothing left, so a
// busy pool never stalls the caller. (QtCore only: no Qt Concurrent library.)
template <typename Fn> void parallelFor(int n, const Fn &fn)
{
    if (n <= 0) return;
    if (n == 1) { fn(0); return; }
    struct State {
        std::atomic<int> next{0};
        std::atomic<int> left{0};
        QMutex lock;
        QWaitCondition allDone;
    };
    auto st = std::make_shared<State>();
    st->left = n;
    const Fn *f = &fn;
    auto work = [st, f, n] {
        for (int i; (i = st->next.fetch_add(1)) < n;) {
            (*f)(i);
            if (st->left.fetch_sub(1) == 1) {
                QMutexLocker l(&st->lock);
                st->allDone.wakeAll();
            }
        }
    };
    const int helpers = std::min(n - 1, enginePool()->maxThreadCount());
    for (int k = 0; k < helpers; ++k) enginePool()->start(work);
    work();
    QMutexLocker l(&st->lock);
    while (st->left.load() > 0) st->allDone.wait(&st->lock);
}

// Rows in bands on all cores; fn(y0, y1) handles [y0, y1)
template <typename Fn> void parallelRows(int h, Fn fn)
{
    if (h <= 0) return;
    const int band = h > 2048 ? 64 : 32;
    std::vector<std::pair<int, int>> parts;
    for (int y = 0; y < h; y += band) parts.push_back({y, std::min(h, y + band)});
    if (parts.size() < 3) {
        for (auto &p : parts) fn(p.first, p.second);
        return;
    }
    parallelFor(int(parts.size()), [&](int i) { fn(parts[i].first, parts[i].second); });
}

// A float plane, for masks and the detail filters
struct Plane {
    int w = 0, h = 0;
    std::vector<float> d;
    Plane() = default;
    Plane(int w_, int h_, float v = 0.f) : w(w_), h(h_), d(size_t(w_) * size_t(h_), v) {}
    float &at(int x, int y) { return d[size_t(y) * w + x]; }
    float at(int x, int y) const { return d[size_t(y) * w + x]; }
    // Bilinear, clamped to the edges; x, y in this plane's pixels
    float sample(float x, float y) const
    {
        x = std::clamp(x, 0.f, float(w - 1));
        y = std::clamp(y, 0.f, float(h - 1));
        const int x0 = int(x), y0 = int(y);
        const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
        const float fx = x - x0, fy = y - y0;
        const float a = at(x0, y0) + (at(x1, y0) - at(x0, y0)) * fx;
        const float b = at(x0, y1) + (at(x1, y1) - at(x0, y1)) * fx;
        return a + (b - a) * fy;
    }
};

// One box blur of radius r along rows then columns (running sums, edges clamped)
void boxBlurPlane(Plane &p, int r)
{
    if (r <= 0 || p.w == 0 || p.h == 0) return;
    const int w = p.w, h = p.h;
    const float inv = 1.f / float(2 * r + 1);
    Plane tmp(w, h);
    parallelRows(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const float *s = &p.d[size_t(y) * w];
            float *o = &tmp.d[size_t(y) * w];
            float sum = 0.f;
            for (int i = -r; i <= r; ++i) sum += s[std::clamp(i, 0, w - 1)];
            for (int x = 0; x < w; ++x) {
                o[x] = sum * inv;
                sum += s[std::min(x + r + 1, w - 1)] - s[std::max(x - r, 0)];
            }
        }
    });
    // Columns: in strips of columns for cache friendliness
    std::vector<std::pair<int, int>> strips;
    for (int x = 0; x < w; x += 64) strips.push_back({x, std::min(w, x + 64)});
    parallelFor(int(strips.size()), [&](int si) {
        const auto &st = strips[si];
        const int x0 = st.first, x1 = st.second, n = x1 - x0;
        std::vector<float> sum(n, 0.f);
        for (int i = -r; i <= r; ++i) {
            const float *row = &tmp.d[size_t(std::clamp(i, 0, h - 1)) * w];
            for (int k = 0; k < n; ++k) sum[k] += row[x0 + k];
        }
        for (int y = 0; y < h; ++y) {
            float *o = &p.d[size_t(y) * w];
            for (int k = 0; k < n; ++k) o[x0 + k] = sum[k] * inv;
            const float *add = &tmp.d[size_t(std::min(y + r + 1, h - 1)) * w];
            const float *sub = &tmp.d[size_t(std::max(y - r, 0)) * w];
            for (int k = 0; k < n; ++k) sum[k] += add[x0 + k] - sub[x0 + k];
        }
    });
}

// Three box blurs: close to a Gaussian of sigma ≈ radius
void gaussPlane(Plane &p, float sigma)
{
    if (sigma < 0.5f) return;
    // Three boxes of radius r give a variance of 3·((2r+1)²-1)/12 ≈ sigma²
    const int r = std::max(1, int(std::lround(std::sqrt(sigma * sigma + 1.f) - 0.5f)));
    for (int i = 0; i < 3; ++i) boxBlurPlane(p, r);
}

inline float lumaOf(float r, float g, float b) { return 0.2126f * r + 0.7152f * g + 0.0722f * b; }

// The light (0..1) of a picture, scaled so the longer side is at most `maxSide`
Plane lightPlane(const QImage &img, int maxSide)
{
    const int W = img.width(), H = img.height();
    const int step = std::max(1, int(std::ceil(std::max(W, H) / double(maxSide))));
    Plane p((W + step - 1) / step, (H + step - 1) / step);
    parallelRows(p.h, [&](int y0, int y1) {
        for (int py = y0; py < y1; ++py) {
            for (int px = 0; px < p.w; ++px) {
                // average over the step × step cell
                float sum = 0.f;
                int n = 0;
                for (int y = py * step; y < std::min(H, py * step + step); ++y) {
                    const QRgb *s = reinterpret_cast<const QRgb *>(img.constScanLine(y));
                    for (int x = px * step; x < std::min(W, px * step + step); ++x) {
                        sum += lumaOf(qRed(s[x]), qGreen(s[x]), qBlue(s[x])) / 255.f;
                        ++n;
                    }
                }
                p.at(px, py) = n ? sum / n : 0.f;
            }
        }
    });
    return p;
}

// ---- colour LUTs ------------------------------------------------------------------------------------

struct Gamma {
    float lin[256];                 // sRGB byte → linear
    float enc[4097];                // linear 0..1 → sRGB 0..1
    Gamma()
    {
        for (int i = 0; i < 256; ++i) {
            const float c = i / 255.f;
            lin[i] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
        }
        for (int i = 0; i <= 4096; ++i) {
            const float l = i / 4096.f;
            enc[i] = l <= 0.0031308f ? l * 12.92f : 1.055f * std::pow(l, 1.f / 2.4f) - 0.055f;
        }
    }
    float encode(float l) const
    {
        if (l <= 0.f) return 0.f;
        if (l >= 1.f) return 1.055f * std::pow(l, 1.f / 2.4f) - 0.055f;   // above white (exposure)
        const float f = l * 4096.f;
        const int i = int(f);
        return enc[i] + (enc[std::min(i + 1, 4096)] - enc[i]) * (f - i);
    }
    float decode(float c) const
    {
        if (c <= 0.f) return 0.f;
        return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    }
};
const Gamma &gamma()
{
    static const Gamma g;
    return g;
}

// A 0..1 → 0..1 table of 1025 entries, read with interpolation
struct Lut {
    std::array<float, 1025> v{};
    bool identity = true;
    float operator()(float x) const
    {
        if (x <= 0.f) return v[0];
        if (x >= 1.f) return v[1024];
        const float f = x * 1024.f;
        const int i = int(f);
        return v[i] + (v[i + 1] - v[i]) * (f - i);
    }
};

Lut identityLut()
{
    Lut l;
    for (int i = 0; i <= 1024; ++i) l.v[i] = i / 1024.f;
    return l;
}

// Monotone cubic (Fritsch–Carlson) through the points; flat beyond the ends
Lut curveLut(QList<QPointF> pts)
{
    Lut lut = identityLut();
    if (pts.size() < 2) return lut;
    std::sort(pts.begin(), pts.end(), [](const QPointF &a, const QPointF &b) { return a.x() < b.x(); });
    // drop points on the same x
    QList<QPointF> p;
    for (const QPointF &q : pts) {
        const QPointF c(std::clamp(q.x(), 0.0, 1.0), std::clamp(q.y(), 0.0, 1.0));
        if (!p.isEmpty() && std::abs(c.x() - p.last().x()) < 1e-4) p.last() = c;
        else p << c;
    }
    const int n = int(p.size());
    if (n < 2) return lut;
    std::vector<double> dx(n - 1), dy(n - 1), m(n - 1), t(n);
    for (int i = 0; i < n - 1; ++i) {
        dx[i] = p[i + 1].x() - p[i].x();
        dy[i] = p[i + 1].y() - p[i].y();
        m[i] = dy[i] / dx[i];
    }
    t[0] = m[0];
    t[n - 1] = m[n - 2];
    for (int i = 1; i < n - 1; ++i) t[i] = (m[i - 1] * m[i] <= 0) ? 0 : (m[i - 1] + m[i]) / 2;
    for (int i = 0; i < n - 1; ++i) {
        if (m[i] == 0) { t[i] = t[i + 1] = 0; continue; }
        const double a = t[i] / m[i], b = t[i + 1] / m[i];
        const double s = a * a + b * b;
        if (s > 9) {
            const double k = 3 / std::sqrt(s);
            t[i] = k * a * m[i];
            t[i + 1] = k * b * m[i];
        }
    }
    bool ident = true;
    for (int k = 0; k <= 1024; ++k) {
        const double x = k / 1024.0;
        double y;
        if (x <= p[0].x()) y = p[0].y();
        else if (x >= p[n - 1].x()) y = p[n - 1].y();
        else {
            int i = 0;
            while (i < n - 2 && x > p[i + 1].x()) ++i;
            const double h = dx[i], s = (x - p[i].x()) / h;
            const double h00 = 2 * s * s * s - 3 * s * s + 1, h10 = s * s * s - 2 * s * s + s;
            const double h01 = -2 * s * s * s + 3 * s * s, h11 = s * s * s - s * s;
            y = h00 * p[i].y() + h10 * h * t[i] + h01 * p[i + 1].y() + h11 * h * t[i + 1];
        }
        lut.v[k] = float(std::clamp(y, 0.0, 1.0));
        if (std::abs(lut.v[k] - float(x)) > 1e-4f) ident = false;
    }
    lut.identity = ident;
    return lut;
}

// Contrast as an S-curve round mid-grey (more), or towards grey (less)
Lut contrastLut(int contrast)
{
    Lut lut = identityLut();
    if (contrast == 0) return lut;
    const float c = std::clamp(contrast, -100, 100) / 100.f;
    if (c > 0) {
        const float a = 1.f + 7.f * c;
        auto sig = [a](float v) { return 1.f / (1.f + std::exp(-a * (v - 0.5f))); };
        const float lo = sig(0.f), hi = sig(1.f);
        for (int i = 0; i <= 1024; ++i) {
            const float v = i / 1024.f;
            // blend with the straight line so small amounts stay gentle
            lut.v[i] = mixf(v, (sig(v) - lo) / (hi - lo), std::min(1.f, c * 1.6f));
        }
    } else {
        const float k = 1.f + 0.6f * c;
        for (int i = 0; i <= 1024; ++i) lut.v[i] = clamp01(0.5f + (i / 1024.f - 0.5f) * k);
    }
    lut.identity = false;
    return lut;
}

// ---- the tone pass --------------------------------------------------------------------------------

// White balance: warmth moves red against blue, tint green against magenta (in linear light)
constexpr float kWarm = 0.4f, kTint = 0.3f, kTintRB = 0.09f;

struct ToneParams {
    bool wb = false, exposure = false, levels = false, local = false, colour = false;
    float gainR = 1, gainG = 1, gainB = 1, expMul = 1;
    float lo = 0, hi = 1;
    Lut contrast, master, red, green, blue;
    bool curves = false;
    float shadows = 0, highlights = 0;
    float sat = 0, vib = 0;
};

ToneParams toneParams(const Recipe &r)
{
    ToneParams t;
    if (r.warmth != 0 || r.tint != 0) {
        const float W = std::clamp(r.warmth, -100, 100) / 100.f, T = std::clamp(r.tint, -100, 100) / 100.f;
        t.gainR = 1.f + kWarm * W + kTintRB * T;
        t.gainB = 1.f - kWarm * W + kTintRB * T;
        t.gainG = 1.f - kTint * T;
        const float n = lumaOf(t.gainR, t.gainG, t.gainB);
        t.gainR /= n; t.gainG /= n; t.gainB /= n;
        t.wb = true;
    }
    if (std::abs(r.exposure) > 1e-4) {
        t.expMul = float(std::pow(2.0, std::clamp(r.exposure, -2.0, 2.0)));
        t.exposure = true;
    }
    if (r.blacks != 0 || r.whites != 0) {
        t.lo = -std::clamp(r.blacks, -100, 100) / 100.f * 0.12f;
        t.hi = 1.f - std::clamp(r.whites, -100, 100) / 100.f * 0.12f;
        t.levels = true;
    }
    t.contrast = contrastLut(r.contrast);
    t.master = curveLut(r.curve);
    t.red = curveLut(r.curveR);
    t.green = curveLut(r.curveG);
    t.blue = curveLut(r.curveB);
    t.curves = !t.master.identity || !t.red.identity || !t.green.identity || !t.blue.identity;
    t.shadows = std::clamp(r.shadows, -100, 100) / 100.f;
    t.highlights = std::clamp(r.highlights, -100, 100) / 100.f;
    t.local = t.shadows != 0 || t.highlights != 0;
    t.sat = std::clamp(r.saturation, -100, 100) / 100.f;
    t.vib = std::clamp(r.vibrance, -100, 100) / 100.f;
    t.colour = t.sat != 0 || t.vib != 0;
    return t;
}

bool toneIsIdentity(const ToneParams &t)
{
    return !t.wb && !t.exposure && !t.levels && t.contrast.identity && !t.curves && !t.local && !t.colour;
}

// Skin hues (orange, 10°–50°) get half the vibrance
inline float skinGuard(float r, float g, float b)
{
    const float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b));
    if (mx <= 0.f || mx != r || mx - mn < 0.05f) return 1.f;
    const float hue = 60.f * (g - b) / (mx - mn);   // red is the largest: -60..60
    return (hue > 10.f && hue < 50.f) ? 0.5f : 1.f;
}

QImage toneCore(const QImage &srcIn, const Recipe &r)
{
    const ToneParams t = toneParams(r);
    QImage src = premultiplied(srcIn);
    if (toneIsIdentity(t)) return src;
    QImage out(src.size(), QImage::Format_ARGB32_Premultiplied);
    out.setColorSpace(src.colorSpace());
    const Gamma &G = gamma();
    // The region mask for highlights and shadows: the picture's light, blurred, from the
    // picture before this pass, mixed half with each pixel's own light so edges don't halo
    Plane mask;
    float mx = 1.f, my = 1.f;
    if (t.local) {
        mask = lightPlane(src, 512);
        gaussPlane(mask, std::max(2.f, std::max(mask.w, mask.h) / 60.f));
        mx = float(mask.w) / src.width();
        my = float(mask.h) / src.height();
    }
    const int W = src.width();
    parallelRows(src.height(), [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const QRgb *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
            QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
            for (int x = 0; x < W; ++x) {
                const QRgb px = s[x];
                const int a = qAlpha(px);
                if (a == 0) { o[x] = 0; continue; }
                const QRgb u = a == 255 ? px : qUnpremultiply(px);
                float rr, gg, bb;
                if (t.wb || t.exposure) {
                    const float k = t.expMul;
                    float lr = G.lin[qRed(u)] * t.gainR * k, lg = G.lin[qGreen(u)] * t.gainG * k, lb = G.lin[qBlue(u)] * t.gainB * k;
                    rr = G.encode(lr); gg = G.encode(lg); bb = G.encode(lb);
                    if (t.exposure && k > 1.f) {
                        // a soft shoulder instead of a hard clip at white
                        auto sh = [](float v) { return v <= 0.85f ? v : 0.85f + 0.15f * (1.f - std::exp(-(v - 0.85f) / 0.15f)); };
                        rr = sh(rr); gg = sh(gg); bb = sh(bb);
                    }
                } else {
                    rr = qRed(u) / 255.f; gg = qGreen(u) / 255.f; bb = qBlue(u) / 255.f;
                }
                if (t.levels) {
                    const float inv = 1.f / (t.hi - t.lo);
                    rr = (rr - t.lo) * inv; gg = (gg - t.lo) * inv; bb = (bb - t.lo) * inv;
                }
                if (!t.contrast.identity) { rr = t.contrast(rr); gg = t.contrast(gg); bb = t.contrast(bb); }
                if (t.local) {
                    const float L = clamp01(lumaOf(rr, gg, bb));
                    const float m = 0.5f * mask.sample(x * mx, y * my) + 0.5f * L;
                    float delta = 0.f;
                    if (t.shadows != 0.f) {
                        const float ws = (1.f - m) * (1.f - m);
                        delta += t.shadows > 0 ? t.shadows * ws * 0.45f * (1.f - L) * (L / (L + 0.04f))
                                               : t.shadows * ws * 0.4f * L;
                    }
                    if (t.highlights != 0.f) {
                        const float wh = m * m;
                        delta += t.highlights < 0 ? t.highlights * wh * 0.45f * L : t.highlights * wh * 0.4f * (1.f - L);
                    }
                    if (L > 0.002f) {
                        const float k = std::max(0.f, (L + delta) / L);
                        rr *= k; gg *= k; bb *= k;
                    } else {
                        rr += delta; gg += delta; bb += delta;
                    }
                }
                if (t.colour) {
                    rr = clamp01(rr); gg = clamp01(gg); bb = clamp01(bb);
                    const float Y = lumaOf(rr, gg, bb);
                    float f = 1.f + t.sat;
                    if (t.vib != 0.f) {
                        const float chroma = std::max(rr, std::max(gg, bb)) - std::min(rr, std::min(gg, bb));
                        const float spare = std::max(0.f, 1.f - chroma * 1.6f);
                        f *= 1.f + t.vib * (t.vib > 0 ? spare * skinGuard(rr, gg, bb) : 1.f);
                    }
                    rr = Y + (rr - Y) * f; gg = Y + (gg - Y) * f; bb = Y + (bb - Y) * f;
                }
                if (t.curves) {
                    rr = t.red(t.master(clamp01(rr)));
                    gg = t.green(t.master(clamp01(gg)));
                    bb = t.blue(t.master(clamp01(bb)));
                }
                const QRgb res = qRgba(toByte(rr), toByte(gg), toByte(bb), a);
                o[x] = a == 255 ? res : qPremultiply(res);
            }
        }
    });
    return out;
}

// Mix two same-size premultiplied pictures: a + (b - a)·t
QImage mixImages(const QImage &a, const QImage &b, float t)
{
    if (t <= 0.f) return a;
    if (t >= 1.f) return b;
    QImage out(a.size(), QImage::Format_ARGB32_Premultiplied);
    out.setColorSpace(a.colorSpace());
    const int it = int(t * 256.f + 0.5f);
    parallelRows(a.height(), [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const QRgb *pa = reinterpret_cast<const QRgb *>(a.constScanLine(y));
            const QRgb *pb = reinterpret_cast<const QRgb *>(b.constScanLine(y));
            QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
            for (int x = 0; x < a.width(); ++x) {
                auto m = [it](int u, int v) { return u + (((v - u) * it) >> 8); };
                o[x] = qRgba(m(qRed(pa[x]), qRed(pb[x])), m(qGreen(pa[x]), qGreen(pb[x])), m(qBlue(pa[x]), qBlue(pb[x])), m(qAlpha(pa[x]), qAlpha(pb[x])));
            }
        }
    });
    return out;
}

// ---- geometry -----------------------------------------------------------------------------------------

// Bilinear sample of a premultiplied picture, clamped to its edges
inline QRgb sampleBilinear(const QImage &img, double fx, double fy)
{
    const int W = img.width(), H = img.height();
    fx = std::clamp(fx - 0.5, 0.0, W - 1.0);
    fy = std::clamp(fy - 0.5, 0.0, H - 1.0);
    const int x0 = int(fx), y0 = int(fy);
    const int x1 = std::min(x0 + 1, W - 1), y1 = std::min(y0 + 1, H - 1);
    const int ax = int((fx - x0) * 256.0), ay = int((fy - y0) * 256.0);
    const QRgb *r0 = reinterpret_cast<const QRgb *>(img.constScanLine(y0));
    const QRgb *r1 = reinterpret_cast<const QRgb *>(img.constScanLine(y1));
    const QRgb p00 = r0[x0], p10 = r0[x1], p01 = r1[x0], p11 = r1[x1];
    auto ch = [&](int shift) {
        const int a = (p00 >> shift) & 0xFF, b = (p10 >> shift) & 0xFF, c = (p01 >> shift) & 0xFF, d = (p11 >> shift) & 0xFF;
        const int top = a * 256 + (b - a) * ax, bot = c * 256 + (d - c) * ax;
        return ((top * 256 + (bot - top) * ay) + (1 << 15)) >> 16;
    };
    return (uint(ch(24)) << 24) | (uint(ch(16)) << 16) | (uint(ch(8)) << 8) | uint(ch(0));
}

QImage quarterTurnsAndFlips(const QImage &src, int turns, bool flipH, bool flipV)
{
    QImage img = src;
    turns = ((turns % 4) + 4) % 4;
    if (turns) img = img.transformed(QTransform().rotate(90 * turns), Qt::FastTransformation);
    if (flipH || flipV) img = img.mirrored(flipH, flipV);   // Qt 6.8 (flipped() is 6.9)
    return img;
}

// How much a w × h picture is enlarged when turned by `deg` so no corner shows
double straightenScale(double w, double h, double deg)
{
    const double a = std::abs(deg) * M_PI / 180.0, c = std::cos(a), s = std::sin(a);
    return std::max((w * c + h * s) / w, (w * s + h * c) / h);
}

// Cubic (Catmull-Rom) weights, for enlarging
inline void cubicWeights(double t, double w[4])
{
    const double t2 = t * t, t3 = t2 * t;
    w[0] = -0.5 * t3 + t2 - 0.5 * t;
    w[1] = 1.5 * t3 - 2.5 * t2 + 1;
    w[2] = -1.5 * t3 + 2 * t2 + 0.5 * t;
    w[3] = 0.5 * t3 - 0.5 * t2;
}

QImage bicubicScaled(const QImage &srcIn, QSize size)
{
    const QImage src = premultiplied(srcIn);
    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    out.setColorSpace(src.colorSpace());
    const double sx = double(src.width()) / size.width(), sy = double(src.height()) / size.height();
    const int W = src.width(), H = src.height();
    parallelRows(size.height(), [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const double fy = (y + 0.5) * sy - 0.5;
            const int iy = int(std::floor(fy));
            double wy[4];
            cubicWeights(fy - iy, wy);
            const QRgb *rows[4];
            for (int k = 0; k < 4; ++k) rows[k] = reinterpret_cast<const QRgb *>(src.constScanLine(std::clamp(iy - 1 + k, 0, H - 1)));
            QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
            for (int x = 0; x < size.width(); ++x) {
                const double fx = (x + 0.5) * sx - 0.5;
                const int ix = int(std::floor(fx));
                double wx[4];
                cubicWeights(fx - ix, wx);
                double acc[4] = {0, 0, 0, 0};
                for (int j = 0; j < 4; ++j) {
                    for (int i = 0; i < 4; ++i) {
                        const QRgb p = rows[j][std::clamp(ix - 1 + i, 0, W - 1)];
                        const double wgt = wx[i] * wy[j];
                        acc[0] += qAlpha(p) * wgt; acc[1] += qRed(p) * wgt; acc[2] += qGreen(p) * wgt; acc[3] += qBlue(p) * wgt;
                    }
                }
                const int a = std::clamp(int(acc[0] + 0.5), 0, 255);
                o[x] = qRgba(std::clamp(int(acc[1] + 0.5), 0, a), std::clamp(int(acc[2] + 0.5), 0, a), std::clamp(int(acc[3] + 0.5), 0, a), a);
            }
        }
    });
    return out;
}

// Unsharp mask on the light only (no colour fringes): amount 0..2, radius in pixels
QImage unsharp(const QImage &srcIn, float amount, float radius, float threshold = 0.004f)
{
    const QImage src = premultiplied(srcIn);
    if (amount <= 0.f) return src;
    const int W = src.width(), H = src.height();
    Plane Y(W, H);
    parallelRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const QRgb *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
            for (int x = 0; x < W; ++x) Y.at(x, y) = lumaOf(qRed(s[x]), qGreen(s[x]), qBlue(s[x])) / 255.f;
        }
    });
    Plane B = Y;
    gaussPlane(B, radius);
    QImage out(src.size(), QImage::Format_ARGB32_Premultiplied);
    out.setColorSpace(src.colorSpace());
    parallelRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const QRgb *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
            QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
            for (int x = 0; x < W; ++x) {
                float d = Y.at(x, y) - B.at(x, y);
                // below the threshold (grain) sharpened less
                const float ad = std::abs(d);
                if (ad < threshold) d *= ad / threshold;
                const int add = int(std::lround(d * amount * 255.f));
                const int a = qAlpha(s[x]);
                o[x] = qRgba(std::clamp(qRed(s[x]) + add, 0, a), std::clamp(qGreen(s[x]) + add, 0, a), std::clamp(qBlue(s[x]) + add, 0, a), a);
            }
        }
    });
    return out;
}

// The guided filter (He, Sun and Tang): smooths p where the guide I is flat, keeps its edges
Plane guided(const Plane &I, const Plane &p, int r, float eps)
{
    const int w = I.w, h = I.h;
    Plane mI = I, mP = p, mII(w, h), mIP(w, h);
    for (size_t i = 0; i < I.d.size(); ++i) {
        mII.d[i] = I.d[i] * I.d[i];
        mIP.d[i] = I.d[i] * p.d[i];
    }
    boxBlurPlane(mI, r); boxBlurPlane(mP, r); boxBlurPlane(mII, r); boxBlurPlane(mIP, r);
    Plane A(w, h), Bp(w, h);
    for (size_t i = 0; i < I.d.size(); ++i) {
        const float var = mII.d[i] - mI.d[i] * mI.d[i];
        const float cov = mIP.d[i] - mI.d[i] * mP.d[i];
        A.d[i] = cov / (var + eps);
        Bp.d[i] = mP.d[i] - A.d[i] * mI.d[i];
    }
    boxBlurPlane(A, r); boxBlurPlane(Bp, r);
    Plane q(w, h);
    for (size_t i = 0; i < I.d.size(); ++i) q.d[i] = A.d[i] * I.d[i] + Bp.d[i];
    return q;
}

// Less noise: chroma smoothed strongly (guided by the light), the light itself gently
QImage denoise(const QImage &srcIn, float amount)
{
    const QImage src = premultiplied(srcIn);
    if (amount <= 0.f) return src;
    const int W = src.width(), H = src.height();
    Plane Y(W, H), Cb(W, H), Cr(W, H);
    parallelRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const QRgb *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
            for (int x = 0; x < W; ++x) {
                const float r = qRed(s[x]) / 255.f, g = qGreen(s[x]) / 255.f, b = qBlue(s[x]) / 255.f;
                const float yy = 0.299f * r + 0.587f * g + 0.114f * b;
                Y.at(x, y) = yy;
                Cb.at(x, y) = (b - yy) * 0.564f;
                Cr.at(x, y) = (r - yy) * 0.713f;
            }
        }
    });
    const int side = std::max(W, H);
    const int rc = std::max(2, int(side / 500.f * (0.6f + amount)));
    const int rl = std::max(1, int(side / 1600.f * (0.6f + amount)));
    const float epsC = 0.0004f + 0.006f * amount * amount;
    const float epsL = 0.00005f + 0.0025f * amount * amount;
    const Plane cb2 = guided(Y, Cb, rc, epsC), cr2 = guided(Y, Cr, rc, epsC);
    const Plane y2 = guided(Y, Y, rl, epsL);
    const float keepL = 1.f - 0.75f * amount;
    QImage out(src.size(), QImage::Format_ARGB32_Premultiplied);
    out.setColorSpace(src.colorSpace());
    parallelRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const QRgb *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
            QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
            for (int x = 0; x < W; ++x) {
                const float yy = mixf(y2.at(x, y), Y.at(x, y), keepL);
                const float cb = mixf(Cb.at(x, y), cb2.at(x, y), std::min(1.f, amount * 1.4f));
                const float cr = mixf(Cr.at(x, y), cr2.at(x, y), std::min(1.f, amount * 1.4f));
                const float r = yy + cr / 0.713f, b = yy + cb / 0.564f;
                const float g = (yy - 0.299f * r - 0.114f * b) / 0.587f;
                const int a = qAlpha(s[x]);
                o[x] = qRgba(std::min(a, toByte(r)), std::min(a, toByte(g)), std::min(a, toByte(b)), a);
            }
        }
    });
    return out;
}

QImage vignetted(const QImage &srcIn, float v)
{
    const QImage src = premultiplied(srcIn);
    if (v == 0.f) return src;
    QImage out(src.size(), QImage::Format_ARGB32_Premultiplied);
    out.setColorSpace(src.colorSpace());
    const int W = src.width(), H = src.height();
    const float cx = W / 2.f, cy = H / 2.f;
    parallelRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const QRgb *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
            QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
            const float dy = (y + 0.5f - cy) / cy;
            for (int x = 0; x < W; ++x) {
                const float dx = (x + 0.5f - cx) / cx;
                const float d = std::sqrt((dx * dx + dy * dy) * 0.5f);
                const float f = smoothstep(0.35f, 1.05f, d);
                const int a = qAlpha(s[x]);
                auto ch = [&](int c) {
                    float u = c / 255.f;
                    if (v < 0) u *= 1.f + v * 0.7f * f * f;
                    else u += (a / 255.f - u) * v * 0.55f * f * f;
                    return std::clamp(int(u * 255.f + 0.5f), 0, a);
                };
                o[x] = qRgba(ch(qRed(s[x])), ch(qGreen(s[x])), ch(qBlue(s[x])), a);
            }
        }
    });
    return out;
}

// ---- retouch ------------------------------------------------------------------------------------------

double distToPath(const QPointF &q, const QList<QPointF> &path)
{
    if (path.size() == 1) return std::hypot(q.x() - path[0].x(), q.y() - path[0].y());
    double best = 1e30;
    for (int i = 0; i + 1 < path.size(); ++i) {
        const QPointF a = path[i], b = path[i + 1];
        const double vx = b.x() - a.x(), vy = b.y() - a.y();
        const double len2 = vx * vx + vy * vy;
        double t = len2 > 0 ? ((q.x() - a.x()) * vx + (q.y() - a.y()) * vy) / len2 : 0;
        t = std::clamp(t, 0.0, 1.0);
        best = std::min(best, std::hypot(q.x() - (a.x() + t * vx), q.y() - (a.y() + t * vy)));
    }
    return best;
}

inline QRgb pixelAt(const QImage &img, int x, int y)
{
    return reinterpret_cast<const QRgb *>(img.constScanLine(std::clamp(y, 0, img.height() - 1)))[std::clamp(x, 0, img.width() - 1)];
}

struct Region {
    QList<QPointF> path;      // pixels
    double rad = 10, outer = 12, core = 8;
    QRect box;
};

Region regionFor(const Spot &s, const QImage &img)
{
    Region r;
    const double W = img.width(), H = img.height();
    QList<QPointF> pts = s.path.isEmpty() ? QList<QPointF>{s.at} : s.path;
    for (const QPointF &p : pts) r.path << QPointF(p.x() * W, p.y() * H);
    r.rad = std::max(1.5, s.radius * W);
    const double soft = std::clamp(s.softness, 0.0, 1.0);
    r.core = r.rad * (1.0 - 0.6 * soft);
    r.outer = r.rad * (1.0 + 0.35 * soft) + 1.0;
    QRectF b(r.path[0], QSizeF(0, 0));
    for (const QPointF &p : r.path) b = b.united(QRectF(p, QSizeF(0.01, 0.01)));
    r.box = b.adjusted(-r.outer - 2, -r.outer - 2, r.outer + 2, r.outer + 2).toAlignedRect() & img.rect();
    return r;
}

// How much of a pixel the brush covers (1 in the core, fading to 0 at the outer edge)
inline float coverage(double d, const Region &r)
{
    if (d <= r.core) return 1.f;
    if (d >= r.outer) return 0.f;
    return 1.f - smoothstep(float(r.core), float(r.outer), float(d));
}

void healOne(QImage &img, const Spot &spot)
{
    const Region rg = regionFor(spot, img);
    if (rg.box.isEmpty()) return;
    const QImage before = img.copy();
    // The ring just outside the brush: what the patch has to fit
    const double bandIn = rg.outer + 1, bandOut = rg.outer + 1 + std::max(3.0, rg.rad * 0.4);
    const QRect bandBox = rg.box.adjusted(-int(bandOut - rg.outer) - 2, -int(bandOut - rg.outer) - 2, int(bandOut - rg.outer) + 2, int(bandOut - rg.outer) + 2) & img.rect();
    QList<QPoint> band;
    const int area = bandBox.width() * bandBox.height();
    const int stride = std::max(1, int(std::sqrt(area / 6000.0)));
    for (int y = bandBox.top(); y <= bandBox.bottom(); y += stride)
        for (int x = bandBox.left(); x <= bandBox.right(); x += stride) {
            const double d = distToPath(QPointF(x + 0.5, y + 0.5), rg.path);
            if (d >= bandIn && d <= bandOut) band << QPoint(x, y);
        }
    if (band.isEmpty()) return;
    // thin out to at most 180 border samples
    if (band.size() > 180) {
        QList<QPoint> thin;
        const double k = band.size() / 180.0;
        for (int i = 0; i < 180; ++i) thin << band[int(i * k)];
        band = thin;
    }
    // Candidate sources on rings round the brush; the best matches the border ring
    // (and has texture like it: the inside of the candidate is compared with the ring's spread)
    const double base = rg.outer;
    double bestScore = 1e300;
    QPoint best(0, 0);
    for (double dist : {2.2 * base, 3.0 * base, 4.0 * base, 5.5 * base, 7.5 * base}) {
        for (int k = 0; k < 32; ++k) {
            const double ang = k * (2 * M_PI / 32);
            const QPoint off(int(std::lround(std::cos(ang) * dist)), int(std::lround(std::sin(ang) * dist)));
            const QRect src = bandBox.translated(off);
            if (!img.rect().contains(src)) continue;
            // the source mustn't overlap what it covers (a stroke slid along itself)
            bool overlap = false;
            for (const QPointF &pp : rg.path)
                if (distToPath(pp + QPointF(off), rg.path) < rg.outer * 2) { overlap = true; break; }
            if (overlap) continue;
            double score = 0;
            for (const QPoint &p : band) {
                const QRgb a = pixelAt(before, p.x(), p.y()), b = pixelAt(before, p.x() + off.x(), p.y() + off.y());
                const int dr = qRed(a) - qRed(b), dg = qGreen(a) - qGreen(b), db = qBlue(a) - qBlue(b);
                score += dr * dr + dg * dg + db * db;
            }
            score /= band.size();
            score *= 1.0 + 0.05 * (dist / base);      // nearer is a little better
            if (score < bestScore) { bestScore = score; best = off; }
        }
    }
    if (bestScore >= 1e300) {
        // near an edge of the picture: the opposite direction, whatever fits inside
        for (int k = 0; k < 8 && bestScore >= 1e300; ++k) {
            const double ang = k * (M_PI / 4);
            const QPoint off(int(std::cos(ang) * 2.2 * base), int(std::sin(ang) * 2.2 * base));
            QRect src = rg.box.translated(off);
            if (img.rect().contains(src)) { best = off; bestScore = 0; }
        }
        if (bestScore >= 1e300) return;
    }
    // The colour difference along the border, spread smoothly over the patch
    // (Shepard interpolation: close to a membrane fit, so the patch meets its surroundings)
    struct D { float x, y, r, g, b; };
    std::vector<D> diffs;
    diffs.reserve(band.size());
    for (const QPoint &p : band) {
        const QRgb a = pixelAt(before, p.x(), p.y()), b = pixelAt(before, p.x() + best.x(), p.y() + best.y());
        diffs.push_back({float(p.x()), float(p.y()), float(qRed(a) - qRed(b)), float(qGreen(a) - qGreen(b)), float(qBlue(a) - qBlue(b))});
    }
    for (int y = rg.box.top(); y <= rg.box.bottom(); ++y) {
        QRgb *o = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = rg.box.left(); x <= rg.box.right(); ++x) {
            const double d = distToPath(QPointF(x + 0.5, y + 0.5), rg.path);
            const float cov = coverage(d, rg);
            if (cov <= 0.f) continue;
            float sw = 0, cr = 0, cg = 0, cb = 0;
            for (const D &e : diffs) {
                const float dx = e.x - x, dy = e.y - y;
                const float w = 1.f / (dx * dx + dy * dy + 1.f);
                const float w2 = w * w;
                sw += w2; cr += e.r * w2; cg += e.g * w2; cb += e.b * w2;
            }
            cr /= sw; cg /= sw; cb /= sw;
            const QRgb s = pixelAt(before, x + best.x(), y + best.y());
            const QRgb t = o[x];
            const int a = qAlpha(t);
            auto ch = [&](int tv, int sv, float c) { return std::clamp(int(std::lround(tv + ((sv + c) - tv) * cov)), 0, a); };
            o[x] = qRgba(ch(qRed(t), qRed(s), cr), ch(qGreen(t), qGreen(s), cg), ch(qBlue(t), qBlue(s), cb), a);
        }
    }
}

void cloneOne(QImage &img, const Spot &spot)
{
    const Region rg = regionFor(spot, img);
    if (rg.box.isEmpty()) return;
    const QImage before = img.copy();
    const QPoint off(int(std::lround((spot.from.x() - spot.at.x()) * img.width())), int(std::lround((spot.from.y() - spot.at.y()) * img.height())));
    for (int y = rg.box.top(); y <= rg.box.bottom(); ++y) {
        QRgb *o = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = rg.box.left(); x <= rg.box.right(); ++x) {
            const float cov = coverage(distToPath(QPointF(x + 0.5, y + 0.5), rg.path), rg);
            if (cov <= 0.f) continue;
            const QRgb s = pixelAt(before, x + off.x(), y + off.y()), t = o[x];
            const int k = int(cov * 256.f);
            auto m = [k](int u, int v) { return u + (((v - u) * k) >> 8); };
            o[x] = qRgba(m(qRed(t), qRed(s)), m(qGreen(t), qGreen(s)), m(qBlue(t), qBlue(s)), m(qAlpha(t), qAlpha(s)));
        }
    }
}

void redEyeOne(QImage &img, const Spot &spot)
{
    const Region rg = regionFor(spot, img);
    for (int y = rg.box.top(); y <= rg.box.bottom(); ++y) {
        QRgb *o = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = rg.box.left(); x <= rg.box.right(); ++x) {
            const float cov = coverage(distToPath(QPointF(x + 0.5, y + 0.5), rg.path), rg);
            if (cov <= 0.f) continue;
            const QRgb p = o[x];
            const int a = qAlpha(p);
            if (a == 0) continue;
            const QRgb u = a == 255 ? p : qUnpremultiply(p);
            const float r = qRed(u), g = qGreen(u), b = qBlue(u);
            const float mx = std::max(g, b);
            if (r < 40.f || r <= mx * 1.15f) continue;
            // how red: 0 just above the threshold, 1 when red clearly dominates
            const float redness = smoothstep(0.08f, 0.45f, (r - mx) / std::max(1.f, r));
            const float k = cov * redness;
            const float nr = (g + b) * 0.5f;
            const QRgb res = qRgba(int(std::lround(mixf(r, nr, k))), int(std::lround(mixf(g, g * 0.92f, k))), int(std::lround(mixf(b, b * 0.92f, k))), a);
            o[x] = a == 255 ? res : qPremultiply(res);
        }
    }
}
}   // namespace

// ---- Spot and Recipe ----------------------------------------------------------------------------------

namespace
{
QVariantList pointsToList(const QList<QPointF> &pts)
{
    QVariantList l;
    for (const QPointF &p : pts) l << QVariant(QVariantList{p.x(), p.y()});
    return l;
}
QList<QPointF> listToPoints(const QVariant &v)
{
    QList<QPointF> pts;
    for (const QVariant &e : v.toList()) {
        if (e.canConvert<QPointF>() && e.typeId() == QMetaType::QPointF) { pts << e.toPointF(); continue; }
        const QVariantList xy = e.toList();
        if (xy.size() >= 2) pts << QPointF(xy[0].toDouble(), xy[1].toDouble());
        else {
            const QVariantMap m = e.toMap();
            if (m.contains("x")) pts << QPointF(m.value("x").toDouble(), m.value("y").toDouble());
        }
    }
    return pts;
}
QString kindId(Spot::Kind k) { return k == Spot::Clone ? "clone" : k == Spot::RedEye ? "redeye" : "heal"; }
}

QVariantMap Spot::toMap() const
{
    QVariantMap m{{"kind", kindId(kind)}, {"at", QVariantList{at.x(), at.y()}}, {"radius", radius}, {"softness", softness}};
    if (kind == Clone) m.insert("from", QVariantList{from.x(), from.y()});
    if (!path.isEmpty()) m.insert("path", pointsToList(path));
    return m;
}

Spot Spot::fromMap(const QVariantMap &m)
{
    Spot s;
    const QString k = m.value("kind").toString();
    s.kind = k == "clone" ? Clone : k == "redeye" ? RedEye : Heal;
    auto pt = [](const QVariant &v) {
        const QVariantList l = v.toList();
        if (l.size() >= 2) return QPointF(l[0].toDouble(), l[1].toDouble());
        const QVariantMap mm = v.toMap();
        return QPointF(mm.value("x").toDouble(), mm.value("y").toDouble());
    };
    s.at = pt(m.value("at"));
    s.from = pt(m.value("from"));
    s.radius = m.value("radius", 0.02).toDouble();
    s.softness = m.value("softness", 0.6).toDouble();
    s.path = listToPoints(m.value("path"));
    return s;
}

bool Recipe::isIdentity() const
{
    return geometryOnly() && quarterTurns % 4 == 0 && !flipH && !flipV;
}

bool Recipe::geometryOnly() const
{
    const bool noLook = look.isEmpty() || look == QLatin1String("original") || lookStrength <= 0;
    return std::abs(exposure) < 1e-6 && !contrast && !highlights && !shadows && !whites && !blacks && !warmth && !tint && !vibrance && !saturation
        && curve.isEmpty() && curveR.isEmpty() && curveG.isEmpty() && curveB.isEmpty() && noLook && !sharpen && !noise && !vignette
        && std::abs(straighten) < 1e-6 && std::abs(leanV) < 1e-6 && std::abs(leanH) < 1e-6
        && (crop.isNull() || crop == QRectF(0, 0, 1, 1)) && resize.isEmpty() && spots.isEmpty();
}

QVariantMap Recipe::toMap() const
{
    QVariantMap m{{"exposure", exposure}, {"contrast", contrast}, {"highlights", highlights}, {"shadows", shadows}, {"whites", whites},
                  {"blacks", blacks}, {"warmth", warmth}, {"tint", tint}, {"vibrance", vibrance}, {"saturation", saturation},
                  {"curve", pointsToList(curve)}, {"curveR", pointsToList(curveR)}, {"curveG", pointsToList(curveG)}, {"curveB", pointsToList(curveB)},
                  {"look", look}, {"lookStrength", lookStrength}, {"sharpen", sharpen}, {"noise", noise}, {"vignette", vignette},
                  {"quarterTurns", quarterTurns}, {"flipH", flipH}, {"flipV", flipV}, {"straighten", straighten}, {"leanV", leanV}, {"leanH", leanH},
                  {"sharpestResize", sharpestResize}};
    if (!crop.isNull()) m.insert("crop", QVariantMap{{"x", crop.x()}, {"y", crop.y()}, {"w", crop.width()}, {"h", crop.height()}});
    if (!resize.isEmpty()) m.insert("resize", QVariantMap{{"w", resize.width()}, {"h", resize.height()}});
    QVariantList sp;
    for (const Spot &s : spots) sp << s.toMap();
    m.insert("spots", sp);
    return m;
}

Recipe Recipe::fromMap(const QVariantMap &m)
{
    Recipe r;
    r.exposure = m.value("exposure", 0.0).toDouble();
    r.contrast = m.value("contrast", 0).toInt();
    r.highlights = m.value("highlights", 0).toInt();
    r.shadows = m.value("shadows", 0).toInt();
    r.whites = m.value("whites", 0).toInt();
    r.blacks = m.value("blacks", 0).toInt();
    r.warmth = m.value("warmth", 0).toInt();
    r.tint = m.value("tint", 0).toInt();
    r.vibrance = m.value("vibrance", 0).toInt();
    r.saturation = m.value("saturation", 0).toInt();
    r.curve = listToPoints(m.value("curve"));
    r.curveR = listToPoints(m.value("curveR"));
    r.curveG = listToPoints(m.value("curveG"));
    r.curveB = listToPoints(m.value("curveB"));
    r.look = m.value("look").toString();
    r.lookStrength = m.value("lookStrength", 100).toInt();
    r.sharpen = m.value("sharpen", 0).toInt();
    r.noise = m.value("noise", 0).toInt();
    r.vignette = m.value("vignette", 0).toInt();
    r.quarterTurns = m.value("quarterTurns", 0).toInt();
    r.flipH = m.value("flipH", false).toBool();
    r.flipV = m.value("flipV", false).toBool();
    r.straighten = m.value("straighten", 0.0).toDouble();
    r.leanV = m.value("leanV", 0.0).toDouble();
    r.leanH = m.value("leanH", 0.0).toDouble();
    r.sharpestResize = m.value("sharpestResize", true).toBool();
    if (m.contains("crop")) {
        const QVariantMap c = m.value("crop").toMap();
        r.crop = QRectF(c.value("x").toDouble(), c.value("y").toDouble(), c.value("w").toDouble(), c.value("h").toDouble());
    }
    if (m.contains("resize")) {
        const QVariantMap s = m.value("resize").toMap();
        r.resize = QSize(s.value("w").toInt(), s.value("h").toInt());
    }
    for (const QVariant &v : m.value("spots").toList()) r.spots << Spot::fromMap(v.toMap());
    return r;
}

// ---- the steps -----------------------------------------------------------------------------------------

QSize geometrySize(QSize original, const Recipe &r)
{
    QSize s = original;
    if (((r.quarterTurns % 4) + 4) % 2 == 1) s.transpose();
    if (!r.crop.isNull()) {
        const QRectF c = r.crop & QRectF(0, 0, 1, 1);
        s = QSize(std::max(1, int(std::lround(s.width() * c.width()))), std::max(1, int(std::lround(s.height() * c.height()))));
    }
    return s;
}

QImage applyRetouch(const QImage &src, const QList<Spot> &spots)
{
    QImage img = premultiplied(src).copy();
    for (const Spot &s : spots) {
        switch (s.kind) {
        case Spot::Heal: healOne(img, s); break;
        case Spot::Clone: cloneOne(img, s); break;
        case Spot::RedEye: redEyeOne(img, s); break;
        }
    }
    return img;
}

QImage applyGeometry(const QImage &srcIn, const Recipe &r)
{
    QImage src = quarterTurnsAndFlips(premultiplied(srcIn), r.quarterTurns, r.flipH, r.flipV);
    const bool turn = std::abs(r.straighten) > 1e-6, lean = std::abs(r.leanV) > 1e-6 || std::abs(r.leanH) > 1e-6;
    const QRectF crop = r.crop.isNull() ? QRectF(0, 0, 1, 1) : (r.crop & QRectF(0, 0, 1, 1));
    const bool cropping = crop != QRectF(0, 0, 1, 1);
    if (!turn && !lean && !cropping) return src;
    const double w = src.width(), h = src.height();
    if (!turn && !lean) {
        const QRect c = QRectF(crop.x() * w, crop.y() * h, crop.width() * w, crop.height() * h).toAlignedRect() & src.rect();
        return src.copy(c);
    }
    // From an output pixel back to the picture: crop offset, then the lean (a quad inside
    // the straightened picture), then the straighten turn (enlarged so no corner shows)
    const double deg = std::clamp(r.straighten, -45.0, 45.0);
    const double s = straightenScale(w, h, deg);
    QTransform rot;     // straightened → source
    rot.translate(w / 2, h / 2);
    rot.rotate(-deg);
    rot.scale(1 / s, 1 / s);
    rot.translate(-w / 2, -h / 2);
    QTransform leanT;   // leaned → straightened
    if (lean) {
        const double kv = std::clamp(r.leanV, -1.0, 1.0) * 0.3 * w / 2;   // + : the top drawn in (buildings tipping back)
        const double kh = std::clamp(r.leanH, -1.0, 1.0) * 0.3 * h / 2;   // + : the left drawn in
        QPolygonF quad;
        quad << QPointF(std::max(0.0, kv), std::max(0.0, kh))
             << QPointF(w - std::max(0.0, kv), std::max(0.0, -kh))
             << QPointF(w - std::max(0.0, -kv), h - std::max(0.0, -kh))
             << QPointF(std::max(0.0, -kv), h - std::max(0.0, kh));
        QPolygonF rect;
        rect << QPointF(0, 0) << QPointF(w, 0) << QPointF(w, h) << QPointF(0, h);
        QTransform::quadToQuad(rect, quad, leanT);
    }
    const QTransform M = QTransform::fromTranslate(crop.x() * w, crop.y() * h) * leanT * rot;
    const QSize outSize(std::max(1, int(std::lround(w * crop.width()))), std::max(1, int(std::lround(h * crop.height()))));
    QImage out(outSize, QImage::Format_ARGB32_Premultiplied);
    out.setColorSpace(src.colorSpace());
    const double m11 = M.m11(), m12 = M.m12(), m13 = M.m13(), m21 = M.m21(), m22 = M.m22(), m23 = M.m23(), m31 = M.m31(), m32 = M.m32(), m33 = M.m33();
    parallelRows(outSize.height(), [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
            const double py = y + 0.5;
            for (int x = 0; x < outSize.width(); ++x) {
                const double px = x + 0.5;
                double X = m11 * px + m21 * py + m31, Y = m12 * px + m22 * py + m32;
                const double Wd = m13 * px + m23 * py + m33;
                if (Wd != 1.0 && Wd != 0.0) { X /= Wd; Y /= Wd; }
                o[x] = sampleBilinear(src, X, Y);
            }
        }
    });
    return out;
}

QImage applyTone(const QImage &src, const Recipe &r)
{
    Recipe base = r;
    base.look.clear();
    QImage img = toneCore(src, base);
    if (!r.look.isEmpty() && r.look != QLatin1String("original") && r.lookStrength > 0) {
        const QImage looked = toneCore(img, lookRecipe(r.look));
        img = mixImages(img, looked, std::clamp(r.lookStrength, 0, 100) / 100.f);
    }
    return img;
}

QImage applyDetail(const QImage &srcIn, const Recipe &r)
{
    QImage img = premultiplied(srcIn);
    const int side = std::max(img.width(), img.height());
    if (r.noise > 0) img = denoise(img, std::clamp(r.noise, 0, 100) / 100.f);
    if (r.sharpen > 0) img = unsharp(img, std::clamp(r.sharpen, 0, 100) / 100.f * 1.6f, std::max(0.8f, side / 1800.f));
    if (r.vignette != 0) img = vignetted(img, std::clamp(r.vignette, -100, 100) / 100.f);
    return img;
}

QImage resized(const QImage &srcIn, QSize size, bool sharpest)
{
    const QImage src = premultiplied(srcIn);
    if (size.isEmpty() || size == src.size()) return src;
    if (size.width() >= src.width() && size.height() >= src.height()) return bicubicScaled(src, size);
    // Smaller: Qt's smooth scaling averages the area each new pixel covers
    QImage out = src.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    out.setColorSpace(src.colorSpace());
    if (sharpest) {
        const double ratio = double(src.width()) / size.width();
        if (ratio > 1.3) out = unsharp(out, 0.35f, 0.8f, 0.002f);
    }
    return out;
}

QImage render(const QImage &original, const Recipe &r, int maxSide)
{
    if (original.isNull()) return {};
    QImage img = premultiplied(original);
    if (maxSide > 0 && std::max(img.width(), img.height()) > maxSide) {
        const QSize sz = img.size().scaled(maxSide, maxSide, Qt::KeepAspectRatio);
        img = resized(img, sz, false);
    }
    if (!r.spots.isEmpty()) img = applyRetouch(img, r.spots);
    img = applyGeometry(img, r);
    img = applyTone(img, r);
    img = applyDetail(img, r);
    if (maxSide <= 0 && !r.resize.isEmpty()) img = resized(img, r.resize, r.sharpestResize);
    return img;
}

// ---- analysis ------------------------------------------------------------------------------------------

namespace
{
// Per-channel histograms of a picture, read every few pixels (about 300 000)
struct Hist {
    std::array<std::array<double, 256>, 4> c{};   // r g b light
    double n = 0;
};
Hist histOf(const QImage &imgIn)
{
    const QImage img = premultiplied(imgIn);
    Hist h;
    const qint64 px = qint64(img.width()) * img.height();
    const int step = std::max(1, int(std::sqrt(px / 300000.0)));
    for (int y = 0; y < img.height(); y += step) {
        const QRgb *s = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < img.width(); x += step) {
            const int a = qAlpha(s[x]);
            if (a < 16) continue;
            const QRgb u = a == 255 ? s[x] : qUnpremultiply(s[x]);
            h.c[0][qRed(u)] += 1; h.c[1][qGreen(u)] += 1; h.c[2][qBlue(u)] += 1;
            h.c[3][std::clamp(int(lumaOf(qRed(u), qGreen(u), qBlue(u)) + 0.5f), 0, 255)] += 1;
            h.n += 1;
        }
    }
    return h;
}
double percentile(const std::array<double, 256> &c, double n, double p)
{
    const double want = n * p;
    double acc = 0;
    for (int i = 0; i < 256; ++i) {
        acc += c[i];
        if (acc >= want) return i / 255.0;
    }
    return 1.0;
}
}

Recipe autoEnhance(const QImage &picture, int amount)
{
    Recipe r;
    const Hist h = histOf(picture);
    if (h.n < 16) return r;
    const double a = std::clamp(amount, 0, 100) / 100.0;
    const double loL = percentile(h.c[3], h.n, 0.005), hiL = percentile(h.c[3], h.n, 0.995);
    const double midL = (loL + hiL) / 2, spreadL = std::max(0.02, hiL - loL);
    QList<QPointF> *curves[3] = {&r.curveR, &r.curveG, &r.curveB};
    for (int c = 0; c < 3; ++c) {
        // Levels per channel make a neutral picture; how far a channel's middle and spread may
        // differ from the light's is limited, so a picture that is meant to be warm stays warm
        const double lo0 = percentile(h.c[c], h.n, 0.005), hi0 = percentile(h.c[c], h.n, 0.995);
        const double mid = midL + std::clamp((lo0 + hi0) / 2 - midL, -0.1, 0.1);
        const double spread = spreadL * std::clamp(std::max(0.02, hi0 - lo0) / spreadL, 0.7, 1.4);
        // Never stretched more than about three times (a nearly flat picture stays calm);
        // widened round its own middle, so the channels stay level with each other
        const double sp = std::max(spread, 0.32);
        double lo = mid - sp / 2, hi = mid + sp / 2;
        if (lo < 0) { hi -= lo; lo = 0; }
        if (hi > 1) { lo -= hi - 1; hi = 1; }
        lo = std::max(0.0, lo) * a;
        hi = 1.0 - (1.0 - std::min(1.0, hi)) * a;
        if (lo > 0.004 || hi < 0.996) *curves[c] = {QPointF(lo, 0), QPointF(hi, 1)};
    }
    // Light: the middle of the picture after the levels
    const double mid = percentile(h.c[3], h.n, 0.5);
    const double midAfter = std::clamp((mid - loL) / std::max(0.05, hiL - loL), 0.01, 0.99);
    if (midAfter < 0.32) r.exposure = std::clamp(std::log2(0.42 / midAfter) * 0.5, 0.0, 0.8) * a;
    else if (midAfter > 0.72) r.exposure = -std::clamp(std::log2(midAfter / 0.6) * 0.5, 0.0, 0.6) * a;
    r.exposure = std::round(r.exposure * 100) / 100;
    const double p25 = std::clamp((percentile(h.c[3], h.n, 0.25) - loL) / std::max(0.05, hiL - loL), 0.0, 1.0);
    const double p97 = std::clamp((percentile(h.c[3], h.n, 0.97) - loL) / std::max(0.05, hiL - loL), 0.0, 1.0);
    r.shadows = int(std::lround(std::clamp((0.22 - p25) * 140, 0.0, 30.0) * a));
    r.highlights = -int(std::lround(std::clamp((p97 - 0.9) * 300, 0.0, 30.0) * a));
    r.contrast = int(std::lround(8 * a));
    r.vibrance = int(std::lround(18 * a));
    return r;
}

void greyPoint(const QImage &pictureIn, QPointF at, int &warmth, int &tint)
{
    const QImage picture = premultiplied(pictureIn);
    const int cx = int(at.x() * picture.width()), cy = int(at.y() * picture.height());
    const int rad = std::max(2, std::max(picture.width(), picture.height()) / 400);
    double r = 0, g = 0, b = 0;
    int n = 0;
    const Gamma &G = gamma();
    for (int y = cy - rad; y <= cy + rad; ++y)
        for (int x = cx - rad; x <= cx + rad; ++x) {
            const QRgb p = pixelAt(picture, x, y);
            const QRgb u = qAlpha(p) == 255 ? p : qUnpremultiply(p);
            r += G.lin[qRed(u)]; g += G.lin[qGreen(u)]; b += G.lin[qBlue(u)];
            ++n;
        }
    r /= n; g /= n; b /= n;
    // Gains as toneParams() makes them (before normalising, which keeps the ratios):
    // R 1+kWarm·W+kTintRB·T, B 1-kWarm·W+kTintRB·T, G 1-kTint·T. Solve R·gR = B·gB for W,
    // then G·gG = (R·gR + B·gB)/2 for T; a few rounds settle the coupling.
    double W = 0, T = 0;
    for (int it = 0; it < 8; ++it) {
        W = std::clamp((b - r) * (1 + kTintRB * T) / (kWarm * (r + b) + 1e-9), -1.0, 1.0);
        const double avg = (r * (1 + kWarm * W + kTintRB * T) + b * (1 - kWarm * W + kTintRB * T)) / 2;
        // g(1 - kTint·T) = avg  →  T = (1 - avg/g) / kTint
        T = std::clamp((1 - avg / (g + 1e-9)) / kTint, -1.0, 1.0);
    }
    warmth = int(std::lround(W * 100));
    tint = int(std::lround(T * 100));
}

qreal levelAngle(const QImage &pictureIn)
{
    if (pictureIn.isNull()) return 0;
    const QImage picture = premultiplied(pictureIn);
    Plane L = lightPlane(picture, 900);
    gaussPlane(L, 0.8f);
    const int w = L.w, h = L.h;
    if (w < 16 || h < 16) return 0;
    // Sobel gradients; a strong edge's line runs across its gradient
    std::vector<float> mag(size_t(w) * h, 0.f), ang(size_t(w) * h, 0.f);
    std::vector<float> mags;
    mags.reserve(size_t(w) * h / 4);
    for (int y = 1; y < h - 1; ++y)
        for (int x = 1; x < w - 1; ++x) {
            const float gx = (L.at(x + 1, y - 1) + 2 * L.at(x + 1, y) + L.at(x + 1, y + 1)) - (L.at(x - 1, y - 1) + 2 * L.at(x - 1, y) + L.at(x - 1, y + 1));
            const float gy = (L.at(x - 1, y + 1) + 2 * L.at(x, y + 1) + L.at(x + 1, y + 1)) - (L.at(x - 1, y - 1) + 2 * L.at(x, y - 1) + L.at(x + 1, y - 1));
            const float m = std::sqrt(gx * gx + gy * gy);
            mag[size_t(y) * w + x] = m;
            // the line's direction, folded to -45..45 round level or upright
            float a = std::atan2(gy, gx) * 180.f / float(M_PI) + 90.f;
            a = std::fmod(a + 3600.f, 90.f);
            if (a >= 45.f) a -= 90.f;
            ang[size_t(y) * w + x] = a;
            if ((x + y) % 2 == 0) mags.push_back(m);
        }
    if (mags.empty()) return 0;
    std::nth_element(mags.begin(), mags.begin() + mags.size() * 9 / 10, mags.end());
    const float thr = std::max(0.04f, mags[mags.size() * 9 / 10]);
    // Orientation histogram, 0.05° buckets in -20..20, weighted by strength and by how
    // much each edge agrees with its neighbours along the line (long lines count more)
    const int nb = 801;
    std::vector<double> hist(nb, 0.0);
    for (int y = 2; y < h - 2; ++y)
        for (int x = 2; x < w - 2; ++x) {
            const float m = mag[size_t(y) * w + x];
            if (m < thr) continue;
            const float a = ang[size_t(y) * w + x];
            if (std::abs(a) > 20.f) continue;
            // neighbours a little way along the line with the same direction
            const float rad = a * float(M_PI) / 180.f;
            int agree = 0;
            for (int k : {-2, 2}) {
                // along the line: level lines go in x, upright lines in y (folded angle loses which;
                // test both and take the better)
                const int x1 = std::clamp(int(std::lround(x + k * std::cos(rad))), 0, w - 1), y1 = std::clamp(int(std::lround(y + k * std::sin(rad))), 0, h - 1);
                const int x2 = std::clamp(int(std::lround(x - k * std::sin(rad))), 0, w - 1), y2 = std::clamp(int(std::lround(y + k * std::cos(rad))), 0, h - 1);
                const bool a1 = mag[size_t(y1) * w + x1] >= thr * 0.7f && std::abs(ang[size_t(y1) * w + x1] - a) < 3.f;
                const bool a2 = mag[size_t(y2) * w + x2] >= thr * 0.7f && std::abs(ang[size_t(y2) * w + x2] - a) < 3.f;
                if (a1 || a2) ++agree;
            }
            if (agree < 2) continue;
            const double wgt = double(m) * m;
            const double pos = (a + 20.0) / 0.05;
            const int i0 = int(pos);
            const double f = pos - i0;
            if (i0 >= 0 && i0 < nb) hist[i0] += wgt * (1 - f);
            if (i0 + 1 >= 0 && i0 + 1 < nb) hist[i0 + 1] += wgt * f;
        }
    // Smooth (σ ≈ 0.25°) and find the peak
    std::vector<double> sm(nb, 0.0);
    const int kr = 15;
    std::vector<double> k(2 * kr + 1);
    for (int i = -kr; i <= kr; ++i) k[i + kr] = std::exp(-0.5 * (i * 0.05 / 0.25) * (i * 0.05 / 0.25));
    double total = 0;
    for (int i = 0; i < nb; ++i) {
        double s = 0;
        for (int j = -kr; j <= kr; ++j) {
            const int t = i + j;
            if (t >= 0 && t < nb) s += hist[t] * k[j + kr];
        }
        sm[i] = s;
        total += hist[i];
    }
    if (total <= 0) return 0;
    const int peak = int(std::max_element(sm.begin(), sm.end()) - sm.begin());
    // Is there a real peak? Compare with the spread-out average
    double avg = 0;
    for (double v : sm) avg += v;
    avg /= nb;
    if (sm[peak] < avg * 6) return 0;
    // Refine with a parabola through the peak
    double off = 0;
    if (peak > 0 && peak < nb - 1) {
        const double a = sm[peak - 1], b = sm[peak], c = sm[peak + 1];
        const double den = a - 2 * b + c;
        if (std::abs(den) > 1e-12) off = 0.5 * (a - c) / den;
    }
    const double angle = (peak + off) * 0.05 - 20.0;
    if (std::abs(angle) < 0.05) return 0;
    return std::clamp(-angle, -45.0, 45.0);
}

QList<qreal> histogram(const QImage &picture, int bins)
{
    bins = std::clamp(bins, 8, 256);
    const Hist h = histOf(picture);
    QList<qreal> out(4 * bins, 0.0);
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i < 256; ++i) out[c * bins + i * bins / 256] += h.c[c][i];
    const qreal mx = *std::max_element(out.begin(), out.end());
    if (mx > 0)
        for (qreal &v : out) v /= mx;
    return out;
}

// ---- looks ----------------------------------------------------------------------------------------------

QList<Look> looks()
{
    return {{"original", QObject::tr("Original")}, {"vivid", QObject::tr("Vivid")}, {"warm", QObject::tr("Warm")}, {"cool", QObject::tr("Cool")},
            {"matte", QObject::tr("Matte")}, {"faded", QObject::tr("Faded")}, {"steel", QObject::tr("Steel")}, {"ember", QObject::tr("Ember")},
            {"harbour", QObject::tr("Harbour")}, {"silver", QObject::tr("Silver")}, {"noir", QObject::tr("Noir")}, {"sepia", QObject::tr("Sepia")}};
}

Recipe lookRecipe(const QString &id)
{
    Recipe r;
    auto P = [](std::initializer_list<std::pair<double, double>> l) {
        QList<QPointF> p;
        for (auto &e : l) p << QPointF(e.first, e.second);
        return p;
    };
    if (id == "vivid") { r.contrast = 15; r.vibrance = 35; r.saturation = 10; }
    else if (id == "warm") { r.warmth = 25; r.tint = 5; r.vibrance = 10; }
    else if (id == "cool") { r.warmth = -25; r.tint = -3; r.contrast = 5; }
    else if (id == "matte") { r.curve = P({{0, 0.08}, {0.25, 0.27}, {0.75, 0.76}, {1, 0.95}}); r.saturation = -10; r.contrast = -5; }
    else if (id == "faded") { r.curve = P({{0, 0.12}, {0.5, 0.53}, {1, 0.92}}); r.saturation = -30; r.warmth = 8; }
    else if (id == "steel") { r.saturation = -55; r.warmth = -15; r.contrast = 15; r.curveB = P({{0, 0.03}, {1, 1}}); }
    else if (id == "ember") {
        r.warmth = 30; r.contrast = 20; r.saturation = 15;
        r.curveR = P({{0, 0}, {0.5, 0.56}, {1, 1}});
        r.curveB = P({{0, 0}, {0.5, 0.44}, {1, 0.95}});
    } else if (id == "harbour") {
        // teal shadows, warm light
        r.contrast = 12; r.vibrance = 15;
        r.curveR = P({{0, 0}, {0.25, 0.21}, {0.75, 0.8}, {1, 1}});
        r.curveG = P({{0, 0.01}, {0.5, 0.51}, {1, 1}});
        r.curveB = P({{0, 0.05}, {0.25, 0.31}, {0.75, 0.7}, {1, 0.94}});
    } else if (id == "silver") { r.saturation = -100; r.contrast = 10; }
    else if (id == "noir") { r.saturation = -100; r.contrast = 40; r.blacks = -15; r.curve = P({{0, 0}, {0.3, 0.22}, {0.7, 0.8}, {1, 1}}); }
    else if (id == "sepia") {
        r.saturation = -100; r.contrast = 5;
        r.curveR = P({{0, 0.05}, {0.5, 0.58}, {1, 1}});
        r.curveG = P({{0, 0.02}, {0.5, 0.5}, {1, 0.97}});
        r.curveB = P({{0, 0}, {0.5, 0.38}, {1, 0.84}});
    }
    return r;
}

QImage lookTile(const QImage &small, const QString &id)
{
    if (id.isEmpty() || id == QLatin1String("original")) return premultiplied(small);
    return toneCore(small, lookRecipe(id));
}
}
