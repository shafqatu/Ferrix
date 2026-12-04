#include "pixels.h"

#include <QPainter>
#include <algorithm>
#include <cmath>
#include <vector>

namespace Paint
{
// ---- blend modes ---------------------------------------------------------------------------

const QList<Blend> &allBlends()
{
    static const QList<Blend> list{Blend::Normal, Blend::Multiply, Blend::Screen, Blend::Overlay,
                                   Blend::Darken, Blend::Lighten, Blend::Colour, Blend::Add};
    return list;
}

namespace
{
struct BlendNames { Blend b; const char *id; const char *ora; };
const BlendNames kBlendNames[] = {
    {Blend::Normal, "normal", "svg:src-over"}, {Blend::Multiply, "multiply", "svg:multiply"},
    {Blend::Screen, "screen", "svg:screen"}, {Blend::Overlay, "overlay", "svg:overlay"},
    {Blend::Darken, "darken", "svg:darken"}, {Blend::Lighten, "lighten", "svg:lighten"},
    {Blend::Colour, "colour", "svg:color"}, {Blend::Add, "add", "svg:plus"},
};
}

QString blendId(Blend b)
{
    for (const auto &n : kBlendNames) if (n.b == b) return QString::fromLatin1(n.id);
    return QStringLiteral("normal");
}

Blend blendFromId(const QString &id, bool *ok)
{
    for (const auto &n : kBlendNames) {
        if (id == QLatin1String(n.id)) {
            if (ok) *ok = true;
            return n.b;
        }
    }
    if (ok) *ok = false;
    return Blend::Normal;
}

QString blendOraOp(Blend b)
{
    for (const auto &n : kBlendNames) if (n.b == b) return QString::fromLatin1(n.ora);
    return QStringLiteral("svg:src-over");
}

Blend blendFromOraOp(const QString &op)
{
    for (const auto &n : kBlendNames) if (op == QLatin1String(n.ora)) return n.b;
    // Other painting apps' names for the same thing
    if (op == QLatin1String("svg:add") || op == QLatin1String("krita:linear_dodge")) return Blend::Add;
    if (op == QLatin1String("svg:colour")) return Blend::Colour;
    return Blend::Normal;
}

namespace
{
inline float lum(float r, float g, float b) { return 0.3f * r + 0.59f * g + 0.11f * b; }

// W3C ClipColor and SetLum, for the Colour mode
inline void clipColour(float &r, float &g, float &b)
{
    const float l = lum(r, g, b);
    const float n = std::min({r, g, b}), x = std::max({r, g, b});
    if (n < 0) {
        const float k = l / (l - n);
        r = l + (r - l) * k; g = l + (g - l) * k; b = l + (b - l) * k;
    }
    if (x > 1) {
        const float k = (1 - l) / (x - l);
        r = l + (r - l) * k; g = l + (g - l) * k; b = l + (b - l) * k;
    }
}

inline void setLum(float &r, float &g, float &b, float l)
{
    const float d = l - lum(r, g, b);
    r += d; g += d; b += d;
    clipColour(r, g, b);
}

inline float separable(Blend mode, float cb, float cs)
{
    switch (mode) {
    case Blend::Multiply: return cb * cs;
    case Blend::Screen: return cb + cs - cb * cs;
    case Blend::Overlay:   // hard light with the layers swapped: the backdrop decides
        return cb <= 0.5f ? 2 * cb * cs : 1 - 2 * (1 - cb) * (1 - cs);
    case Blend::Darken: return std::min(cb, cs);
    case Blend::Lighten: return std::max(cb, cs);
    default: return cs;
    }
}

inline int toByte(float v) { return std::clamp(int(v * 255.f + 0.5f), 0, 255); }
}

QRgb blendPixel(QRgb b, QRgb s, Blend mode, float opacity)
{
    const int sa8 = qAlpha(s);
    if (sa8 == 0 || opacity <= 0) return b;
    if (mode == Blend::Normal && opacity >= 1 && sa8 == 255) return s;
    const float o = std::min(opacity, 1.f);
    const float sa = sa8 / 255.f * o;
    const float sr = qRed(s) / 255.f * o, sg = qGreen(s) / 255.f * o, sb = qBlue(s) / 255.f * o;
    const float ba = qAlpha(b) / 255.f;
    const float br = qRed(b) / 255.f, bg = qGreen(b) / 255.f, bb = qBlue(b) / 255.f;
    float r, g, bl, a;
    if (mode == Blend::Normal) {
        r = sr + br * (1 - sa); g = sg + bg * (1 - sa); bl = sb + bb * (1 - sa);
        a = sa + ba * (1 - sa);
    } else if (mode == Blend::Add) {
        r = std::min(1.f, sr + br); g = std::min(1.f, sg + bg); bl = std::min(1.f, sb + bb);
        a = std::min(1.f, sa + ba);
    } else {
        const float csr = sr / sa, csg = sg / sa, csb = sb / sa;
        const float cbr = ba > 0 ? br / ba : 0, cbg = ba > 0 ? bg / ba : 0, cbb = ba > 0 ? bb / ba : 0;
        float mr, mg, mb;
        if (mode == Blend::Colour) {
            mr = csr; mg = csg; mb = csb;
            setLum(mr, mg, mb, lum(cbr, cbg, cbb));
        } else {
            mr = separable(mode, cbr, csr); mg = separable(mode, cbg, csg); mb = separable(mode, cbb, csb);
        }
        r = sr * (1 - ba) + br * (1 - sa) + sa * ba * mr;
        g = sg * (1 - ba) + bg * (1 - sa) + sa * ba * mg;
        bl = sb * (1 - ba) + bb * (1 - sa) + sa * ba * mb;
        a = sa + ba - sa * ba;
    }
    const int a8 = toByte(a);
    return qRgba(std::min(toByte(r), a8), std::min(toByte(g), a8), std::min(toByte(bl), a8), a8);
}

void blendLayer(QImage &dst, const QImage &src, const QRect &rect, Blend mode, float opacity)
{
    const QRect r = rect & dst.rect() & src.rect();
    if (r.isEmpty() || opacity <= 0) return;
    for (int y = r.top(); y <= r.bottom(); ++y) {
        QRgb *d = reinterpret_cast<QRgb *>(dst.scanLine(y));
        const QRgb *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        for (int x = r.left(); x <= r.right(); ++x) {
            if (qAlpha(s[x]) == 0) continue;
            d[x] = blendPixel(d[x], s[x], mode, opacity);
        }
    }
}

// ---- colours -----------------------------------------------------------------------------

QRgb unpremultiplied(QRgb p)
{
    const int a = qAlpha(p);
    if (a == 0) return 0;
    if (a == 255) return p;
    return qRgba(std::min(255, (qRed(p) * 255 + a / 2) / a), std::min(255, (qGreen(p) * 255 + a / 2) / a),
                 std::min(255, (qBlue(p) * 255 + a / 2) / a), a);
}

void rgbToHsl(float r, float g, float b, float &h, float &s, float &l)
{
    const float mx = std::max({r, g, b}), mn = std::min({r, g, b});
    l = (mx + mn) / 2;
    if (mx - mn < 1e-6f) { h = 0; s = 0; return; }
    const float d = mx - mn;
    s = l > 0.5f ? d / (2 - mx - mn) : d / (mx + mn);
    if (mx == r) h = (g - b) / d + (g < b ? 6 : 0);
    else if (mx == g) h = (b - r) / d + 2;
    else h = (r - g) / d + 4;
    h *= 60;
}

namespace
{
inline float hueToRgb(float p, float q, float t)
{
    if (t < 0) t += 1;
    if (t > 1) t -= 1;
    if (t < 1.f / 6) return p + (q - p) * 6 * t;
    if (t < 0.5f) return q;
    if (t < 2.f / 3) return p + (q - p) * (2.f / 3 - t) * 6;
    return p;
}
}

void hslToRgb(float h, float s, float l, float &r, float &g, float &b)
{
    if (s <= 0) { r = g = b = l; return; }
    h = std::fmod(h, 360.f);
    if (h < 0) h += 360;
    const float q = l < 0.5f ? l * (1 + s) : l + s - l * s, p = 2 * l - q, t = h / 360;
    r = hueToRgb(p, q, t + 1.f / 3);
    g = hueToRgb(p, q, t);
    b = hueToRgb(p, q, t - 1.f / 3);
}

// ---- masks -------------------------------------------------------------------------------

QImage emptyMask(QSize size)
{
    QImage m(size, QImage::Format_Alpha8);
    m.fill(0);
    return m;
}

QRect maskBounds(const QImage &mask)
{
    if (mask.isNull()) return {};
    int x0 = mask.width(), y0 = mask.height(), x1 = -1, y1 = -1;
    for (int y = 0; y < mask.height(); ++y) {
        const uchar *m = mask.constScanLine(y);
        int first = -1, last = -1;
        for (int x = 0; x < mask.width(); ++x) {
            if (m[x]) { if (first < 0) first = x; last = x; }
        }
        if (first < 0) continue;
        x0 = std::min(x0, first); x1 = std::max(x1, last);
        y0 = std::min(y0, y); y1 = y;
    }
    if (x1 < 0) return {};
    return QRect(QPoint(x0, y0), QPoint(x1, y1));
}

namespace
{
// One box-blur pass of radius r along rows (horizontal) or columns, any channel count
void boxPass(const uchar *src, uchar *dst, int w, int h, int stride, int channels, int r, bool horizontal)
{
    const int n = horizontal ? w : h, lines = horizontal ? h : w;
    const int div = 2 * r + 1;
    std::vector<int> sum(channels);
    for (int line = 0; line < lines; ++line) {
        auto at = [&](int i, int c) -> int {
            i = std::clamp(i, 0, n - 1);
            const int x = horizontal ? i : line, y = horizontal ? line : i;
            return src[y * stride + x * channels + c];
        };
        for (int c = 0; c < channels; ++c) {
            int s = 0;
            for (int i = -r; i <= r; ++i) s += at(i, c);
            sum[c] = s;
        }
        for (int i = 0; i < n; ++i) {
            const int x = horizontal ? i : line, y = horizontal ? line : i;
            for (int c = 0; c < channels; ++c) {
                dst[y * stride + x * channels + c] = uchar((sum[c] + div / 2) / div);
                sum[c] += at(i + r + 1, c) - at(i - r, c);
            }
        }
    }
}

// Three box blurs of radius r over a whole picture (approximately Gaussian)
void blur3(QImage &img, int r, int channels)
{
    if (r <= 0) return;
    QImage tmp(img.size(), img.format());
    const int w = img.width(), h = img.height(), stride = img.bytesPerLine();
    for (int pass = 0; pass < 3; ++pass) {
        boxPass(img.constBits(), tmp.bits(), w, h, stride, channels, r, true);
        boxPass(tmp.constBits(), img.bits(), w, h, stride, channels, r, false);
    }
}
}

QImage featherMask(const QImage &mask, int radius)
{
    if (mask.isNull() || radius <= 0) return mask;
    QImage m = mask.copy();
    // Three box passes of half the radius soften the edge over about `radius` each side
    blur3(m, std::max(1, radius / 2), 1);
    return m;
}

void invertMask(QImage &mask)
{
    for (int y = 0; y < mask.height(); ++y) {
        uchar *m = mask.scanLine(y);
        for (int x = 0; x < mask.width(); ++x) m[x] = 255 - m[x];
    }
}

namespace
{
inline int pixelDistance(QRgb a, QRgb b)
{
    return std::max({std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)),
                     std::abs(qBlue(a) - qBlue(b)), std::abs(qAlpha(a) - qAlpha(b))});
}
}

QImage floodMask(const QImage &picture, QPoint seed, int tolerance, Reach reach)
{
    QImage mask = emptyMask(picture.size());
    if (!picture.rect().contains(seed)) return mask;
    const QImage img = picture.format() == QImage::Format_ARGB32_Premultiplied ? picture : picture.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const int w = img.width(), h = img.height();
    const QRgb seedPx = img.pixel(seed);
    tolerance = std::clamp(tolerance, 0, 100);
    auto px = [&](int x, int y) { return reinterpret_cast<const QRgb *>(img.constScanLine(y))[x]; };

    if (reach == Reach::Everywhere) {
        const int limit = tolerance * 255 / 100;
        for (int y = 0; y < h; ++y) {
            uchar *m = mask.scanLine(y);
            const QRgb *s = reinterpret_cast<const QRgb *>(img.constScanLine(y));
            for (int x = 0; x < w; ++x) m[x] = pixelDistance(s[x], seedPx) <= limit ? 255 : 0;
        }
        return mask;
    }

    // Breadth first from the seed. The wand compares each pixel with the one it
    // came from; the bucket compares with the clicked colour.
    const bool spread = reach == Reach::Spread;
    const int limit = spread ? (tolerance * 64 + 50) / 100 : tolerance * 255 / 100;
    std::vector<int> queue;
    queue.reserve(size_t(w) * 16);
    queue.push_back(seed.y() * w + seed.x());
    mask.scanLine(seed.y())[seed.x()] = 255;
    size_t head = 0;
    while (head < queue.size()) {
        const int i = queue[head++];
        const int x = i % w, y = i / w;
        const QRgb from = spread ? px(x, y) : seedPx;
        const int nx[4] = {x - 1, x + 1, x, x};
        const int ny[4] = {y, y, y - 1, y + 1};
        for (int k = 0; k < 4; ++k) {
            if (nx[k] < 0 || ny[k] < 0 || nx[k] >= w || ny[k] >= h) continue;
            uchar &m = mask.scanLine(ny[k])[nx[k]];
            if (m) continue;
            if (pixelDistance(px(nx[k], ny[k]), from) > limit) continue;
            m = 255;
            queue.push_back(ny[k] * w + nx[k]);
        }
    }
    return mask;
}

void mixThroughMask(QImage &dst, const QImage &before, const QImage &after, const QImage &mask, const QRect &rect)
{
    const QRect r = rect & dst.rect();
    for (int y = r.top(); y <= r.bottom(); ++y) {
        QRgb *d = reinterpret_cast<QRgb *>(dst.scanLine(y));
        const QRgb *b = reinterpret_cast<const QRgb *>(before.constScanLine(y));
        const QRgb *a = reinterpret_cast<const QRgb *>(after.constScanLine(y));
        const uchar *m = mask.isNull() ? nullptr : mask.constScanLine(y);
        for (int x = r.left(); x <= r.right(); ++x) {
            const int k = m ? m[x] : 255;
            if (k == 255) { d[x] = a[x]; continue; }
            if (k == 0) { d[x] = b[x]; continue; }
            auto mix = [k](int p, int q) { return p + ((q - p) * k + 127) / 255; };
            d[x] = qRgba(mix(qRed(b[x]), qRed(a[x])), mix(qGreen(b[x]), qGreen(a[x])), mix(qBlue(b[x]), qBlue(a[x])),
                         mix(qAlpha(b[x]), qAlpha(a[x])));
        }
    }
}

// ---- adjustments -------------------------------------------------------------------------

QImage adjusted(const QImage &src, const Adjust &a, const QRect &rect)
{
    QImage out = src.copy();
    const QRect r = rect & src.rect();
    const float black = a.black / 255.f, white = std::max(a.white, a.black + 1) / 255.f;
    const float invGamma = float(1.0 / std::clamp(a.gamma, 0.1, 10.0));
    const float bright = a.brightness / 100.f;
    const float contrast = std::pow(2.f, a.contrast / 25.f);
    const float sat = 1 + a.saturation / 100.f;
    const bool hsl = a.hue != 0 || a.saturation != 0;
    // A table for the per-channel steps (levels, brightness, contrast)
    uchar table[256];
    for (int i = 0; i < 256; ++i) {
        float v = std::clamp((i / 255.f - black) / (white - black), 0.f, 1.f);
        v = std::pow(v, invGamma);
        v += bright;
        v = (v - 0.5f) * contrast + 0.5f;
        table[i] = uchar(std::clamp(int(v * 255.f + 0.5f), 0, 255));
    }
    for (int y = r.top(); y <= r.bottom(); ++y) {
        QRgb *d = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = r.left(); x <= r.right(); ++x) {
            const QRgb p = unpremultiplied(d[x]);
            const int al = qAlpha(p);
            if (al == 0) continue;
            int R = table[qRed(p)], G = table[qGreen(p)], B = table[qBlue(p)];
            if (hsl) {
                float h, s, l, fr, fg, fb;
                rgbToHsl(R / 255.f, G / 255.f, B / 255.f, h, s, l);
                hslToRgb(h + a.hue, std::clamp(s * sat, 0.f, 1.f), l, fr, fg, fb);
                R = toByte(fr); G = toByte(fg); B = toByte(fb);
            }
            d[x] = qPremultiply(qRgba(R, G, B, al));
        }
    }
    return out;
}

QList<qreal> histogram(const QImage &src, const QImage &mask, int bins)
{
    QList<qreal> h(bins, 0.0);
    double total = 0;
    for (int y = 0; y < src.height(); ++y) {
        const QRgb *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        const uchar *m = mask.isNull() ? nullptr : mask.constScanLine(y);
        for (int x = 0; x < src.width(); ++x) {
            const double w = qAlpha(s[x]) / 255.0 * (m ? m[x] / 255.0 : 1.0);
            if (w <= 0) continue;
            const QRgb p = unpremultiplied(s[x]);
            const double l = (0.299 * qRed(p) + 0.587 * qGreen(p) + 0.114 * qBlue(p)) / 256.0;
            h[std::clamp(int(l * bins), 0, bins - 1)] += w;
            total += w;
        }
    }
    if (total > 0) for (qreal &v : h) v /= total;
    return h;
}

// ---- filters -----------------------------------------------------------------------------

QString filterId(Filter f)
{
    switch (f) {
    case Filter::Blur: return QStringLiteral("blur");
    case Filter::Sharpen: return QStringLiteral("sharpen");
    case Filter::Pixelate: return QStringLiteral("pixelate");
    case Filter::Grain: return QStringLiteral("grain");
    }
    return QStringLiteral("blur");
}

Filter filterFromId(const QString &id, bool *ok)
{
    if (ok) *ok = true;
    if (id == QLatin1String("sharpen")) return Filter::Sharpen;
    if (id == QLatin1String("pixelate")) return Filter::Pixelate;
    if (id == QLatin1String("grain")) return Filter::Grain;
    if (ok) *ok = id == QLatin1String("blur");
    return Filter::Blur;
}

QImage boxBlur(const QImage &src, int radius, const QRect &rect)
{
    QImage out = src.copy();
    if (radius <= 0) return out;
    // Blur a margin around the rect too, so its edge reads from real neighbours
    const int pad = radius * 3 + 2;
    const QRect area = rect.adjusted(-pad, -pad, pad, pad) & src.rect();
    QImage part = src.copy(area);
    blur3(part, radius, 4);
    const QRect r = rect & src.rect();
    for (int y = r.top(); y <= r.bottom(); ++y) {
        QRgb *d = reinterpret_cast<QRgb *>(out.scanLine(y));
        const QRgb *p = reinterpret_cast<const QRgb *>(part.constScanLine(y - area.top()));
        for (int x = r.left(); x <= r.right(); ++x) d[x] = p[x - area.left()];
    }
    return out;
}

namespace
{
// A fixed noise value in -1..1 for a pixel, the same each time
inline float noiseAt(int x, int y)
{
    quint32 n = quint32(x) * 374761393u + quint32(y) * 668265263u;
    n = (n ^ (n >> 13)) * 1274126177u;
    n ^= n >> 16;
    return (n & 0xFFFF) / 32767.5f - 1.f;
}
}

QImage filtered(const QImage &src, Filter f, int strength, const QRect &rect, QPoint origin)
{
    const QRect r = rect & src.rect();
    switch (f) {
    case Filter::Blur:
        return boxBlur(src, std::max(1, strength / 2), r);
    case Filter::Sharpen: {
        QImage out = src.copy();
        const QImage soft = boxBlur(src, 2, r);
        const float k = strength / 100.f;
        for (int y = r.top(); y <= r.bottom(); ++y) {
            QRgb *d = reinterpret_cast<QRgb *>(out.scanLine(y));
            const QRgb *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
            const QRgb *b = reinterpret_cast<const QRgb *>(soft.constScanLine(y));
            for (int x = r.left(); x <= r.right(); ++x) {
                const int a = qAlpha(s[x]);
                auto sharp = [&](int v, int bl) { return std::clamp(int(v + (v - bl) * k + 0.5f), 0, a); };
                d[x] = qRgba(sharp(qRed(s[x]), qRed(b[x])), sharp(qGreen(s[x]), qGreen(b[x])), sharp(qBlue(s[x]), qBlue(b[x])), a);
            }
        }
        return out;
    }
    case Filter::Pixelate: {
        QImage out = src.copy();
        const int block = std::max(1, strength);
        const int ox = ((origin.x() % block) + block) % block, oy = ((origin.y() % block) + block) % block;
        const int startX = r.left() - ((r.left() - ox) % block + block) % block;
        const int startY = r.top() - ((r.top() - oy) % block + block) % block;
        for (int by = startY; by <= r.bottom(); by += block) {
            for (int bx = startX; bx <= r.right(); bx += block) {
                const QRect cell = QRect(bx, by, block, block) & src.rect();
                if (cell.isEmpty()) continue;
                quint64 sr = 0, sg = 0, sb = 0, sa = 0;
                for (int y = cell.top(); y <= cell.bottom(); ++y) {
                    const QRgb *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
                    for (int x = cell.left(); x <= cell.right(); ++x) {
                        sr += qRed(s[x]); sg += qGreen(s[x]); sb += qBlue(s[x]); sa += qAlpha(s[x]);
                    }
                }
                const quint64 n = quint64(cell.width()) * cell.height();
                const QRgb avg = qRgba(int((sr + n / 2) / n), int((sg + n / 2) / n), int((sb + n / 2) / n), int((sa + n / 2) / n));
                const QRect put = cell & r;
                for (int y = put.top(); y <= put.bottom(); ++y) {
                    QRgb *d = reinterpret_cast<QRgb *>(out.scanLine(y));
                    for (int x = put.left(); x <= put.right(); ++x) d[x] = avg;
                }
            }
        }
        return out;
    }
    case Filter::Grain: {
        QImage out = src.copy();
        const float amount = std::clamp(strength, 0, 100) / 100.f * 70.f;
        for (int y = r.top(); y <= r.bottom(); ++y) {
            QRgb *d = reinterpret_cast<QRgb *>(out.scanLine(y));
            for (int x = r.left(); x <= r.right(); ++x) {
                const QRgb p = unpremultiplied(d[x]);
                if (qAlpha(p) == 0) continue;
                const int n = int(noiseAt(x, y) * amount);
                d[x] = qPremultiply(qRgba(std::clamp(qRed(p) + n, 0, 255), std::clamp(qGreen(p) + n, 0, 255),
                                          std::clamp(qBlue(p) + n, 0, 255), qAlpha(p)));
            }
        }
        return out;
    }
    }
    return src;
}

void paintChecker(QImage &img, int square)
{
    QPainter p(&img);
    p.fillRect(img.rect(), QColor(0xFF, 0xFF, 0xFF));
    for (int y = 0; y < img.height(); y += square)
        for (int x = (y / square) % 2 ? 0 : square; x < img.width(); x += 2 * square)
            p.fillRect(x, y, square, square, QColor(0xE5, 0xE7, 0xEB));
}
}
