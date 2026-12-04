#pragma once
// Paint's pixel work, kept apart from the document so the self-test can check
// it pixel by pixel: how a layer mixes with the layers below (the eight blend
// modes), flood fills and the magic wand, soft edges, adjustments, filters
// and the histogram. Pictures are QImage::Format_ARGB32_Premultiplied; masks
// (selections, strokes) are Format_Alpha8, 255 = all of it.
#include <QColor>
#include <QImage>
#include <QList>
#include <QPoint>
#include <QRect>
#include <QString>

namespace Paint
{
// ---- blend modes ---------------------------------------------------------------------------
enum class Blend { Normal, Multiply, Screen, Overlay, Darken, Lighten, Colour, Add };

const QList<Blend> &allBlends();
QString blendId(Blend b);                         // normal, multiply … (settings, QML)
Blend blendFromId(const QString &id, bool *ok = nullptr);
QString blendOraOp(Blend b);                      // OpenRaster's composite-op: svg:src-over …
Blend blendFromOraOp(const QString &op);

// One pixel of `source` (premultiplied) at `opacity` over `backdrop` (premultiplied).
// The separable modes and Colour follow the W3C compositing rules; Colour is
// the source's hue and saturation with the backdrop's lightness.
QRgb blendPixel(QRgb backdrop, QRgb source, Blend mode, float opacity);
// The same for every pixel of `rect` (both pictures share coordinates)
void blendLayer(QImage &dst, const QImage &src, const QRect &rect, Blend mode, float opacity);

// ---- colours -----------------------------------------------------------------------------
QRgb unpremultiplied(QRgb p);
// Hue (degrees), saturation and lightness (0..1) and back, for adjustments
void rgbToHsl(float r, float g, float b, float &h, float &s, float &l);
void hslToRgb(float h, float s, float l, float &r, float &g, float &b);

// ---- masks -------------------------------------------------------------------------------
QImage emptyMask(QSize size);                     // all 0
QRect maskBounds(const QImage &mask);             // the pixels above 0; empty when none
// A soft edge: the mask blurred by about `radius` pixels (three box blurs)
QImage featherMask(const QImage &mask, int radius);
void invertMask(QImage &mask);

// The pixels a click at `seed` takes in. Tolerance is 0..100.
//   contiguous + spread: the magic wand. It spreads through gentle changes
//     (each pixel close to the neighbour it was reached from), so one click
//     takes a whole sky with its gradient and stops at the hills' edge.
//   contiguous, no spread: the fill bucket (close to the clicked colour).
//   not contiguous: the same colour anywhere (close to the clicked colour).
enum class Reach { Spread, Contiguous, Everywhere };
QImage floodMask(const QImage &picture, QPoint seed, int tolerance, Reach reach);

// ---- through a selection -----------------------------------------------------------------
// dst = mix(before, after, mask) in rect; a null mask means everywhere
void mixThroughMask(QImage &dst, const QImage &before, const QImage &after, const QImage &mask, const QRect &rect);

// ---- adjustments -------------------------------------------------------------------------
struct Adjust {
    int brightness = 0;       // -50..50
    int contrast = 0;         // -50..50
    int hue = 0;              // -180..180 degrees
    int saturation = 0;       // -100..100 (%)
    int black = 0;            // levels: 0..255
    int white = 255;
    double gamma = 1.0;       // 0.1..10, the middle handle
    bool isIdentity() const { return !brightness && !contrast && !hue && !saturation && black == 0 && white == 255 && qFuzzyCompare(gamma, 1.0); }
};
QImage adjusted(const QImage &src, const Adjust &a, const QRect &rect);   // rect only; the rest copied
// Luminance histogram of the visible pixels (weighted by alpha), `bins` buckets summing to 1
QList<qreal> histogram(const QImage &src, const QImage &mask, int bins);

// ---- filters -----------------------------------------------------------------------------
enum class Filter { Blur, Sharpen, Pixelate, Grain };
QString filterId(Filter f);
Filter filterFromId(const QString &id, bool *ok = nullptr);
// strength: blur radius (px), sharpen amount (%), pixelate block size (px),
// grain amount (0..100). `origin` lines the pixelate blocks up (a selection's corner).
QImage filtered(const QImage &src, Filter f, int strength, const QRect &rect, QPoint origin = QPoint());
QImage boxBlur(const QImage &src, int radius, const QRect &rect);   // premultiplied, three passes

// A see-through checkerboard under a picture (thumbnails, tiles)
void paintChecker(QImage &img, int square);
}
