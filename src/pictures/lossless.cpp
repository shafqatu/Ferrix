#include "lossless.h"

#include "meta.h"

#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QMimeDatabase>
#include <QSaveFile>
#include <exiv2/exiv2.hpp>
#include <turbojpeg.h>

namespace Pictures
{
namespace
{
// EXIF orientations as 2×2 matrices on the picture's coordinates (x right, y down):
// the change from the pixels as stored to the picture as shown
struct M { int a, b, c, d; };
const M kOrient[9] = {{1, 0, 0, 1}, {1, 0, 0, 1}, {-1, 0, 0, 1}, {-1, 0, 0, -1}, {1, 0, 0, -1},
                      {0, 1, 1, 0}, {0, -1, 1, 0}, {0, -1, -1, 0}, {0, 1, -1, 0}};
M mul(M p, M q) { return {p.a * q.a + p.b * q.c, p.a * q.b + p.b * q.d, p.c * q.a + p.d * q.c, p.c * q.b + p.d * q.d}; }
bool same(M p, M q) { return p.a == q.a && p.b == q.b && p.c == q.c && p.d == q.d; }
int orientationOf(M m)
{
    for (int o = 1; o <= 8; ++o)
        if (same(kOrient[o], m)) return o;
    return 1;
}
M turnMatrix(Turn t)
{
    switch (t) {
    case Turn::Right: return {0, -1, 1, 0};
    case Turn::Left: return {0, 1, -1, 0};
    case Turn::Half: return {-1, 0, 0, -1};
    case Turn::FlipAcross: return {-1, 0, 0, 1};
    case Turn::FlipUpDown: return {1, 0, 0, -1};
    }
    return {1, 0, 0, 1};
}
int tjOpFor(int orientation)
{
    switch (orientation) {
    case 2: return TJXOP_HFLIP;
    case 3: return TJXOP_ROT180;
    case 4: return TJXOP_VFLIP;
    case 5: return TJXOP_TRANSPOSE;
    case 6: return TJXOP_ROT90;
    case 7: return TJXOP_TRANSVERSE;
    case 8: return TJXOP_ROT270;
    }
    return TJXOP_NONE;
}

QString mimeOf(const QString &path) { return QMimeDatabase().mimeTypeForFile(path).name(); }

QString setOrientation(const QString &path, int o, bool dropThumb)
{
    try {
        auto img = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
        img->readMetadata();
        Exiv2::ExifData &exif = img->exifData();
        if (o == 1 && exif.findKey(Exiv2::ExifKey("Exif.Image.Orientation")) == exif.end() && !dropThumb) return {};
        exif["Exif.Image.Orientation"] = uint16_t(o);
        if (dropThumb) {
            Exiv2::ExifThumb thumb(exif);
            thumb.erase();
        }
        img->writeMetadata();
    } catch (const Exiv2::Error &e) {
        return QObject::tr("Couldn't change the picture's orientation: %1").arg(QString::fromUtf8(e.what()));
    }
    return {};
}

int currentOrientation(const QString &path)
{
    try {
        auto img = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
        img->readMetadata();
        const auto &exif = img->exifData();
        const auto it = exif.findKey(Exiv2::ExifKey("Exif.Image.Orientation"));
        if (it != exif.end() && it->count() > 0) {
            const int o = int(it->toInt64(0));
            return o >= 1 && o <= 8 ? o : 1;
        }
    } catch (const Exiv2::Error &) {
    }
    return 1;
}

QString turnJpeg(const QString &path, Turn turn)
{
    const int now = currentOrientation(path);
    const int want = orientationOf(mul(turnMatrix(turn), kOrient[now]));
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) return QObject::tr("The picture can't be read.");
    const QByteArray src = in.readAll();
    in.close();
    tjhandle h = tjInitTransform();
    if (!h) return QObject::tr("JPEG turning isn't available.");
    tjtransform xf{};
    xf.op = tjOpFor(want);
    xf.options = TJXOPT_PERFECT;                 // refuse rather than trim the edge
    unsigned char *dst = nullptr;
    unsigned long dstSize = 0;
    const int rc = want == 1 ? -1 : tjTransform(h, reinterpret_cast<const unsigned char *>(src.constData()), src.size(), 1, &dst, &dstSize, &xf, 0);
    tjDestroy(h);
    if (rc != 0 || !dst) {
        if (dst) tjFree(dst);
        // Not whole blocks (or already upright now): the orientation flag alone, also lossless
        return setOrientation(path, want, false);
    }
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) {
        tjFree(dst);
        return QObject::tr("The picture can't be written (is the folder read-only?).");
    }
    out.write(reinterpret_cast<const char *>(dst), qint64(dstSize));
    tjFree(dst);
    if (!out.commit()) return QObject::tr("The picture couldn't be saved.");
    // The pixels are upright now; the camera's small preview is the old way round
    return setOrientation(path, 1, true);
}

QString turnByRewriting(const QString &path, Turn turn)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QByteArray format = reader.format();
    QImage img = reader.read();
    if (img.isNull()) return QObject::tr("The picture can't be read.");
    QTransform t;
    QImage out;
    switch (turn) {
    case Turn::Right: out = img.transformed(t.rotate(90)); break;
    case Turn::Left: out = img.transformed(t.rotate(-90)); break;
    case Turn::Half: out = img.transformed(t.rotate(180)); break;
    case Turn::FlipAcross: out = img.mirrored(true, false); break;
    case Turn::FlipUpDown: out = img.mirrored(false, true); break;
    }
    const QString tmp = path + QStringLiteral(".turning");
    QImageWriter w(tmp, format);
    if (format == "webp") w.setQuality(100);     // lossless WebP stays lossless
    if (!w.write(out)) {
        QFile::remove(tmp);
        return QObject::tr("The turned picture couldn't be written: %1").arg(w.errorString());
    }
    copyDetails(path, tmp, true, true);
    QFile::remove(path);
    if (!QFile::rename(tmp, path)) return QObject::tr("The turned picture couldn't replace the old one.");
    return {};
}
}

bool canTurnInPlace(const QString &path)
{
    const QString m = mimeOf(path);
    if (!QFileInfo(path).isWritable()) return false;
    if (m == QLatin1String("image/jpeg") || m == QLatin1String("image/png") || m == QLatin1String("image/tiff") || m == QLatin1String("image/bmp")
        || m == QLatin1String("image/x-portable-pixmap") || m == QLatin1String("image/qoi"))
        return true;
    if (m == QLatin1String("image/webp")) {
        // Only lossless WebP ("VP8L") can be written again without loss
        QFile f(path);
        return f.open(QIODevice::ReadOnly) && f.read(16).mid(12, 4) == "VP8L";
    }
    return false;
}

QString turnFile(const QString &path, Turn turn)
{
    if (!QFileInfo(path).isWritable()) return QObject::tr("This picture can't be changed (it's read-only). Edit it and save a copy.");
    if (!canTurnInPlace(path)) return QObject::tr("This kind of picture can't be turned without saving it again. Use Edit › Crop to turn it, then save a copy.");
    if (mimeOf(path) == QLatin1String("image/jpeg")) return turnJpeg(path, turn);
    return turnByRewriting(path, turn);
}
}
