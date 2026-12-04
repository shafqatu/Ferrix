// scanimaging-test: ScanImaging on made-up pictures whose answers are known.
//   - pages of print (bars like words, and real type) turned by known angles
//   - a blank page, a photo-like gradient, a picture with texture and no text
//   - photos, a card and a long receipt on a light (lid closed) and a dark
//     (lid open) glass, a photo that comes apart in two, and their cut-outs
//     from a scan three times the size
//   - a single sheet on the glass, where auto-crop must find it or say no
//   - a page photographed in perspective on wood (with shadows), on a dark
//     desk, on a bedsheet and held in a hand
//   - a page bowed by a known displacement
//   - the four looks on an unevenly lit page, blank backs
//   - timings on a 2480x3508 page and a 4032x3024 photo
// PNGs of the inputs and results go to the folder given (default ./out).
// Run: scanimaging-test [out folder]
#include "scanimaging.h"

#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QTransform>

#include <cmath>
#include <cstdio>
#include <functional>
#include <optional>
#include <vector>

using namespace ScanImaging;

namespace
{
constexpr double kPi = 3.14159265358979323846;
QString outDir = "out";
int failures = 0, passes = 0;

void check(bool ok, const QString &what)
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    std::fflush(stdout);
    ok ? ++passes : ++failures;
}
void note(const QString &what)
{
    std::printf("      %s\n", qPrintable(what));
    std::fflush(stdout);
}
void section(const char *title)
{
    std::printf("\n== %s\n", title);
    std::fflush(stdout);
}

void save(const QImage &img, const QString &name)
{
    if (img.isNull()) return;
    QImage small = img;
    const int longest = std::max(img.width(), img.height());
    if (longest > 1400) small = img.scaled(img.size() * (1400.0 / longest), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    small.save(outDir + "/" + name + ".png");
}

struct Rng
{
    quint64 s;
    explicit Rng(quint64 seed) : s(seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull) {}
    quint64 next()
    {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        return s;
    }
    double uniform() { return double(next() >> 11) / double(1ull << 53); }
    double between(double a, double b) { return a + (b - a) * uniform(); }
    double normal()
    {
        const double u = std::max(1e-12, uniform()), v = uniform();
        return std::sqrt(-2 * std::log(u)) * std::cos(2 * kPi * v);
    }
};

int clamp255(double v) { return int(std::clamp(std::lround(v), 0L, 255L)); }

void addNoise(QImage &img, double sigma, quint64 seed)
{
    Rng rng(seed);
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const double n = rng.normal() * sigma;  // the same for the three channels, like a sensor's luminance noise
            line[x] = qRgb(clamp255(qRed(line[x]) + n + rng.normal() * sigma * 0.3),
                           clamp255(qGreen(line[x]) + n + rng.normal() * sigma * 0.3),
                           clamp255(qBlue(line[x]) + n + rng.normal() * sigma * 0.3));
        }
    }
}

// A 3x3 mean: the softness of a scanner's or a phone's optics.
QImage softened(const QImage &img)
{
    QImage out(img.size(), QImage::Format_RGB32);
    const int w = img.width(), h = img.height();
    for (int y = 0; y < h; ++y) {
        auto *o = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            int r = 0, g = 0, b = 0;
            for (int dy = -1; dy <= 1; ++dy) {
                const auto *line = reinterpret_cast<const QRgb *>(img.constScanLine(std::clamp(y + dy, 0, h - 1)));
                for (int dx = -1; dx <= 1; ++dx) {
                    const QRgb c = line[std::clamp(x + dx, 0, w - 1)];
                    r += qRed(c);
                    g += qGreen(c);
                    b += qBlue(c);
                }
            }
            o[x] = qRgb(r / 9, g / 9, b / 9);
        }
    }
    return out;
}

// Grey levels blurred by repeated box means (about a Gaussian).
std::vector<float> blurred(std::vector<float> v, int w, int h, int r, int passes)
{
    std::vector<float> tmp(v.size());
    for (int p = 0; p < passes; ++p) {
        for (int y = 0; y < h; ++y) {
            double sum = 0;
            for (int i = -r; i <= r; ++i) sum += v[size_t(y * w + std::clamp(i, 0, w - 1))];
            for (int x = 0; x < w; ++x) {
                tmp[size_t(y * w + x)] = float(sum / (2 * r + 1));
                sum += v[size_t(y * w + std::min(x + r + 1, w - 1))] - v[size_t(y * w + std::max(x - r, 0))];
            }
        }
        for (int x = 0; x < w; ++x) {
            double sum = 0;
            for (int i = -r; i <= r; ++i) sum += tmp[size_t(std::clamp(i, 0, h - 1) * w + x)];
            for (int y = 0; y < h; ++y) {
                v[size_t(y * w + x)] = float(sum / (2 * r + 1));
                sum += tmp[size_t(std::min(y + r + 1, h - 1) * w + x)] - tmp[size_t(std::max(y - r, 0) * w + x)];
            }
        }
    }
    return v;
}

// ---------------------------------------------------------------- pages

QString word(Rng &rng)
{
    static const char *syllables[] = {"ka", "lo", "mer", "ti", "sa", "ven", "dor", "pi", "lu", "an",
                                      "es", "tra", "mo", "ne", "ri", "cul", "ba", "fe", "go", "quin"};
    QString w;
    const int n = 1 + int(rng.next() % 4);
    for (int i = 0; i < n; ++i) w += syllables[rng.next() % 20];
    if (rng.uniform() < 0.1) w[0] = w[0].toUpper();
    if (rng.uniform() < 0.08) w += ",";
    return w;
}

struct PageLayout
{
    double pitch = 0;  // the distance between lines of print
};

// A page of print in the painter's current frame: a heading and paragraphs,
// in real type (DejaVu) or as bars the size of words.
PageLayout drawPage(QPainter &p, QSizeF size, quint64 seed, bool type, QColor ink = QColor(25, 25, 28))
{
    Rng rng(seed);
    const double w = size.width(), h = size.height();
    const double left = 0.1 * w, right = 0.9 * w;
    double y = 0.08 * h;
    PageLayout layout;
    if (type) {
        QFont heading("DejaVu Sans");
        heading.setPixelSize(std::max(6, int(h / 38)));
        heading.setBold(true);
        p.setFont(heading);
        p.setPen(ink);
        p.drawText(QPointF(left, y + h / 38), "Statement of " + word(rng) + " " + word(rng));
        y += h / 38 * 2.2;
        QFont body("DejaVu Serif");
        const double px = h / 66;
        body.setPixelSize(std::max(5, int(px)));
        p.setFont(body);
        const QFontMetricsF fm(body);
        layout.pitch = px * 1.45;
        int inParagraph = 0, target = 5 + int(rng.next() % 5);
        while (y + layout.pitch < 0.93 * h) {
            const double limit = (inParagraph + 1 == target) ? (right - left) * rng.between(0.3, 0.8) : right - left;
            QString line;
            for (;;) {
                const QString next = word(rng);
                const QString trial = line.isEmpty() ? next : line + " " + next;
                if (fm.horizontalAdvance(trial) > limit) break;
                line = trial;
            }
            p.drawText(QPointF(left, y + px), line);
            y += layout.pitch;
            if (++inParagraph == target) {
                y += layout.pitch * 0.6;
                inParagraph = 0;
                target = 5 + int(rng.next() % 5);
            }
        }
    } else {
        layout.pitch = h / 45;
        const double bar = 0.32 * layout.pitch;
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawRect(QRectF(left, y, 0.45 * w, 0.6 * layout.pitch));
        y += 2 * layout.pitch;
        int inParagraph = 0, target = 5 + int(rng.next() % 5);
        while (y + layout.pitch < 0.93 * h) {
            const double end = (inParagraph + 1 == target) ? left + (right - left) * rng.between(0.3, 0.8) : right;
            for (double x = left; x < end;) {
                const double len = std::min(end - x, w * rng.between(0.03, 0.12));
                if (len > 0.01 * w) p.drawRect(QRectF(x, y, len, bar));
                x += len + 0.012 * w;
            }
            y += layout.pitch;
            if (++inParagraph == target) {
                y += layout.pitch * 0.6;
                inParagraph = 0;
                target = 5 + int(rng.next() % 5);
            }
        }
    }
    return layout;
}

const QColor paperColour(250, 249, 246);

// A scanned page: print turned by `degrees` (anticlockwise as seen) on paper, a little noise.
QImage textPage(QSize size, quint64 seed, bool type, double degrees = 0, PageLayout *layout = nullptr)
{
    QImage img(size, QImage::Format_RGB32);
    img.fill(paperColour);
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::TextAntialiasing);
        p.translate(size.width() / 2.0, size.height() / 2.0);
        p.rotate(-degrees);
        p.translate(-size.width() / 2.0, -size.height() / 2.0);
        const PageLayout l = drawPage(p, size, seed, type);
        if (layout) *layout = l;
    }
    addNoise(img, 3, seed + 7);
    return img;
}

// ---------------------------------------------------------------- glass

QImage photoArt(QSize s, quint64 seed, bool band = false, QColor bandColour = {})
{
    Rng rng(seed);
    QImage img(s, QImage::Format_RGB32);
    const double w = s.width(), h = s.height();
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient sky(0, 0, 0, h * 0.6);
    sky.setColorAt(0, QColor(55, 110, 190));
    sky.setColorAt(1, QColor(160, 195, 225));
    p.fillRect(QRectF(0, 0, w, h * 0.6), sky);
    QLinearGradient ground(0, h * 0.6, 0, h);
    ground.setColorAt(0, QColor(90, 140, 60));
    ground.setColorAt(1, QColor(60, 90, 40));
    p.fillRect(QRectF(0, h * 0.6, w, h * 0.4), ground);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(250, 215, 110));
    p.drawEllipse(QPointF(0.75 * w, 0.2 * h), 0.07 * w, 0.07 * w);
    for (int i = 0; i < 7; ++i) {
        p.setBrush(QColor::fromHsv(int(rng.next() % 360), 120 + int(rng.next() % 120), 90 + int(rng.next() % 140)));
        const QRectF r(rng.between(0.05, 0.85) * w, rng.between(0.45, 0.85) * h, rng.between(0.05, 0.15) * w,
                       rng.between(0.08, 0.2) * h);
        if (i % 2) p.drawEllipse(r);
        else p.drawRect(r);
    }
    if (band) p.fillRect(QRectF(0, 0.38 * h, w, 0.2 * h), bandColour);
    // The marker that says which way up the photo is: red, at its top left.
    p.setBrush(QColor(215, 25, 30));
    const double m = 0.12 * std::min(w, h);
    p.drawRect(QRectF(0.04 * w, 0.04 * h, m, m));
    return img;
}

// A print with a white border, the hard case on a white lid.
QImage borderedPhotoArt(QSize s, quint64 seed)
{
    QImage img(s, QImage::Format_RGB32);
    img.fill(QColor(248, 248, 246));
    QPainter p(&img);
    const int m = int(0.05 * std::min(s.width(), s.height()));
    p.drawImage(QRect(m, m, s.width() - 2 * m, s.height() - 2 * m), photoArt(QSize(s.width() - 2 * m, s.height() - 2 * m), seed));
    return img;
}

// A photo taken at night: mostly near-black.
QImage nightArt(QSize s, quint64 seed)
{
    Rng rng(seed);
    QImage img(s, QImage::Format_RGB32);
    img.fill(QColor(14, 16, 26));
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    for (int i = 0; i < 30; ++i) {
        p.setBrush(QColor(250, 230, 150));
        p.drawEllipse(QPointF(rng.uniform() * s.width(), rng.uniform() * s.height() * 0.6), 2.5, 2.5);
    }
    p.setBrush(QColor(40, 40, 60));
    p.drawRect(QRectF(0, 0.7 * s.height(), s.width(), 0.3 * s.height()));
    p.setBrush(QColor(215, 25, 30));
    const double m = 0.12 * std::min(s.width(), s.height());
    p.drawRect(QRectF(0.04 * s.width(), 0.04 * s.height(), m, m));
    return img;
}

QImage receiptArt(QSize s, quint64 seed)
{
    Rng rng(seed);
    QImage img(s, QImage::Format_RGB32);
    img.fill(QColor(251, 250, 247));
    const double w = s.width(), h = s.height();
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(60, 60, 64));
    const double pitch = h / 40;
    p.drawRect(QRectF(0.25 * w, 0.03 * h, 0.5 * w, 0.5 * pitch));
    for (double y = 0.08 * h; y < 0.8 * h; y += pitch) {
        p.drawRect(QRectF(0.08 * w, y, rng.between(0.3, 0.6) * w, 0.3 * pitch));
        p.drawRect(QRectF(0.75 * w, y, 0.17 * w, 0.3 * pitch));
    }
    for (double x = 0.15 * w; x < 0.85 * w; x += rng.between(0.008, 0.03) * w)
        p.drawRect(QRectF(x, 0.86 * h, rng.between(0.004, 0.012) * w, 0.08 * h));
    p.setBrush(QColor(215, 25, 30));
    p.drawRect(QRectF(0.04 * w, 0.01 * h, 0.08 * w, 0.08 * w));
    return img;
}

QImage cardArt(QSize s, quint64 seed)
{
    Rng rng(seed);
    QImage img(s, QImage::Format_RGB32);
    img.fill(QColor(30, 62, 125));
    const double w = s.width(), h = s.height();
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(220, 225, 235));
    for (int i = 0; i < 4; ++i) p.drawRect(QRectF(0.35 * w, (0.3 + 0.12 * i) * h, rng.between(0.3, 0.55) * w, 0.05 * h));
    p.setBrush(QColor(200, 170, 90));
    p.drawRoundedRect(QRectF(0.08 * w, 0.4 * h, 0.18 * w, 0.22 * h), 6, 6);
    p.setBrush(QColor(215, 25, 30));
    p.drawRect(QRectF(0.04 * w, 0.05 * h, 0.1 * h, 0.1 * h));
    return img;
}

QImage sheetArt(QSize s, quint64 seed, QColor paper = paperColour)
{
    QImage img(s, QImage::Format_RGB32);
    img.fill(paper);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    drawPage(p, s, seed, true);
    return img;
}

// The lid's own colour (without noise): lit unevenly, darker towards the hinge.
QColor lidColour(QSizeF glass, QPointF at, bool even)
{
    if (even) return QColor(236, 236, 234);
    const double u = at.x() / glass.width(), v = at.y() / glass.height();
    const double l = 238 - 12 * (1 - u) * (1 - u) - 5 * v;
    return QColor(clamp255(l), clamp255(l), clamp255(l - 2));
}

struct Placed
{
    QPointF centre;    // preview pixels
    QSizeF size;       // preview pixels
    double clockwise;  // degrees, as QPainter turns
    std::function<QImage(QSize)> art;
    bool edgeShadow = false;
    // Where its art has the red marker that says which way up it is.
    std::function<QRectF(QSizeF)> marker = [](QSizeF s) {
        const double m = 0.12 * std::min(s.width(), s.height());
        return QRectF(0.04 * s.width(), 0.04 * s.height(), m, m);
    };
};

QRectF receiptMarker(QSizeF s) { return QRectF(0.04 * s.width(), 0.01 * s.height(), 0.08 * s.width(), 0.08 * s.width()); }
QRectF cardMarker(QSizeF s) { return QRectF(0.04 * s.width(), 0.05 * s.height(), 0.1 * s.height(), 0.1 * s.height()); }

// The whole glass, as a scanner previews it (scale 1) or scans it (scale 3).
QImage glassScene(QSize preview, bool lid, const std::vector<Placed> &items, double scale, quint64 seed,
                  bool evenLid = false, bool frame = true)
{
    const QSize size(int(preview.width() * scale), int(preview.height() * scale));
    QImage img(size, QImage::Format_RGB32);
    for (int y = 0; y < size.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < size.width(); ++x) {
            const QPointF at((x + 0.5) / scale, (y + 0.5) / scale);
            if (lid) {
                line[x] = lidColour(preview, at, evenLid).rgb();
            } else {
                // The lid open: a dark room with a lamp somewhere off to one side.
                const double d = std::hypot(at.x() / preview.width() - 0.9, at.y() / preview.height() + 0.1);
                const double l = 18 + 26 * std::exp(-d * d * 3);
                line[x] = qRgb(clamp255(l), clamp255(l), clamp255(l + 3));
            }
        }
    }
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    if (frame && lid) {
        // The glass's edge: a grey strip along the top and the right.
        p.fillRect(QRectF(0, 0, size.width(), 0.006 * size.height()), QColor(120, 120, 124));
        p.fillRect(QRectF(size.width() - 0.005 * size.width(), 0, 0.005 * size.width(), size.height()),
                   QColor(150, 150, 152));
    }
    for (const Placed &item : items) {
        p.save();
        p.translate(item.centre * scale);
        p.rotate(item.clockwise);
        const QRectF r(-item.size.width() * scale / 2, -item.size.height() * scale / 2, item.size.width() * scale,
                       item.size.height() * scale);
        if (item.edgeShadow && lid) {
            // The lamp's shadow along the far edges of a sheet.
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 80));
            p.drawRect(r.translated(1.3 * scale, 1.3 * scale));
        }
        p.drawImage(r, item.art(QSize(int(item.size.width() * 3), int(item.size.height() * 3))));
        p.restore();
    }
    // Dust, and a hair.
    Rng rng(seed);
    p.setPen(Qt::NoPen);
    for (int i = 0; i < 12; ++i) {
        p.setBrush(lid ? QColor(90, 90, 90) : QColor(170, 170, 170));
        p.drawEllipse(QPointF(rng.uniform() * size.width(), rng.uniform() * size.height()), 0.8 * scale, 0.8 * scale);
    }
    QPainterPath hair;
    hair.moveTo(0.82 * size.width(), 0.55 * size.height());
    hair.cubicTo(0.86 * size.width(), 0.58 * size.height(), 0.84 * size.width(), 0.62 * size.height(),
                 0.88 * size.width(), 0.66 * size.height());
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(lid ? QColor(70, 60, 50) : QColor(160, 150, 140), 0.7 * scale));
    p.drawPath(hair);
    p.end();
    addNoise(img, lid ? 2 : 3, seed + 3);
    return img;
}

// The picture as a scanner's or a phone's JPEG brings it: blocks and ringing.
QImage jpegged(const QImage &img, int quality)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    img.save(&buffer, "JPEG", quality);
    QImage out;
    out.loadFromData(bytes, "JPEG");
    return out.convertToFormat(QImage::Format_RGB32);
}

QImage withOutlines(const QImage &img, const std::vector<QPolygonF> &found, const std::vector<QPolygonF> &truth = {})
{
    QImage out = img.convertToFormat(QImage::Format_RGB32);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    const double pen = std::max(2.0, std::max(img.width(), img.height()) / 400.0);
    for (const QPolygonF &t : truth) {
        p.setPen(QPen(QColor(230, 40, 40), pen, Qt::DashLine));
        p.drawPolygon(t);
    }
    int n = 1;
    for (const QPolygonF &f : found) {
        p.setPen(QPen(QColor(20, 200, 60), pen));
        p.drawPolygon(f);
        p.setBrush(QColor(20, 200, 60));
        p.drawEllipse(f[0], pen * 3, pen * 3);  // the top-left corner
        p.setBrush(Qt::NoBrush);
        QFont font("DejaVu Sans");
        font.setPixelSize(int(pen * 10));
        font.setBold(true);
        p.setFont(font);
        p.drawText(f.boundingRect().center(), QString::number(n++));
    }
    return out;
}

QPolygonF expectedCorners(const Placed &item)
{
    QTransform t;
    t.translate(item.centre.x(), item.centre.y());
    t.rotate(item.clockwise);
    const double w = item.size.width() / 2, h = item.size.height() / 2;
    return QPolygonF{t.map(QPointF(-w, -h)), t.map(QPointF(w, -h)), t.map(QPointF(w, h)), t.map(QPointF(-w, h))};
}

double worstCornerError(const QPolygonF &a, const QPolygonF &b)
{
    double worst = 0;
    for (int i = 0; i < 4; ++i) worst = std::max(worst, std::hypot(a[i].x() - b[i].x(), a[i].y() - b[i].y()));
    return worst;
}

// The mean colour of a small square of a picture.
QColor meanColour(const QImage &img, QRectF area)
{
    const QRect r = area.toAlignedRect().intersected(img.rect());
    double R = 0, G = 0, B = 0;
    int n = 0;
    for (int y = r.top(); y <= r.bottom(); ++y)
        for (int x = r.left(); x <= r.right(); ++x) {
            const QRgb c = img.pixel(x, y);
            R += qRed(c);
            G += qGreen(c);
            B += qBlue(c);
            ++n;
        }
    if (!n) return {};
    return QColor(int(R / n), int(G / n), int(B / n));
}

void checkItems(const QString &name, const QImage &preview, const std::vector<Placed> &placed,
                const QList<Item> &found)
{
    std::vector<QPolygonF> truth, got;
    for (const Placed &p : placed) truth.push_back(expectedCorners(p));
    for (const Item &i : found) got.push_back(i.corners);
    save(withOutlines(preview, got, truth), name + "-found");
    check(found.size() == int(placed.size()),
          QString("%1: %2 items found, %3 laid down").arg(name).arg(found.size()).arg(placed.size()));
    if (found.size() != int(placed.size())) return;
    const double diag = std::hypot(preview.width(), preview.height());
    for (size_t k = 0; k < placed.size(); ++k) {
        const Item &i = found[qsizetype(k)];
        const Placed &p = placed[k];
        const double angle = std::abs(i.degrees - p.clockwise);
        const double centre = std::hypot(i.centre.x() - p.centre.x(), i.centre.y() - p.centre.y());
        const double size = std::max(std::abs(i.size.width() - p.size.width()), std::abs(i.size.height() - p.size.height()));
        const double corners = worstCornerError(i.corners, expectedCorners(p));
        check(angle <= 1 && centre <= 0.01 * diag && size <= 0.02 * std::max(p.size.width(), p.size.height()) + 3,
              QString("%1 item %2 (in reading order): turn %3 (laid %4, error %5 deg), centre off %6 px, size %7x%8 "
                      "(laid %9x%10), corners within %11 px (%12% of the diagonal)")
                  .arg(name)
                  .arg(k + 1)
                  .arg(i.degrees, 0, 'f', 2)
                  .arg(p.clockwise, 0, 'f', 1)
                  .arg(angle, 0, 'f', 2)
                  .arg(centre, 0, 'f', 1)
                  .arg(i.size.width(), 0, 'f', 0)
                  .arg(i.size.height(), 0, 'f', 0)
                  .arg(p.size.width(), 0, 'f', 0)
                  .arg(p.size.height(), 0, 'f', 0)
                  .arg(corners, 0, 'f', 1)
                  .arg(100 * corners / diag, 0, 'f', 2));
    }
}

// ---------------------------------------------------------------- photos

struct PhotoScene
{
    QImage photo;
    QPolygonF corners;  // TL, TR, BR, BL of the page in the photo
    QImage flat;        // the page as printed
};

// The page's corners as a phone at `distance` metres sees an A4 sheet turned
// in its own plane by `turn`, tipped back by `tiltX` and sideways by `tiltY`.
QPolygonF pageInView(QSize photo, double tiltX, double tiltY, double turn, double distance, QPointF offset)
{
    const double f = 0.8 * std::max(photo.width(), photo.height());
    const QPointF c(photo.width() / 2.0, photo.height() / 2.0);
    const double a = turn * kPi / 180, bx = tiltX * kPi / 180, by = tiltY * kPi / 180;
    QPolygonF out;
    for (const QPointF &corner : {QPointF(-0.105, -0.1485), QPointF(0.105, -0.1485), QPointF(0.105, 0.1485),
                                  QPointF(-0.105, 0.1485)}) {
        double x = corner.x() * std::cos(a) - corner.y() * std::sin(a);
        double y = corner.x() * std::sin(a) + corner.y() * std::cos(a);
        double z = 0;
        const double y2 = y * std::cos(bx) - z * std::sin(bx), z2 = y * std::sin(bx) + z * std::cos(bx);
        y = y2;
        z = z2;
        const double x3 = x * std::cos(by) + z * std::sin(by), z3 = -x * std::sin(by) + z * std::cos(by);
        x = x3 + offset.x();
        z = z3 + distance;
        y += offset.y();
        out << QPointF(f * x / z + c.x(), f * y / z + c.y());
    }
    return out;
}

enum class Surface { Wood, DarkDesk, Bedsheet, Hand };

QImage surfaceImage(QSize size, Surface surface, quint64 seed)
{
    Rng rng(seed);
    QImage img(size, QImage::Format_RGB32);
    const double w = size.width(), h = size.height();
    const double phase = rng.between(0, 6);
    for (int y = 0; y < size.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < size.width(); ++x) {
            const double u = x / w, v = y / h;
            double r = 0, g = 0, b = 0;
            switch (surface) {
            case Surface::Wood: {
                const double plank = std::floor(u * 5 + 0.3 * std::sin(v * 2));
                const double t = x * 0.9 + 25 * std::sin(y * 0.004 * (1600 / h) + 1.3 + plank) + 12 * std::sin(y * 0.013 * (1600 / h));
                const double grain = 0.5 + 0.5 * std::sin(t * 0.08 * (1600 / w) + 2 * std::sin(t * 0.011 * (1600 / w) + phase + plank));
                const double seam = std::abs(std::fmod(u * 5 + 0.3 * std::sin(v * 2), 1.0)) < 0.006 ? 0.55 : 1;
                const double l = (0.62 + 0.22 * grain + 0.06 * std::sin(plank * 7.3)) * seam;
                r = 190 * l;
                g = 128 * l;
                b = 78 * l;
                break;
            }
            case Surface::DarkDesk: {
                const double l = 1 + 0.08 * std::sin(u * 9 + v * 4 + phase);
                r = 48 * l;
                g = 47 * l;
                b = 52 * l;
                break;
            }
            case Surface::Bedsheet: {
                const double fold = 0.06 * std::sin(u * 7 + 3 * std::sin(v * 3 + phase)) + 0.04 * std::sin(v * 11 + u * 2);
                const double l = 0.93 + fold;
                r = 236 * l;
                g = 232 * l;
                b = 222 * l;
                break;
            }
            case Surface::Hand: {
                const double l = 0.8 + 0.25 * u;
                r = 176 * l;
                g = 164 * l;
                b = 148 * l;
                if (u > 0.82 && u < 0.86) r = g = b = 70;  // a door frame
                break;
            }
            }
            line[x] = qRgb(clamp255(r), clamp255(g), clamp255(b));
        }
    }
    return img;
}

PhotoScene pagePhoto(QSize size, Surface surface, quint64 seed, double tiltX, double tiltY, double turn, double distance,
                     QPointF offset = {})
{
    PhotoScene scene;
    const QSize pageSize(1240, 1754);
    scene.flat = QImage(pageSize, QImage::Format_RGB32);
    scene.flat.fill(paperColour);
    {
        QPainter p(&scene.flat);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::TextAntialiasing);
        drawPage(p, pageSize, seed, true);
        // A stamp and a signature, for colour.
        p.setPen(QPen(QColor(200, 30, 40), 6));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(0.72 * pageSize.width(), 0.86 * pageSize.height()), 90, 90);
    }
    scene.corners = pageInView(size, tiltX, tiltY, turn, distance, offset);
    QImage photo = surfaceImage(size, surface, seed + 1);
    const int w = size.width(), h = size.height();

    // The page's shadow on the surface, offset down and to the right, soft.
    if (surface != Surface::Hand) {
        QImage mask(size, QImage::Format_Grayscale8);
        mask.fill(0);
        {
            QPainter p(&mask);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::white);
            p.drawPolygon(scene.corners.translated(0.012 * w, 0.018 * h));
        }
        std::vector<float> m(static_cast<size_t>(w * h));
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) m[size_t(y * w + x)] = mask.constScanLine(y)[x] / 255.f;
        m = blurred(m, w, h, std::max(1, int(0.006 * w)), 3);
        for (int y = 0; y < h; ++y) {
            auto *line = reinterpret_cast<QRgb *>(photo.scanLine(y));
            for (int x = 0; x < w; ++x) {
                const double k = 1 - 0.45 * m[size_t(y * w + x)];
                line[x] = qRgb(clamp255(qRed(line[x]) * k), clamp255(qGreen(line[x]) * k), clamp255(qBlue(line[x]) * k));
            }
        }
    }
    // The page, through the camera.
    QTransform toPage;
    QTransform::quadToQuad(scene.corners,
                           QPolygonF{QPointF(0, 0), QPointF(pageSize.width(), 0),
                                     QPointF(pageSize.width(), pageSize.height()), QPointF(0, pageSize.height())},
                           toPage);
    const double pagePerPhoto = pageSize.width() / ((std::hypot(scene.corners[1].x() - scene.corners[0].x(),
                                                                scene.corners[1].y() - scene.corners[0].y()) +
                                                     std::hypot(scene.corners[2].x() - scene.corners[3].x(),
                                                                scene.corners[2].y() - scene.corners[3].y())) / 2);
    const QRectF bounds = scene.corners.boundingRect().adjusted(-2, -2, 2, 2);
    for (int y = std::max(0, int(bounds.top())); y < std::min(h, int(bounds.bottom()) + 1); ++y) {
        auto *line = reinterpret_cast<QRgb *>(photo.scanLine(y));
        for (int x = std::max(0, int(bounds.left())); x < std::min(w, int(bounds.right()) + 1); ++x) {
            const QPointF q = toPage.map(QPointF(x + 0.5, y + 0.5));
            const double inside = std::min({q.x(), pageSize.width() - q.x(), q.y(), pageSize.height() - q.y()});
            const double cover = std::clamp(inside / pagePerPhoto + 0.5, 0.0, 1.0);
            if (cover <= 0) continue;
            const QPointF s(std::clamp(q.x() - 0.5, 0.0, pageSize.width() - 1.001),
                            std::clamp(q.y() - 0.5, 0.0, pageSize.height() - 1.001));
            const int x0 = int(s.x()), y0 = int(s.y());
            const double fx = s.x() - x0, fy = s.y() - y0;
            auto at = [&](int xx, int yy) { return reinterpret_cast<const QRgb *>(scene.flat.constScanLine(yy))[xx]; };
            const QRgb a = at(x0, y0), b = at(x0 + 1, y0), c = at(x0, y0 + 1), d = at(x0 + 1, y0 + 1);
            auto mix = [&](int (*ch)(QRgb)) {
                return (ch(a) * (1 - fx) + ch(b) * fx) * (1 - fy) + (ch(c) * (1 - fx) + ch(d) * fx) * fy;
            };
            const double r = mix(qRed), g = mix(qGreen), bl = mix(qBlue);
            line[x] = qRgb(clamp255(r * cover + qRed(line[x]) * (1 - cover)), clamp255(g * cover + qGreen(line[x]) * (1 - cover)),
                           clamp255(bl * cover + qBlue(line[x]) * (1 - cover)));
        }
    }
    QPainter p(&photo);
    p.setRenderHint(QPainter::Antialiasing);
    if (surface == Surface::Hand) {
        // Thumbs over the left and right edges, holding the sheet up.
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(222, 172, 140));
        const QPointF l = (scene.corners[0] + scene.corners[3]) / 2, r = (scene.corners[1] + scene.corners[2]) / 2;
        p.drawRoundedRect(QRectF(l.x() - 0.05 * w, l.y() - 0.02 * h, 0.075 * w, 0.06 * h), 18, 18);
        p.drawRoundedRect(QRectF(r.x() - 0.025 * w, r.y() + 0.05 * h, 0.075 * w, 0.06 * h), 18, 18);
    }
    p.end();
    // The light: a gradient across, a warm cast, and the phone's soft shadow over the bottom left.
    const QPointF shadowAt = scene.corners[3] * 0.7 + scene.corners[2] * 0.3;
    for (int y = 0; y < h; ++y) {
        auto *line = reinterpret_cast<QRgb *>(photo.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const double u = double(x) / w, v = double(y) / h;
            double k = 1.04 - 0.16 * (0.6 * u + 0.4 * v);
            const double d = std::hypot(x - shadowAt.x(), y - shadowAt.y()) / (0.22 * w);
            k *= 1 - 0.35 * std::clamp(1.4 - d, 0.0, 1.0);
            line[x] = qRgb(clamp255(qRed(line[x]) * k), clamp255(qGreen(line[x]) * k * 0.97), clamp255(qBlue(line[x]) * k * 0.9));
        }
    }
    addNoise(photo, 3, seed + 5);
    scene.photo = softened(photo);
    return scene;
}

double lumaCorrelation(const QImage &a, const QImage &b)
{
    const QSize s(300, int(300.0 * b.height() / b.width()));
    const QImage x = a.scaled(s, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_Grayscale8);
    const QImage y = b.scaled(s, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_Grayscale8);
    double mx = 0, my = 0;
    const int n = s.width() * s.height();
    for (int j = 0; j < s.height(); ++j)
        for (int i = 0; i < s.width(); ++i) {
            mx += x.constScanLine(j)[i];
            my += y.constScanLine(j)[i];
        }
    mx /= n;
    my /= n;
    double sxy = 0, sxx = 0, syy = 0;
    for (int j = 0; j < s.height(); ++j)
        for (int i = 0; i < s.width(); ++i) {
            const double dx = x.constScanLine(j)[i] - mx, dy = y.constScanLine(j)[i] - my;
            sxy += dx * dy;
            sxx += dx * dx;
            syy += dy * dy;
        }
    return sxy / std::sqrt(sxx * syy);
}

// ---------------------------------------------------------------- bends

// How straight the lines of print are, measured without the library: the
// peaks of the darkness summed across a strip in the middle are lines; each
// is followed left and right by its centre of darkness, in a window that
// moves with it, and the root mean square of how far it strays from its own
// straight line is taken. Mean over the lines, and the worst.
struct Straightness
{
    int lines = 0;
    double mean = 0, worst = 0;
};

Straightness straightness(const QImage &img, double pitch)
{
    const QImage g = img.convertToFormat(QImage::Format_Grayscale8);
    const int w = g.width(), h = g.height();
    auto dark = [&](int x, int y) { return 255 - g.constScanLine(std::clamp(y, 0, h - 1))[std::clamp(x, 0, w - 1)]; };
    std::vector<double> profile(static_cast<size_t>(h), 0);
    for (int y = 0; y < h; ++y)
        for (int x = int(0.42 * w); x < int(0.58 * w); ++x) profile[size_t(y)] += std::max(0, dark(x, y) - 40);
    const double peak = *std::max_element(profile.begin(), profile.end());
    std::vector<int> starts;
    const int apart = int(0.6 * pitch);
    for (int y = 0; y < h; ++y) {
        if (profile[size_t(y)] < 0.3 * peak) continue;
        bool top = true;
        for (int k = std::max(0, y - apart); k <= std::min(h - 1, y + apart) && top; ++k)
            if (profile[size_t(k)] > profile[size_t(y)] || (profile[size_t(k)] == profile[size_t(y)] && k < y)) top = false;
        if (top) starts.push_back(y);
    }
    auto centre = [&](double x, double y) -> std::optional<double> {
        double mass = 0, moment = 0;
        for (int yy = int(y - 0.4 * pitch); yy <= int(y + 0.4 * pitch); ++yy)
            for (int xx = int(x - 0.5 * pitch); xx <= int(x + 0.5 * pitch); ++xx) {
                const int d = dark(xx, yy) - 60;
                if (d > 0) {
                    mass += d;
                    moment += d * (yy + 0.5);
                }
            }
        if (mass < 255 * 0.3 * pitch) return std::nullopt;
        return moment / mass;
    };
    Straightness s;
    double total = 0;
    for (int y0 : starts) {
        std::vector<double> xs, ys;
        for (double dir : {1.0, -1.0}) {
            double y = y0 + 0.5;
            int misses = 0;
            for (double x = 0.5 * w + (dir > 0 ? 0 : -pitch); x > 0.08 * w && x < 0.92 * w; x += dir * pitch) {
                const auto c = centre(x, y);
                if (c && std::abs(*c - y) < 0.3 * pitch) {
                    y = *c;
                    xs.push_back(x);
                    ys.push_back(*c);
                    misses = 0;
                } else if (++misses > 2) {
                    break;
                }
            }
        }
        if (xs.size() < 10) continue;
        double mx = 0, my = 0;
        for (size_t i = 0; i < xs.size(); ++i) {
            mx += xs[i];
            my += ys[i];
        }
        mx /= double(xs.size());
        my /= double(xs.size());
        double sxx = 0, sxy = 0;
        for (size_t i = 0; i < xs.size(); ++i) {
            sxx += (xs[i] - mx) * (xs[i] - mx);
            sxy += (xs[i] - mx) * (ys[i] - my);
        }
        const double slope = sxy / sxx;
        double squares = 0;
        for (size_t i = 0; i < xs.size(); ++i) squares += std::pow(ys[i] - my - slope * (xs[i] - mx), 2);
        const double rms = std::sqrt(squares / double(xs.size()));
        total += rms;
        s.worst = std::max(s.worst, rms);
        ++s.lines;
    }
    if (s.lines) s.mean = total / s.lines;
    return s;
}

// The page with its content moved down by d(x, y): a sheet bowed while it was photographed.
QImage bowed(const QImage &page, const std::function<double(double, double)> &d)
{
    const int w = page.width(), h = page.height();
    QImage out(page.size(), QImage::Format_RGB32);
    for (int y = 0; y < h; ++y) {
        auto *o = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const double from = std::clamp(y - d(x, y), 0.0, h - 1.001);
            const int y0 = int(from);
            const double f = from - y0;
            const QRgb a = reinterpret_cast<const QRgb *>(page.constScanLine(y0))[x];
            const QRgb b = reinterpret_cast<const QRgb *>(page.constScanLine(y0 + 1))[x];
            o[x] = qRgb(clamp255(qRed(a) * (1 - f) + qRed(b) * f), clamp255(qGreen(a) * (1 - f) + qGreen(b) * f),
                        clamp255(qBlue(a) * (1 - f) + qBlue(b) * f));
        }
    }
    return out;
}

template <typename F> double timed(F f, int runs = 1)
{
    double best = 1e300;
    for (int i = 0; i < runs; ++i) {
        QElapsedTimer t;
        t.start();
        f();
        best = std::min(best, double(t.nsecsElapsed()) / 1e6);
    }
    return best;
}

// ================================================================= tests

void testDeskew()
{
    section("Straightening by the lines of print");
    const QSize size(1240, 1754);  // A4 at 150 dpi
    for (const bool type : {false, true}) {
        for (const double angle : {-12.0, -3.7, -0.2, 2.4, 9.0}) {
            const QImage page = textPage(size, 11 + quint64(angle * 10), type, angle);
            const auto got = deskewDegrees(page);
            const double expected = std::abs(angle) < 0.3 ? 0 : -angle;
            const QString what = QString("%1 turned %2 deg: ").arg(type ? "type" : "bars").arg(angle);
            if (!got) {
                check(false, what + "no angle found");
                continue;
            }
            check(std::abs(*got - expected) <= 0.15,
                  what + QString("turn %1 (expected %2, error %3)").arg(*got, 0, 'f', 2).arg(expected, 0, 'f', 2).arg(std::abs(*got - expected), 0, 'f', 2));
            if (angle == -3.7 || (type && angle == 9.0)) {
                const QString name = QString("deskew-%1-%2").arg(type ? "type" : "bars").arg(angle);
                save(page, name + "-in");
                save(turned(page, *got, false), name + "-straightened");
                save(turned(page, *got, true), name + "-straightened-filled");
            }
        }
    }
    // Small type at 300 dpi, the way a real scan comes.
    {
        const QImage page = textPage(QSize(2480, 3508), 5, true, 1.7);
        const auto got = deskewDegrees(page);
        check(got && std::abs(*got + 1.7) <= 0.15,
              QString("300 dpi page turned 1.7 deg: %1").arg(got ? QString::number(*got, 'f', 2) : QString("none")));
    }
    // Beyond the search: deliberate.
    {
        const QImage page = textPage(size, 3, false, 25);
        const auto got = deskewDegrees(page);
        check(!got, QString("bars turned 25 deg (beyond the search): %1").arg(got ? QString::number(*got) : QString("none, as it should")));
    }
    // Things with no lines.
    {
        QImage blank(size, QImage::Format_RGB32);
        blank.fill(paperColour);
        addNoise(blank, 3, 1);
        const auto got = deskewDegrees(blank);
        check(!got, QString("blank page: %1").arg(got ? QString::number(*got) : QString("none")));
    }
    {
        QImage gradient(size, QImage::Format_RGB32);
        QPainter p(&gradient);
        QLinearGradient g(0, 0, size.width(), size.height());
        g.setColorAt(0, QColor(40, 90, 160));
        g.setColorAt(0.5, QColor(220, 180, 120));
        g.setColorAt(1, QColor(30, 60, 30));
        p.fillRect(gradient.rect(), g);
        p.end();
        addNoise(gradient, 3, 2);
        const auto got = deskewDegrees(gradient);
        check(!got, QString("photo-like gradient: %1").arg(got ? QString::number(*got) : QString("none")));
        save(gradient, "deskew-gradient");
    }
    {
        // A picture with texture and edges but no text: leaves, stones.
        QImage photo = surfaceImage(size, Surface::Wood, 9);
        QPainter p(&photo);
        p.setRenderHint(QPainter::Antialiasing);
        Rng rng(4);
        p.setPen(Qt::NoPen);
        for (int i = 0; i < 400; ++i) {
            p.setBrush(QColor::fromHsv(int(rng.next() % 120), 150, 60 + int(rng.next() % 150)));
            p.drawEllipse(QPointF(rng.uniform() * size.width(), rng.uniform() * size.height()), rng.between(5, 40), rng.between(5, 40));
        }
        p.end();
        addNoise(photo, 4, 3);
        const auto got = deskewDegrees(photo);
        check(!got, QString("textured picture without text: %1").arg(got ? QString::number(*got) : QString("none")));
        save(photo, "deskew-texture");
    }
    check(std::abs(coverScale(QSizeF(100, 100), 45) - std::sqrt(2.0)) < 1e-9 && coverScale(QSizeF(100, 50), 0) == 1,
          "coverScale: a square turned 45 deg grows by sqrt 2, nothing turned grows by 1");
}

std::vector<Placed> lidItems()
{
    return {
        {QPointF(230, 200), QSizeF(360, 240), 8, [](QSize s) { return photoArt(s, 1); }},
        {QPointF(630, 270), QSizeF(260, 380), -15, [](QSize s) { return photoArt(s, 2); }},
        {QPointF(230, 760), QSizeF(170, 620), 3, [](QSize s) { return receiptArt(s, 3); }, true, receiptMarker},
        {QPointF(620, 820), QSizeF(340, 215), 30, [](QSize s) { return cardArt(s, 4); }, false, cardMarker},
    };
}

void testGlass()
{
    section("Items on the scanner glass");
    const QSize glass(850, 1170);  // the whole glass at 100 dpi
    {
        const auto placed = lidItems();
        const QImage preview = glassScene(glass, true, placed, 1, 21);
        save(preview, "glass-lid-in");
        QList<Item> found;
        const double ms = timed([&] { found = findItems(preview); });
        note(QString("findItems on the %1x%2 preview: %3 ms").arg(glass.width()).arg(glass.height()).arg(ms, 0, 'f', 1));
        checkItems("lid closed", preview, placed, found);
        // Cut out of a scan three times the size.
        const QImage full = glassScene(glass, true, placed, 3, 21);
        if (found.size() == int(placed.size())) {
            for (int k = 0; k < found.size(); ++k) {
                QImage cut;
                const double cms = timed([&] { cut = cutOut(full, found[k], 3); });
                const QSizeF want = placed[size_t(k)].size * 3;
                const double err = std::max(std::abs(cut.width() - want.width()) / want.width(),
                                            std::abs(cut.height() - want.height()) / want.height());
                const QRectF m = placed[size_t(k)].marker(QSizeF(cut.size()));
                const QColor marker = meanColour(cut, m.adjusted(m.width() / 4, m.height() / 4, -m.width() / 4, -m.height() / 4));
                const bool upright = marker.red() > marker.green() + 60 && marker.red() > marker.blue() + 60;
                check(err <= 0.03 && upright, QString("cut-out %1: %2x%3 (laid %4x%5), red marker at its top left: %6 (%7 ms)")
                                                  .arg(k + 1)
                                                  .arg(cut.width())
                                                  .arg(cut.height())
                                                  .arg(want.width())
                                                  .arg(want.height())
                                                  .arg(upright ? "yes" : "no")
                                                  .arg(cms, 0, 'f', 1));
                save(cut, QString("glass-lid-cut-%1").arg(k + 1));
            }
        }
    }
    {
        const std::vector<Placed> placed{
            {QPointF(230, 220), QSizeF(360, 240), -5, [](QSize s) { return photoArt(s, 5); }},
            {QPointF(640, 260), QSizeF(300, 190), 22, [](QSize s) { return cardArt(s, 6); }, false, cardMarker},
            {QPointF(430, 790), QSizeF(170, 620), -2, [](QSize s) { return receiptArt(s, 7); }, false, receiptMarker},
        };
        const QImage preview = glassScene(glass, false, placed, 1, 22);
        save(preview, "glass-dark-in");
        checkItems("lid open", preview, placed, findItems(preview));
    }
    {
        // Two photos touching: one's corner over the other's edge.
        const std::vector<Placed> placed{
            {QPointF(240, 260), QSizeF(360, 240), 10, [](QSize s) { return photoArt(s, 9); }},
            {QPointF(589.5, 333.5), QSizeF(300, 200), -20, [](QSize s) { return photoArt(s, 10); }},
        };
        const QImage preview = glassScene(glass, false, placed, 1, 24);
        save(preview, "glass-touching-in");
        checkItems("touching", preview, placed, findItems(preview));
    }
    {
        // The lid-closed scene as a JPEG at quality 50.
        const auto placed = lidItems();
        const QImage preview = jpegged(glassScene(glass, true, placed, 1, 21), 50);
        checkItems("lid closed, JPEG quality 50", preview, placed, findItems(preview));
    }
    {
        // Harder, reported: a white-bordered print on the lid, a night photo on the open lid.
        const std::vector<Placed> white{{QPointF(420, 450), QSizeF(380, 260), 7, [](QSize s) { return borderedPhotoArt(s, 11); }}};
        const QImage a = glassScene(glass, true, white, 1, 25);
        const QList<Item> fa = findItems(a);
        save(withOutlines(a, fa.isEmpty() ? std::vector<QPolygonF>{} : std::vector<QPolygonF>{fa[0].corners}, {expectedCorners(white[0])}), "glass-white-border-found");
        const double ea = fa.size() == 1 ? worstCornerError(fa[0].corners, expectedCorners(white[0])) : -1;
        note(QString("[not asserted] white-bordered print on the white lid: %1 items; corners within %2 px of the print's edge")
                 .arg(fa.size()).arg(ea, 0, 'f', 1));
        const std::vector<Placed> night{{QPointF(420, 450), QSizeF(380, 260), -9, [](QSize s) { return nightArt(s, 12); }}};
        const QImage b = glassScene(glass, false, night, 1, 26);
        const QList<Item> fb = findItems(b);
        save(withOutlines(b, fb.isEmpty() ? std::vector<QPolygonF>{} : std::vector<QPolygonF>{fb[0].corners}, {expectedCorners(night[0])}), "glass-night-found");
        const double eb = fb.size() == 1 ? worstCornerError(fb[0].corners, expectedCorners(night[0])) : -1;
        note(QString("[not asserted] night photo on the open (dark) lid: %1 items; corners within %2 px").arg(fb.size()).arg(eb, 0, 'f', 1));
    }
    {
        // A photo whose middle is the lid's own shade: it comes apart in two.
        const QPointF at(420, 500);
        const QColor shade = lidColour(glass, at, false);
        const std::vector<Placed> placed{
            {at, QSizeF(420, 300), 6, [shade](QSize s) { return photoArt(s, 8, true, shade); }},
        };
        const QImage preview = glassScene(glass, true, placed, 1, 23);
        save(preview, "glass-split-in");
        checkItems("photo in two pieces", preview, placed, findItems(preview));
    }
}

void testPaper()
{
    section("The sheet on the glass (auto-crop)");
    const QSize glass(850, 1170);
    const QSizeF a5(583, 827);
    {
        const std::vector<Placed> placed{{QPointF(430, 600), a5, 4, [](QSize s) { return sheetArt(s, 31); }}};
        const QImage preview = glassScene(glass, false, placed, 1, 31);
        const auto paper = findPaper(preview);
        save(withOutlines(preview, paper ? std::vector<QPolygonF>{paper->corners} : std::vector<QPolygonF>{},
                          {expectedCorners(placed[0])}),
             "paper-dark-found");
        const double diag = std::hypot(glass.width(), glass.height());
        const double err = paper ? worstCornerError(paper->corners, expectedCorners(placed[0])) : -1;
        check(paper && err <= 0.015 * diag && std::abs(paper->degrees - 4) <= 1,
              QString("A5 sheet on the open lid at 4 deg: %1").arg(paper ? QString("found, turn %1, corners within %2 px (%3%)").arg(paper->degrees, 0, 'f', 2).arg(err, 0, 'f', 1).arg(100 * err / diag, 0, 'f', 2) : QString("not found")));
    }
    {
        // Pushed into the glass's top-left corner, lid closed: two sides on the border.
        const std::vector<Placed> placed{
            {QPointF(a5.width() / 2, a5.height() / 2), a5, 0, [](QSize s) { return sheetArt(s, 32); }, true}};
        const QImage preview = glassScene(glass, true, placed, 1, 32);
        const auto paper = findPaper(preview);
        save(withOutlines(preview, paper ? std::vector<QPolygonF>{paper->corners} : std::vector<QPolygonF>{},
                          {expectedCorners(placed[0])}),
             "paper-corner-found");
        const double diag = std::hypot(glass.width(), glass.height());
        const double err = paper ? worstCornerError(paper->corners, expectedCorners(placed[0])) : -1;
        check(paper && err <= 0.015 * diag,
              QString("A5 sheet pushed into the glass's corner, lid closed: %1").arg(paper ? QString("found, corners within %1 px (%2%)").arg(err, 0, 'f', 1).arg(100 * err / diag, 0, 'f', 2) : QString("not found")));
    }
    {
        // White on white, no edge to see: must not guess.
        const std::vector<Placed> placed{
            {QPointF(430, 600), a5, 3, [](QSize s) { return sheetArt(s, 33, QColor(236, 236, 234)); }}};
        const QImage preview = glassScene(glass, true, placed, 1, 33, true);
        const auto paper = findPaper(preview);
        save(withOutlines(preview, paper ? std::vector<QPolygonF>{paper->corners} : std::vector<QPolygonF>{}), "paper-white-on-white");
        check(!paper, QString("sheet the lid's own white, no edge: %1").arg(paper ? "found (a guess!)" : "none, as it should"));
    }
    {
        // A sheet as big as the glass: nothing to crop.
        const std::vector<Placed> placed{{QPointF(425, 585), QSizeF(850, 1170), 0, [](QSize s) { return sheetArt(s, 34); }}};
        const QImage preview = glassScene(glass, false, placed, 1, 34);
        const auto paper = findPaper(preview);
        check(!paper, QString("sheet filling the glass: %1").arg(paper ? "found" : "none, as it should"));
    }
    {
        // Several things: not one sheet.
        const auto placed = lidItems();
        const QImage preview = glassScene(glass, true, placed, 1, 21);
        const auto paper = findPaper(preview);
        check(!paper, QString("photos and a receipt: %1").arg(paper ? "a sheet found (wrong)" : "no sheet, as it should"));
    }
}

void testPhotos()
{
    section("A page in a phone photo");
    struct Case
    {
        const char *name;
        Surface surface;
        double tiltX, tiltY, turn, distance;
        QPointF offset;
        bool required;
    };
    const std::vector<Case> cases{
        {"wood", Surface::Wood, 25, -8, 6, 0.52, QPointF(0.01, 0.0), true},
        {"wood-steep", Surface::Wood, 38, 12, -9, 0.5, QPointF(-0.02, 0.01), true},
        {"dark-desk", Surface::DarkDesk, 18, 6, -4, 0.5, QPointF(0, 0), true},
        {"bedsheet", Surface::Bedsheet, 20, -5, 3, 0.52, QPointF(0, 0), false},
        {"hand", Surface::Hand, 10, 4, -3, 0.48, QPointF(0, -0.01), false},
    };
    const QSize size(1600, 1200);
    for (const Case &c : cases) {
        const PhotoScene scene = pagePhoto(size, c.surface, 41 + quint64(c.tiltX), c.tiltX, c.tiltY, c.turn, c.distance, c.offset);
        const auto corners = findPageCorners(scene.photo);
        save(withOutlines(scene.photo, corners ? std::vector<QPolygonF>{*corners} : std::vector<QPolygonF>{}, {scene.corners}),
             QString("photo-%1-found").arg(c.name));
        const double diag = std::hypot(size.width(), size.height());
        const double err = corners ? worstCornerError(*corners, scene.corners) : -1;
        const QString what = QString("page on %1 (tipped %2 deg): ").arg(c.name).arg(c.tiltX);
        const bool ok = corners && err <= 0.015 * diag;
        if (c.required) check(ok, what + (corners ? QString("corners within %1 px (%2% of the diagonal)").arg(err, 0, 'f', 1).arg(100 * err / diag, 0, 'f', 2) : QString("not found")));
        else note(QString("[not asserted] ") + what + (corners ? QString("corners within %1 px (%2% of the diagonal)%3").arg(err, 0, 'f', 1).arg(100 * err / diag, 0, 'f', 2).arg(ok ? "" : " - outside tolerance") : QString("not found")));
        if (!corners) continue;
        const QSizeF out = pageSizeFor(*corners, size);
        const double aspect = out.width() / out.height();
        const QSizeF bare = pageSizeFor(*corners);
        if (c.required) {
            check(std::abs(aspect - 1 / std::sqrt(2.0)) < 0.01,
                  QString("  its proportions: %1x%2, %3 (A4 is 0.707); without the photo's size %4")
                      .arg(out.width(), 0, 'f', 0).arg(out.height(), 0, 'f', 0).arg(aspect, 0, 'f', 4)
                      .arg(bare.width() / bare.height(), 0, 'f', 4));
        }
        const QImage flat = flattened(scene.photo, *corners, out.toSize());
        save(flat, QString("photo-%1-flattened").arg(c.name));
        // Against the printed page once the photo's light is evened out: the
        // shadow and the fall-off are not what is being compared.
        const double corr = lumaCorrelation(withLook(flat, Look::Grey), scene.flat);
        note(QString("  flattened page against the printed one: correlation %1").arg(corr, 0, 'f', 3));
        if (c.required) check(corr > 0.8, QString("  flattened page lines up with the printed one (correlation %1)").arg(corr, 0, 'f', 3));
        if (c.surface == Surface::Wood && c.tiltX == 25) {
            save(scene.photo, "photo-wood-in");
            // The whole chain on the lifted page: it should already read straight.
            const auto turn = deskewDegrees(flat);
            check(turn && std::abs(*turn) <= 0.3, QString("  the lifted page reads straight: deskew %1").arg(turn ? QString::number(*turn, 'f', 2) : QString("none")));
            // And from a phone's JPEG.
            const QImage jpeg = jpegged(scene.photo, 60);
            const auto again = findPageCorners(jpeg);
            const double e = again ? worstCornerError(*again, scene.corners) : -1;
            check(again && e <= 0.015 * diag, QString("  the same photo as a JPEG at quality 60: corners within %1 px").arg(e, 0, 'f', 1));
        }
    }
    {
        // Nothing to find: just the table.
        const QImage table = surfaceImage(size, Surface::Wood, 3);
        const auto corners = findPageCorners(table);
        check(!corners, QString("a table with no page on it: %1").arg(corners ? "a page found (wrong)" : "none"));
    }
    {
        // A page running off the frame.
        const PhotoScene scene = pagePhoto(size, Surface::DarkDesk, 51, 10, 0, 0, 0.3);
        const auto corners = findPageCorners(scene.photo);
        save(withOutlines(scene.photo, corners ? std::vector<QPolygonF>{*corners} : std::vector<QPolygonF>{}), "photo-off-frame");
        note(QString("[not asserted] page running off the frame: %1").arg(corners ? "corners given (they can't all be right)" : "none"));
    }
}

void testUnbend()
{
    section("A bowed page");
    PageLayout layout;
    const QImage page = textPage(QSize(1240, 1754), 61, true, 0, &layout);
    const double h = page.height(), w = page.width();
    const double depth = 0.02 * h;  // 35 px: the middle of a line sits this far from its ends
    auto d = [&](double x, double y) {
        const double u = (x - w / 2) / (w / 2), v = (y - h / 2) / (h / 2);
        return depth * (u * u - 1.0 / 3) * (1 + 0.4 * v);
    };
    const QImage bent = bowed(page, d);
    save(bent, "bowed-in");
    int lines = 0;
    QImage out;
    const double ms = timed([&] { out = unbent(bent, &lines); });
    save(out, "bowed-unbent");
    const Straightness flat = straightness(page, layout.pitch), before = straightness(bent, layout.pitch),
                       after = straightness(out, layout.pitch);
    note(QString("lines measured: printed %1 / bowed %2 / unbent %3; the library used %4 lines (%5 ms)")
             .arg(flat.lines).arg(before.lines).arg(after.lines).arg(lines).arg(ms, 0, 'f', 0));
    check(out != bent && after.lines >= before.lines - 2 && after.mean <= 0.35 * before.mean && after.worst < before.worst,
          QString("bend (rms px off straight, mean / worst): printed %1 / %2, bowed %3 / %4, unbent %5 / %6")
              .arg(flat.mean, 0, 'f', 2).arg(flat.worst, 0, 'f', 2)
              .arg(before.mean, 0, 'f', 2).arg(before.worst, 0, 'f', 2)
              .arg(after.mean, 0, 'f', 2).arg(after.worst, 0, 'f', 2));
    // A page with straight lines comes back as it was.
    int used = 0;
    const QImage same = unbent(page, &used);
    check(same == page, QString("a flat page comes back untouched (%1 lines measured)").arg(used));
    // Bars, bowed the other way.
    PageLayout barsLayout;
    const QImage bars = textPage(QSize(1240, 1754), 62, false, 0, &barsLayout);
    const QImage barsBent = bowed(bars, [&](double x, double y) { return -0.7 * d(x, y); });
    const QImage barsOut = unbent(barsBent, &used);
    const Straightness b0 = straightness(barsBent, barsLayout.pitch), b1 = straightness(barsOut, barsLayout.pitch);
    check(barsOut != barsBent && b1.mean <= 0.5 * b0.mean,
          QString("bars bowed the other way: bend %1 -> %2 (%3 lines)").arg(b0.mean, 0, 'f', 2).arg(b1.mean, 0, 'f', 2).arg(used));
    save(barsBent, "bowed-bars-in");
    save(barsOut, "bowed-bars-unbent");
}

QImage litPage(QSize size, quint64 seed)
{
    QImage page(size, QImage::Format_RGB32);
    page.fill(paperColour);
    {
        QPainter p(&page);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::TextAntialiasing);
        drawPage(p, size, seed, true);
        p.setPen(QPen(QColor(200, 30, 40), 7));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(0.65 * size.width(), 0.5 * size.height()), 80, 80);
        p.setPen(QPen(QColor(30, 50, 170), 4));
        QPainterPath pen;
        pen.moveTo(0.15 * size.width(), 0.6 * size.height());
        pen.cubicTo(0.3 * size.width(), 0.57 * size.height(), 0.4 * size.width(), 0.63 * size.height(), 0.5 * size.width(), 0.6 * size.height());
        p.drawPath(pen);
    }
    const double w = size.width(), h = size.height();
    for (int y = 0; y < size.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(page.scanLine(y));
        for (int x = 0; x < size.width(); ++x) {
            double k = 1 - 0.3 * x / w;
            const double d = std::hypot(x - 0.88 * w, y - 0.88 * h) / (0.3 * w);
            k *= 1 - 0.45 * std::clamp(1.3 - d, 0.0, 1.0);
            line[x] = qRgb(clamp255(qRed(line[x]) * k), clamp255(qGreen(line[x]) * k * 0.95), clamp255(qBlue(line[x]) * k * 0.85));
        }
    }
    addNoise(page, 3, seed);
    return page;
}

void testLooks()
{
    section("Looks");
    const QSize size(1240, 1754);
    const QImage page = litPage(size, 71);
    save(page, "looks-in");
    const QRectF bright(0.02 * size.width(), 0.02 * size.height(), 20, 20);  // margin, well lit
    const QRectF shaded(0.955 * size.width(), 0.9 * size.height(), 20, 20);  // margin, in the shadow and the fall-off
    const QPointF ring(0.65 * size.width() - 80, 0.5 * size.height());
    auto describe = [](QColor c) { return QString("%1,%2,%3").arg(c.red()).arg(c.green()).arg(c.blue()); };
    note(QString("the lit page's paper: %1 lit, %2 in shadow").arg(describe(meanColour(page, bright))).arg(describe(meanColour(page, shaded))));

    const QImage colour = withLook(page, Look::Colour);
    save(colour, "looks-colour");
    const QColor cb = meanColour(colour, bright), cs = meanColour(colour, shaded);
    const QColor stamp = meanColour(colour, QRectF(ring.x() - 2, ring.y() - 2, 4, 4));
    check(std::min({cb.red(), cb.green(), cb.blue(), cs.red(), cs.green(), cs.blue()}) >= 240 &&
              stamp.red() > stamp.green() + 60,
          QString("colour: paper %1 lit and %2 in shadow, the red stamp %3").arg(describe(cb)).arg(describe(cs)).arg(describe(stamp)));

    const QImage grey = withLook(page, Look::Grey);
    save(grey, "looks-grey");
    const QColor gb = meanColour(grey, bright), gs = meanColour(grey, shaded);
    check(grey.format() == QImage::Format_Grayscale8 && gb.red() >= 240 && gs.red() >= 240,
          QString("grey: Grayscale8, paper %1 lit and %2 in shadow").arg(gb.red()).arg(gs.red()));

    const QImage bw = withLook(page, Look::BlackAndWhite);
    save(bw, "looks-bw");
    int other = 0;
    double marginBlack = 0, marginAll = 0, textBlack = 0, textAll = 0;
    for (int y = 0; y < bw.height(); ++y) {
        const uchar *line = bw.constScanLine(y);
        for (int x = 0; x < bw.width(); ++x) {
            if (line[x] != 0 && line[x] != 255) ++other;
            const bool margin = x < 0.08 * size.width() || x > 0.92 * size.width();
            const bool text = x > 0.12 * size.width() && x < 0.5 * size.width() && y > 0.15 * size.height() && y < 0.9 * size.height();
            if (margin) {
                marginAll += 1;
                marginBlack += line[x] == 0;
            }
            if (text) {
                textAll += 1;
                textBlack += line[x] == 0;
            }
        }
    }
    check(other == 0 && marginBlack / marginAll < 0.002 && textBlack / textAll > 0.03,
          QString("black and white: only 0 and 255 (%1 others), margins %2% black (shadow included), text %3% black")
              .arg(other).arg(100 * marginBlack / marginAll, 0, 'f', 3).arg(100 * textBlack / textAll, 0, 'f', 1));

    const QImage photo = withLook(page, Look::Photo);
    save(photo, "looks-photo");
    const QColor pb = meanColour(photo, bright);
    check(photo.format() == QImage::Format_RGB32 && pb.red() >= meanColour(page, bright).red(),
          QString("photo: levels only, lit paper %1 (was %2)").arg(describe(pb)).arg(describe(meanColour(page, bright))));
}

void testBlank()
{
    section("Blank backs");
    const QSize size(1240, 1754);
    auto blankPaper = [&](quint64 seed) {
        QImage img(size, QImage::Format_RGB32);
        img.fill(paperColour);
        addNoise(img, 3, seed);
        return img;
    };
    check(isBlank(blankPaper(1)), "blank paper is blank");
    {
        // Show-through: the other side's print, mirrored, faint and soft.
        QImage img(size, QImage::Format_RGB32);
        img.fill(paperColour);
        {
            QPainter p(&img);
            p.setRenderHint(QPainter::Antialiasing);
            p.setRenderHint(QPainter::TextAntialiasing);
            p.translate(size.width(), 0);
            p.scale(-1, 1);
            drawPage(p, size, 81, true, QColor(205, 204, 200));
        }
        img = softened(softened(img));
        addNoise(img, 3, 2);
        save(img, "blank-show-through");
        check(isBlank(img), "show-through from the other side is blank");
    }
    {
        QImage img = blankPaper(3);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        Rng rng(5);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(60, 60, 60));
        for (int i = 0; i < 25; ++i) p.drawEllipse(QPointF(rng.uniform() * size.width(), rng.uniform() * size.height()), 1.2, 1.2);
        // Punch holes, showing the feeder's dark backing.
        for (double y : {0.3, 0.7}) p.drawEllipse(QPointF(0.06 * size.width(), y * size.height()), 30, 30);
        // The feeder's shadow down one edge.
        p.fillRect(QRectF(0, 0, 8, size.height()), QColor(70, 70, 70));
        p.end();
        save(img, "blank-dust-holes");
        check(isBlank(img), "dust, punch holes and an edge shadow are blank");
    }
    {
        QImage img = blankPaper(4);
        QPainter p(&img);
        p.setRenderHint(QPainter::TextAntialiasing);
        QFont font("DejaVu Serif");
        font.setPixelSize(26);
        p.setFont(font);
        p.setPen(QColor(25, 25, 28));
        p.drawText(QPointF(0.4 * size.width(), 0.5 * size.height()), "Notes:");
        p.end();
        save(img, "blank-one-word");
        check(!isBlank(img), "a page with one word is not blank");
    }
    check(!isBlank(textPage(size, 85, true)), "a page of type is not blank");
}

void timings()
{
    section("Timings");
    const QImage page = textPage(QSize(2480, 3508), 91, true, 1.7);
    note(QString("2480x3508 page (A4 at 300 dpi):"));
    std::optional<double> angle;
    note(QString("  deskewDegrees      %1 ms").arg(timed([&] { angle = deskewDegrees(page); }, 2), 0, 'f', 0));
    QImage straight;
    note(QString("  turned (filled)    %1 ms").arg(timed([&] { straight = turned(page, angle.value_or(0), true); }, 2), 0, 'f', 0));
    note(QString("  unbent (flat page) %1 ms").arg(timed([&] { (void)unbent(straight); }, 2), 0, 'f', 0));
    note(QString("  withLook Colour    %1 ms").arg(timed([&] { (void)withLook(page, Look::Colour); }, 2), 0, 'f', 0));
    note(QString("  withLook Grey      %1 ms").arg(timed([&] { (void)withLook(page, Look::Grey); }, 2), 0, 'f', 0));
    note(QString("  withLook B&W       %1 ms").arg(timed([&] { (void)withLook(page, Look::BlackAndWhite); }, 2), 0, 'f', 0));
    note(QString("  withLook Photo     %1 ms").arg(timed([&] { (void)withLook(page, Look::Photo); }, 2), 0, 'f', 0));
    note(QString("  isBlank            %1 ms").arg(timed([&] { (void)isBlank(page); }, 2), 0, 'f', 0));
    {
        // The same page bowed, for unbent's full work.
        const double h = page.height(), w = page.width();
        const QImage bent = bowed(page, [&](double x, double y) {
            const double u = (x - w / 2) / (w / 2), v = (y - h / 2) / (h / 2);
            return 0.015 * h * (u * u - 1.0 / 3) * (1 + 0.3 * v);
        });
        int lines = 0;
        QImage out;
        note(QString("  unbent (bowed)     %1 ms, %2 lines").arg(timed([&] { out = unbent(bent, &lines); }), 0, 'f', 0).arg(lines));
        PageLayout layout;
        layout.pitch = h / 66 * 1.45;
        const Straightness b0 = straightness(bent, layout.pitch), b1 = straightness(out, layout.pitch);
        check(b1.mean <= 0.5 * b0.mean, QString("  300 dpi bowed page: bend %1 -> %2 px").arg(b0.mean, 0, 'f', 2).arg(b1.mean, 0, 'f', 2));
    }
    const PhotoScene scene = pagePhoto(QSize(4032, 3024), Surface::Wood, 93, 24, -6, 5, 0.52);
    note(QString("4032x3024 photo:"));
    std::optional<QPolygonF> corners;
    note(QString("  findPageCorners    %1 ms").arg(timed([&] { corners = findPageCorners(scene.photo); }, 2), 0, 'f', 0));
    if (corners) {
        const double diag = std::hypot(4032, 3024);
        const double err = worstCornerError(*corners, scene.corners);
        check(err <= 0.015 * diag, QString("  corners within %1 px (%2% of the diagonal)").arg(err, 0, 'f', 1).arg(100 * err / diag, 0, 'f', 2));
        QSizeF out;
        note(QString("  pageSizeFor        %1 ms -> %2x%3").arg(timed([&] { out = pageSizeFor(*corners, QSizeF(4032, 3024)); }), 0, 'f', 3).arg(out.width(), 0, 'f', 0).arg(out.height(), 0, 'f', 0));
        QImage flat;
        note(QString("  flattened          %1 ms").arg(timed([&] { flat = flattened(scene.photo, *corners, out.toSize()); }, 2), 0, 'f', 0));
        save(flat, "big-photo-flattened");
        save(withOutlines(scene.photo, {*corners}, {scene.corners}), "big-photo-found");
    } else {
        check(false, "  4032x3024 photo: no page found");
    }
}
} // namespace

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    if (argc > 1) outDir = QString::fromLocal8Bit(argv[1]);
    // A second argument runs only the sections whose names contain it.
    const QString only = argc > 2 ? QString::fromLocal8Bit(argv[2]) : QString();
    auto wanted = [&](const char *name) { return only.isEmpty() || QString(name).contains(only); };
    QDir().mkpath(outDir);
    QElapsedTimer all;
    all.start();
    if (wanted("deskew")) testDeskew();
    if (wanted("glass")) testGlass();
    if (wanted("paper")) testPaper();
    if (wanted("photos")) testPhotos();
    if (wanted("unbend")) testUnbend();
    if (wanted("looks")) testLooks();
    if (wanted("blank")) testBlank();
    if (wanted("timings")) timings();
    std::printf("\n%d passed, %d failed (%.1f s); pictures in %s\n", passes, failures, all.elapsed() / 1000.0,
                qPrintable(QDir(outDir).absolutePath()));
    return failures ? 1 : 0;
}
