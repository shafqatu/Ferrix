#include "imagesave.h"

#include "meta.h"

#include <QBuffer>
#include <QColorSpace>
#include <QDir>
#include <QFileInfo>
#include <QCoreApplication>
#include <memory>
#include <QImageIOPlugin>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonObject>
#include <QPluginLoader>
#include <QImageWriter>
#include <QPainter>
#include <QSaveFile>
#include <algorithm>
#include <cmath>
#include <vector>

namespace Pictures
{
namespace
{
// The writer's format name for each kind
QByteArray writerFormat(const QString &kind)
{
    if (kind == "jpeg") return "jpeg";
    if (kind == "png") return "png";
    if (kind == "webp") return "webp";
    if (kind == "avif") return "avif";
    if (kind == "heic") return "heif";
    if (kind == "jxl") return "jxl";
    if (kind == "tiff") return "tiff";
    if (kind == "bmp") return "bmp";
    if (kind == "ico") return "ico";
    if (kind == "qoi") return "qoi";
    return {};
}

bool writerInstalled(const QByteArray &fmt)
{
    static const QList<QByteArray> have = QImageWriter::supportedImageFormats();
    return have.contains(fmt);
}

// Kinds without see-through parts get a white background under any
QImage flattened(const QImage &img)
{
    if (!img.hasAlphaChannel()) return img.convertToFormat(QImage::Format_RGB32);
    QImage out(img.size(), QImage::Format_RGB32);
    out.setColorSpace(img.colorSpace());
    out.fill(Qt::white);
    QPainter p(&out);
    p.drawImage(0, 0, img);
    p.end();
    return out;
}

// An 8-bit ARGB picture with no see-through pixel anywhere (pictures are read as ARGB32
// even from JPEGs). Deeper ones (RGBA64) are left alone, so they keep their 16 bits.
bool opaqueArgb32(const QImage &img)
{
    if (img.format() != QImage::Format_ARGB32 && img.format() != QImage::Format_ARGB32_Premultiplied) return false;
    for (int y = 0; y < img.height(); ++y) {
        const QRgb *s = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x)
            if (qAlpha(s[x]) != 255) return false;
    }
    return true;
}
}

QList<SaveKind> saveKinds()
{
    // id, name, suffix, lossy, alpha, details
    struct K { const char *id, *name, *suffix; bool lossy, alpha, details; };
    static const K kinds[] = {
        {"jpeg", "JPEG", "jpg", true, false, true},
        {"png", "PNG", "png", false, true, true},
        {"webp", "WebP", "webp", true, true, true},
        {"avif", "AVIF", "avif", true, true, false},
        {"heic", "HEIC", "heic", true, true, false},
        {"jxl", "JPEG XL", "jxl", true, true, false},
        {"tiff", "TIFF", "tif", false, true, true},
        {"gif", "GIF", "gif", false, true, false},
        {"bmp", "BMP", "bmp", false, false, false},
        {"ico", "ICO", "ico", false, true, false},
        {"qoi", "QOI", "qoi", false, true, false},
    };
    QList<SaveKind> out;
    for (const K &k : kinds) {
        const QString id = QString::fromLatin1(k.id);
        const bool avail = id == "gif" || writerInstalled(writerFormat(id));
        out << SaveKind{id, QString::fromUtf8(k.name), QString::fromLatin1(k.suffix), k.lossy, k.alpha, k.details, avail};
    }
    return out;
}

const SaveKind *saveKind(const QString &id)
{
    static const QList<SaveKind> all = saveKinds();
    for (const SaveKind &k : all)
        if (k.id == id) return &k;
    return nullptr;
}

QString kindForSuffix(const QString &suffixIn)
{
    const QString s = suffixIn.toLower();
    if (s == "jpg" || s == "jpeg" || s == "jpe" || s == "jfif") return "jpeg";
    if (s == "tif" || s == "tiff") return "tiff";
    if (s == "heic" || s == "heif" || s == "hif") return "heic";
    for (const SaveKind &k : saveKinds())
        if (k.suffix == s || k.id == s) return k.available ? k.id : QString();
    return {};
}

// ---- encoding ---------------------------------------------------------------------------------------

namespace
{
QImage prepared(const QImage &picture, const SaveOptions &o, const SaveKind *k)
{
    QImage img = picture;
    if (o.sRGB && img.colorSpace().isValid() && img.colorSpace() != QColorSpace(QColorSpace::SRgb))
        img = img.convertedToColorSpace(QColorSpace(QColorSpace::SRgb));
    if (!k || !k->alpha) img = flattened(img);
    if (o.kind == "ico" && std::max(img.width(), img.height()) > 256)
        img = img.scaled(256, 256, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    // A kind that keeps see-through parts writes an alpha channel only when there are any:
    // the same pixels, a quarter less to store
    if (k && k->alpha && opaqueArgb32(img)) img = img.convertToFormat(QImage::Format_RGB32);
    if (img.format() == QImage::Format_ARGB32_Premultiplied && k && k->alpha) img = img.convertToFormat(QImage::Format_ARGB32);
    return img;
}
}

QByteArray encode(const QImage &picture, const SaveOptions &o, QString *error)
{
    const SaveKind *k = saveKind(o.kind);
    if (!k || !k->available) {
        if (error) *error = QObject::tr("This computer can't write %1 pictures.").arg(k ? k->name : o.kind);
        return {};
    }
    const QImage img = prepared(picture, o, k);
    if (o.kind == "gif") return encodeGif(img);
    QByteArray bytes;
    QBuffer buf(&bytes);
    buf.open(QIODevice::WriteOnly);
    QImageWriter w(&buf, writerFormat(o.kind));
    const int q = std::clamp(o.quality, 1, 100);
    if (k->lossy) w.setQuality(q);
    // PNG: Qt 6 maps quality 0..100 onto zlib's levels 9..0; its compression ratio runs 0..100
    // too, and anything up to 10 is stored raw (the old setCompression(1) did that). 50 is
    // level 4: about 1.15x the smallest file in a twentieth of the time (12 MP: 0.5 s), quick
    // enough for Save, which encodes on the GUI thread.
    if (o.kind == "png") w.setQuality(50);
    if (o.kind == "tiff") w.setCompression(1);      // LZW (TIFF's own codes: 0 none, 1 LZW)
    if (o.kind == "webp" && q >= 100) w.setQuality(100);
    if (!w.write(img)) {
        if (error) *error = w.errorString();
        return {};
    }
    return bytes;
}

QString savePicture(const QImage &picture, const QString &path, const SaveOptions &o)
{
    QString err;
    const QByteArray bytes = encode(picture, o, &err);
    if (bytes.isEmpty()) return err.isEmpty() ? QObject::tr("The picture couldn't be made.") : err;
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return QObject::tr("“%1” can't be written: %2").arg(QFileInfo(path).fileName(), f.errorString());
    if (f.write(bytes) != bytes.size()) {
        f.cancelWriting();
        return QObject::tr("“%1” couldn't be written in full.").arg(QFileInfo(path).fileName());
    }
    if (!f.commit()) return QObject::tr("“%1” couldn't be saved: %2").arg(QFileInfo(path).fileName(), f.errorString());
    const SaveKind *k = saveKind(o.kind);
    if (k && k->details && !o.originalPath.isEmpty() && QFileInfo::exists(o.originalPath))
        copyDetails(o.originalPath, path, o.keepDetails, o.keepLocation);   // a kind that can't carry them isn't an error
    return {};
}

qint64 estimateSize(const QImage &sample, QSize fullSize, const SaveOptions &o)
{
    if (sample.isNull() || fullSize.isEmpty()) return 0;
    const QByteArray b = encode(sample, o);
    if (b.isEmpty()) return 0;
    // The header and tables don't grow with the picture
    const qint64 fixed = o.kind == "jpeg" ? 600 : o.kind == "gif" ? 800 : 300;
    const double ratio = double(fullSize.width()) * fullSize.height() / (double(sample.width()) * sample.height());
    return fixed + qint64(std::max(0.0, (b.size() - fixed) * ratio));
}

// ---- GIF ---------------------------------------------------------------------------------------------

namespace
{
struct Box {
    int lo[3], hi[3];
    std::vector<int> colours;     // 15-bit colour ids
    qint64 count = 0;
};

// Median cut over the 15-bit colours that occur (weighted by how often)
std::vector<QRgb> medianCut(const std::vector<quint32> &hist, int maxColours, std::vector<int> &remap)
{
    std::vector<int> used;
    for (int c = 0; c < 32768; ++c)
        if (hist[c]) used.push_back(c);
    std::vector<Box> boxes(1);
    boxes[0].colours = used;
    auto comp = [](int c, int ch) { return ch == 0 ? (c >> 10) & 31 : ch == 1 ? (c >> 5) & 31 : c & 31; };
    auto fit = [&](Box &b) {
        for (int ch = 0; ch < 3; ++ch) { b.lo[ch] = 31; b.hi[ch] = 0; }
        b.count = 0;
        for (int c : b.colours) {
            for (int ch = 0; ch < 3; ++ch) { b.lo[ch] = std::min(b.lo[ch], comp(c, ch)); b.hi[ch] = std::max(b.hi[ch], comp(c, ch)); }
            b.count += hist[c];
        }
    };
    fit(boxes[0]);
    while (int(boxes.size()) < maxColours) {
        // split the box with the widest spread (weighted by pixels)
        int bi = -1;
        double bestV = 0;
        for (int i = 0; i < int(boxes.size()); ++i) {
            const Box &b = boxes[i];
            if (b.colours.size() < 2) continue;
            const int span = std::max({b.hi[0] - b.lo[0], b.hi[1] - b.lo[1], b.hi[2] - b.lo[2]});
            const double v = double(span) * std::sqrt(double(b.count));
            if (v > bestV) { bestV = v; bi = i; }
        }
        if (bi < 0) break;
        Box &b = boxes[bi];
        int ch = 0;
        for (int c = 1; c < 3; ++c)
            if (b.hi[c] - b.lo[c] > b.hi[ch] - b.lo[ch]) ch = c;
        std::sort(b.colours.begin(), b.colours.end(), [&](int x, int y) { return comp(x, ch) < comp(y, ch); });
        qint64 half = b.count / 2, acc = 0;
        size_t cut = 1;
        for (size_t i = 0; i < b.colours.size(); ++i) {
            acc += hist[b.colours[i]];
            if (acc >= half) { cut = std::clamp<size_t>(i + 1, 1, b.colours.size() - 1); break; }
        }
        Box nb;
        nb.colours.assign(b.colours.begin() + cut, b.colours.end());
        b.colours.resize(cut);
        fit(b);
        fit(nb);
        boxes.push_back(std::move(nb));
    }
    std::vector<QRgb> pal;
    remap.assign(32768, 0);
    for (size_t i = 0; i < boxes.size(); ++i) {
        double r = 0, g = 0, bl = 0, n = 0;
        for (int c : boxes[i].colours) {
            const double w = hist[c];
            r += ((c >> 10) & 31) * w; g += ((c >> 5) & 31) * w; bl += (c & 31) * w; n += w;
            remap[c] = int(i);
        }
        if (n <= 0) n = 1;
        auto to8 = [](double v5) { return std::clamp(int(std::lround(v5 * 255.0 / 31.0)), 0, 255); };
        pal.push_back(qRgb(to8(r / n), to8(g / n), to8(bl / n)));
    }
    return pal;
}

// GIF's LZW, codes packed least significant bit first into blocks of at most 255 bytes
class LzwWriter
{
  public:
    explicit LzwWriter(QByteArray &out) : m_out(out) {}
    void encode(const std::vector<uchar> &px, int minCode)
    {
        const int clear = 1 << minCode, eoi = clear + 1;
        int codeSize = minCode + 1, next = eoi + 1;
        constexpr int HSIZE = 5003;
        std::vector<int> hkey(HSIZE, -1);
        std::vector<int> hcode(HSIZE, 0);
        auto reset = [&] {
            std::fill(hkey.begin(), hkey.end(), -1);
            codeSize = minCode + 1;
            next = eoi + 1;
        };
        put(clear, codeSize);
        if (px.empty()) { put(eoi, codeSize); flush(); return; }
        int prefix = px[0];
        for (size_t i = 1; i < px.size(); ++i) {
            const int c = px[i];
            const int key = (prefix << 8) | c;
            int h = ((c << 4) ^ prefix) % HSIZE;
            const int step = h == 0 ? 1 : HSIZE - h;
            bool found = false;
            while (hkey[h] >= 0) {
                if (hkey[h] == key) { prefix = hcode[h]; found = true; break; }
                h -= step;
                if (h < 0) h += HSIZE;
            }
            if (found) continue;
            put(prefix, codeSize);
            if (next < 4096) {
                hkey[h] = key;
                hcode[h] = next;
                if (next == (1 << codeSize) && codeSize < 12) ++codeSize;
                ++next;
            } else {
                put(clear, codeSize);
                reset();
            }
            prefix = c;
        }
        put(prefix, codeSize);
        // the decoder grows its code size one code later: keep in step for EOI
        if (next == (1 << codeSize) && codeSize < 12) ++codeSize;
        put(eoi, codeSize);
        flush();
    }

  private:
    void put(int code, int size)
    {
        m_acc |= quint32(code) << m_bits;
        m_bits += size;
        while (m_bits >= 8) {
            byte(uchar(m_acc & 0xFF));
            m_acc >>= 8;
            m_bits -= 8;
        }
    }
    void byte(uchar b)
    {
        m_block.append(char(b));
        if (m_block.size() == 255) emitBlock();
    }
    void emitBlock()
    {
        if (m_block.isEmpty()) return;
        m_out.append(char(m_block.size()));
        m_out.append(m_block);
        m_block.clear();
    }
    void flush()
    {
        if (m_bits > 0) byte(uchar(m_acc & 0xFF));
        m_acc = 0;
        m_bits = 0;
        emitBlock();
    }
    QByteArray &m_out;
    QByteArray m_block;
    quint32 m_acc = 0;
    int m_bits = 0;
};

void le16(QByteArray &b, int v)
{
    b.append(char(v & 0xFF));
    b.append(char((v >> 8) & 0xFF));
}
}

QByteArray encodeGif(const QImage &pictureIn)
{
    if (pictureIn.isNull() || pictureIn.width() > 65535 || pictureIn.height() > 65535) return {};
    const QImage img = pictureIn.convertToFormat(QImage::Format_ARGB32);
    const int W = img.width(), H = img.height();
    // Colours in use (5 bits a channel), and whether any pixel is see-through
    std::vector<quint32> hist(32768, 0);
    bool transparent = false;
    for (int y = 0; y < H; ++y) {
        const QRgb *s = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < W; ++x) {
            if (qAlpha(s[x]) < 128) { transparent = true; continue; }
            ++hist[((qRed(s[x]) >> 3) << 10) | ((qGreen(s[x]) >> 3) << 5) | (qBlue(s[x]) >> 3)];
        }
    }
    std::vector<int> box;
    std::vector<QRgb> pal = medianCut(hist, transparent ? 255 : 256, box);
    if (pal.empty()) pal.push_back(qRgb(0, 0, 0));
    // Each 15-bit colour to its nearest palette entry (the box's own is a good start)
    std::vector<uchar> nearest(32768, 0);
    for (int c = 0; c < 32768; ++c) {
        if (!hist[c]) continue;
        const int r = ((c >> 10) & 31) * 255 / 31, g = ((c >> 5) & 31) * 255 / 31, b = (c & 31) * 255 / 31;
        int best = box[c], bestD = INT_MAX;
        for (int i = 0; i < int(pal.size()); ++i) {
            const int dr = qRed(pal[i]) - r, dg = qGreen(pal[i]) - g, db = qBlue(pal[i]) - b;
            const int d = 2 * dr * dr + 4 * dg * dg + 3 * db * db;
            if (d < bestD) { bestD = d; best = i; }
        }
        nearest[c] = uchar(best);
    }
    const int transIndex = transparent ? int(pal.size()) : -1;
    std::vector<uchar> idx(size_t(W) * H);
    for (int y = 0; y < H; ++y) {
        const QRgb *s = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < W; ++x) {
            const QRgb p = s[x];
            idx[size_t(y) * W + x] = qAlpha(p) < 128 ? uchar(transIndex)
                                                     : nearest[((qRed(p) >> 3) << 10) | ((qGreen(p) >> 3) << 5) | (qBlue(p) >> 3)];
        }
    }
    QByteArray out("GIF89a");
    le16(out, W);
    le16(out, H);
    out.append(char(0xF7));      // a global table of 256 colours, 8-bit colour
    out.append(char(0));          // background colour
    out.append(char(0));          // pixel aspect
    for (int i = 0; i < 256; ++i) {
        const QRgb c = i < int(pal.size()) ? pal[i] : qRgb(0, 0, 0);
        out.append(char(qRed(c)));
        out.append(char(qGreen(c)));
        out.append(char(qBlue(c)));
    }
    if (transparent) {
        out.append(char(0x21)); out.append(char(0xF9)); out.append(char(4));
        out.append(char(0x01));   // transparent colour given
        le16(out, 0);
        out.append(char(transIndex));
        out.append(char(0));
    }
    out.append(char(0x2C));
    le16(out, 0); le16(out, 0); le16(out, W); le16(out, H);
    out.append(char(0));          // no local table, not interlaced
    out.append(char(8));          // LZW minimum code size
    LzwWriter(out).encode(idx, 8);
    out.append(char(0));          // end of the image data
    out.append(char(0x3B));
    return out;
}

// ---- reading and many at once ----------------------------------------------------------------------------

QImage readWithOtherReaders(const QString &path, QByteArray format)
{
    if (format.isEmpty()) format = QFileInfo(path).suffix().toLower().toLatin1();
    if (format.isEmpty()) return {};
    for (const QString &dir : QCoreApplication::libraryPaths()) {
        const QDir plugins(dir + QStringLiteral("/imageformats"));
        for (const QString &file : plugins.entryList({QStringLiteral("*.so")}, QDir::Files, QDir::Name)) {
            QPluginLoader loader(plugins.filePath(file));
            const QJsonArray keys = loader.metaData().value(QStringLiteral("MetaData")).toObject().value(QStringLiteral("Keys")).toArray();
            if (!keys.contains(QString::fromLatin1(format))) continue;
            auto *plugin = qobject_cast<QImageIOPlugin *>(loader.instance());
            if (!plugin) continue;
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly)) return {};
            if (!(plugin->capabilities(&f, format) & QImageIOPlugin::CanRead)) continue;
            std::unique_ptr<QImageIOHandler> handler(plugin->create(&f, format));
            QImage img;
            if (handler && handler->read(&img) && !img.isNull()) return img;
        }
    }
    return {};
}

bool isUnmarkedKind(const QString &path)
{
    return QFileInfo(path).suffix().compare(QLatin1String("tga"), Qt::CaseInsensitive) == 0;
}

QImage readUnmarkedKind(const QString &path)
{
    return isUnmarkedKind(path) ? readWithOtherReaders(path, "tga") : QImage();
}

QImage readPicture(const QString &path, QString *error)
{
    QImageReader::setAllocationLimit(1024);
    QImage img = readUnmarkedKind(path);
    if (img.isNull()) {
        QImageReader r(path);
        r.setAutoTransform(true);
        img = r.read();
        if (img.isNull()) img = readWithOtherReaders(path, r.format());
        if (img.isNull()) {
            if (error) *error = r.errorString();
            return {};
        }
    }
    const QColorSpace cs = img.colorSpace();
    img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    img.setColorSpace(cs);
    return img;
}

BatchResult runBatch(const BatchJob &job, const std::atomic_bool &stop,
                     const std::function<void(int, int, const QString &, const QString &)> &progress)
{
    BatchResult res;
    const int total = int(job.paths.size());
    QDir().mkpath(job.folder);
    const SaveKind *kind = saveKind(job.save.kind);
    const QString suffix = kind ? kind->suffix : QStringLiteral("jpg");
    const int digits = std::max(2, int(QString::number(total).size()));
    for (int i = 0; i < total; ++i) {
        if (stop) break;
        const QString src = job.paths[i];
        res.bytesIn += QFileInfo(src).size();
        QString err;
        QImage img;
        if (job.upright) img = readPicture(src, &err);
        else {
            QImageReader::setAllocationLimit(1024);
            QImageReader r(src);
            r.setAutoTransform(false);
            img = readUnmarkedKind(src);
            if (img.isNull()) img = r.read();
            if (img.isNull()) img = readWithOtherReaders(src, r.format());
            img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            if (img.isNull()) err = r.errorString();
        }
        QString written;
        if (img.isNull()) {
            ++res.failed;
            res.errors << QObject::tr("%1: %2").arg(QFileInfo(src).fileName(), err);
            if (progress) progress(i + 1, total, QString(), err);
            continue;
        }
        if (job.longestSide > 0 && std::max(img.width(), img.height()) > job.longestSide)
            img = resized(img, img.size().scaled(job.longestSide, job.longestSide, Qt::KeepAspectRatio), true);
        QString name = job.pattern;
        name.replace("{n}", QString::number(i + 1).rightJustified(digits, '0'));
        name.replace("{name}", QFileInfo(src).completeBaseName());
        name.replace('/', '-');
        if (name.trimmed().isEmpty()) name = QFileInfo(src).completeBaseName();
        QString path = QDir(job.folder).filePath(name + "." + suffix);
        for (int k = 2; QFileInfo::exists(path) && k < 10000; ++k) path = QDir(job.folder).filePath(QStringLiteral("%1 (%2).%3").arg(name).arg(k).arg(suffix));
        SaveOptions o = job.save;
        o.originalPath = src;
        err = savePicture(img, path, o);
        if (err.isEmpty()) {
            ++res.done;
            res.bytesOut += QFileInfo(path).size();
            res.written << path;
            written = path;
        } else {
            ++res.failed;
            res.errors << QObject::tr("%1: %2").arg(QFileInfo(src).fileName(), err);
        }
        if (progress) progress(i + 1, total, written, err);
    }
    return res;
}
}
