#include "reader.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QImageWriter>
#include <QJsonArray>

#include <taglib/aifffile.h>
#include <taglib/apefile.h>
#include <taglib/asffile.h>
#include <taglib/dsdifffile.h>
#include <taglib/dsffile.h>
#include <taglib/fileref.h>
#include <taglib/flacfile.h>
#include <taglib/mp4file.h>
#include <taglib/mpcfile.h>
#include <taglib/mpegfile.h>
#include <taglib/oggflacfile.h>
#include <taglib/opusfile.h>
#include <taglib/speexfile.h>
#include <taglib/tfilestream.h>
#include <taglib/tpropertymap.h>
#include <taglib/trueaudiofile.h>
#include <taglib/vorbisfile.h>
#include <taglib/wavfile.h>
#include <taglib/wavpackfile.h>

#include <cmath>

namespace scan
{
namespace
{
constexpr qint64 kMaxPicture = 32 << 20;   // a cover bigger than this isn't read

QString q(const TagLib::String &s) { return QString::fromUtf8(s.toCString(true)).trimmed(); }

// A property's values; several (two artists) are joined with ", "
QString value(const TagLib::PropertyMap &pm, const char *key)
{
    const auto it = pm.find(key);
    if (it == pm.end()) return {};
    QStringList parts;
    for (const TagLib::String &s : it->second)
        if (!q(s).isEmpty()) parts << q(s);
    return parts.join(QStringLiteral(", "));
}

// "3/12" → 3 (and 12 in *total)
int number(const QString &text, int *total = nullptr)
{
    const QString a = text.section(u'/', 0, 0).trimmed();
    if (total && text.contains(u'/')) *total = text.section(u'/', 1, 1).trimmed().toInt();
    return a.toInt();
}

// "-6.50 dB" → -6.5; nothing → NaN (left out of the line)
double decibels(const QString &text)
{
    QString t = text;
    t.remove(QStringLiteral("dB"), Qt::CaseInsensitive);
    bool ok = false;
    const double v = t.trimmed().toDouble(&ok);
    return ok && std::isfinite(v) ? v : NAN;
}

QByteArray jpeg(const QImage &img, int quality)
{
    QByteArray bytes;
    QBuffer buf(&bytes);
    buf.open(QIODevice::WriteOnly);
    QImageWriter w(&buf, "jpeg");
    w.setQuality(quality);
    w.setOptimizedWrite(true);
    return w.write(img) ? bytes : QByteArray();
}

// Decoded with the decoder its first bytes name, and only that one: Qt isn't
// asked to guess (which would try every image plugin there is)
QImage decode(const QByteArray &bytes, const QByteArray &kind)
{
    if (kind.isEmpty()) return {};
    QBuffer buf;
    buf.setData(bytes);
    buf.open(QIODevice::ReadOnly);
    QImageReader r(&buf, kind);
    r.setAutoDetectImageFormat(false);
    r.setDecideFormatFromContent(false);
    r.setAutoTransform(true);
    // Big covers decode straight to a smaller size where the decoder can (JPEG)
    const QSize size = r.size();
    if (size.isValid() && (size.width() > 2048 || size.height() > 2048)) r.setScaledSize(size.scaled(1024, 1024, Qt::KeepAspectRatio));
    QImage img = r.read();
    if (img.isNull()) return {};
    return img.convertToFormat(img.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32);
}

// On a white ground (JPEG has no transparency), fitted into size × size
QImage fitted(const QImage &img, int size)
{
    QImage out = img.width() > size || img.height() > size ? img.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation) : img;
    if (out.hasAlphaChannel()) {
        QImage flat(out.size(), QImage::Format_RGB32);
        flat.fill(Qt::white);
        for (int y = 0; y < out.height(); ++y) {
            const QRgb *src = reinterpret_cast<const QRgb *>(out.constScanLine(y));
            QRgb *dst = reinterpret_cast<QRgb *>(flat.scanLine(y));
            for (int x = 0; x < out.width(); ++x) {
                const int a = qAlpha(src[x]);
                dst[x] = qRgb((qRed(src[x]) * a + 255 * (255 - a)) / 255, (qGreen(src[x]) * a + 255 * (255 - a)) / 255,
                              (qBlue(src[x]) * a + 255 * (255 - a)) / 255);
            }
        }
        out = flat;
    }
    return out;
}

// The folder's own picture: cover, folder, front or album, as JPEG, PNG or WebP, any case
QByteArray folderPicture(const QString &folder, Memo &memo)
{
    const auto it = memo.folderArt.constFind(folder);
    if (it != memo.folderArt.constEnd()) return *it;
    QByteArray found;
    const QStringList names = QDir(folder).entryList(QDir::Files | QDir::Readable);
    for (const char *base : {"cover", "folder", "front", "album"}) {
        for (const QString &name : names) {
            const QString lower = name.toLower();
            if (lower != QLatin1String(base) + QLatin1String(".jpg") && lower != QLatin1String(base) + QLatin1String(".jpeg")
                && lower != QLatin1String(base) + QLatin1String(".png") && lower != QLatin1String(base) + QLatin1String(".webp"))
                continue;
            QFile f(folder + u'/' + name);
            if (f.size() > kMaxPicture || !f.open(QIODevice::ReadOnly)) continue;
            found = f.readAll();
            if (!pictureKind(found).isEmpty()) break;
            found.clear();
        }
        if (!found.isEmpty()) break;
    }
    memo.folderArt.insert(folder, found);
    return found;
}

QJsonObject artLine(const QByteArray &bytes, const QString &source, Memo &memo)
{
    const QString key = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex());
    QJsonObject art{{"key", key}, {"source", source}};
    if (memo.sentArt.contains(key)) return art;
    const QImage img = decode(bytes, pictureKind(bytes));
    if (img.isNull()) return {};
    const QByteArray large = jpeg(fitted(img, 512), 88), small = jpeg(fitted(img, 128), 85);
    if (large.isEmpty() || small.isEmpty()) return {};
    memo.sentArt.insert(key);
    art.insert("width", img.width());
    art.insert("height", img.height());
    art.insert("large", QString::fromLatin1(large.toBase64()));
    art.insert("small", QString::fromLatin1(small.toBase64()));
    return art;
}

// The codec's name and its bits per sample, from the kind of file TagLib found
void describeSound(TagLib::File *file, QJsonObject &audio)
{
    QString codec;
    int bits = 0;
    if (auto *f = dynamic_cast<TagLib::MPEG::File *>(file)) {
        codec = f->audioProperties() && f->audioProperties()->layer() == 2 ? QStringLiteral("MP2") : QStringLiteral("MP3");
    } else if (auto *f = dynamic_cast<TagLib::MP4::File *>(file)) {
        const auto *p = f->audioProperties();
        codec = p && p->codec() == TagLib::MP4::Properties::ALAC ? QStringLiteral("ALAC") : QStringLiteral("AAC");
        if (p && p->codec() == TagLib::MP4::Properties::ALAC) bits = p->bitsPerSample();
    } else if (auto *f = dynamic_cast<TagLib::FLAC::File *>(file)) {
        codec = QStringLiteral("FLAC");
        if (f->audioProperties()) bits = f->audioProperties()->bitsPerSample();
    } else if (auto *f = dynamic_cast<TagLib::Ogg::FLAC::File *>(file)) {
        codec = QStringLiteral("FLAC");
        if (f->audioProperties()) bits = f->audioProperties()->bitsPerSample();
    } else if (dynamic_cast<TagLib::Ogg::Vorbis::File *>(file)) {
        codec = QStringLiteral("Vorbis");
    } else if (dynamic_cast<TagLib::Ogg::Opus::File *>(file)) {
        codec = QStringLiteral("Opus");
    } else if (dynamic_cast<TagLib::Ogg::Speex::File *>(file)) {
        codec = QStringLiteral("Speex");
    } else if (auto *f = dynamic_cast<TagLib::ASF::File *>(file)) {
        const auto *p = f->audioProperties();
        codec = p && p->codec() == TagLib::ASF::Properties::WMA9Lossless ? QStringLiteral("WMA Lossless")
              : p && p->codec() == TagLib::ASF::Properties::WMA9Pro      ? QStringLiteral("WMA Pro")
                                                                         : QStringLiteral("WMA");
        if (p) bits = p->bitsPerSample();
    } else if (auto *f = dynamic_cast<TagLib::APE::File *>(file)) {
        codec = QStringLiteral("Monkey's Audio");
        if (f->audioProperties()) bits = f->audioProperties()->bitsPerSample();
    } else if (auto *f = dynamic_cast<TagLib::WavPack::File *>(file)) {
        codec = QStringLiteral("WavPack");
        if (f->audioProperties()) bits = f->audioProperties()->bitsPerSample();
    } else if (auto *f = dynamic_cast<TagLib::RIFF::AIFF::File *>(file)) {
        codec = f->audioProperties() && f->audioProperties()->isAiffC() ? QStringLiteral("AIFF-C") : QStringLiteral("AIFF");
        if (f->audioProperties()) bits = f->audioProperties()->bitsPerSample();
    } else if (auto *f = dynamic_cast<TagLib::RIFF::WAV::File *>(file)) {
        codec = QStringLiteral("WAV");
        if (f->audioProperties()) bits = f->audioProperties()->bitsPerSample();
    } else if (dynamic_cast<TagLib::DSF::File *>(file) || dynamic_cast<TagLib::DSDIFF::File *>(file)) {
        codec = QStringLiteral("DSD");
        bits = 1;
    } else if (dynamic_cast<TagLib::MPC::File *>(file)) {
        codec = QStringLiteral("Musepack");
    } else if (auto *f = dynamic_cast<TagLib::TrueAudio::File *>(file)) {
        codec = QStringLiteral("TTA");
        if (f->audioProperties()) bits = f->audioProperties()->bitsPerSample();
    }
    audio.insert("codec", codec);
    if (bits > 0) audio.insert("bits", bits);
}
}

QByteArray pictureKind(const QByteArray &b)
{
    if (b.startsWith("\xFF\xD8\xFF")) return "jpeg";
    if (b.startsWith("\x89PNG\r\n\x1A\n")) return "png";
    if (b.startsWith("GIF87a") || b.startsWith("GIF89a")) return "gif";
    if (b.size() > 12 && b.startsWith("RIFF") && b.mid(8, 4) == "WEBP") return "webp";
    if (b.startsWith("BM")) return "bmp";
    return {};
}

void warmUp()
{
    // Each decoder cover art may need is loaded now, the way a cover would load
    // it later: sealed, the scanner can't load a library (no executable memory)
    QImageReader::setAllocationLimit(256);
    QImage tiny(16, 16, QImage::Format_RGB32);
    tiny.fill(QColor(90, 120, 160));
    for (const char *kind : {"jpeg", "png", "webp", "bmp"}) {
        QByteArray bytes;
        QBuffer buf(&bytes);
        buf.open(QIODevice::WriteOnly);
        QImageWriter(&buf, kind).write(tiny);
        decode(bytes, kind);
    }
    // Qt writes no GIFs: a 1×1 one of its own
    static const char gif[] = "GIF89a\x01\x00\x01\x00\x80\x00\x00\x00\x00\x00\xff\xff\xff\x21\xf9\x04\x01\x00\x00\x00\x00"
                              "\x2c\x00\x00\x00\x00\x01\x00\x01\x00\x00\x02\x02\x44\x01\x00\x3b";
    decode(QByteArray(gif, sizeof gif - 1), "gif");
    jpeg(fitted(tiny.scaled(64, 64), 32), 85);
}

bool decodesPicture()
{
    QImage img(600, 400, QImage::Format_ARGB32);
    img.fill(QColor(30, 80, 140, 200));
    for (const char *kind : {"jpeg", "png"}) {
        QByteArray bytes;
        QBuffer buf(&bytes);
        buf.open(QIODevice::WriteOnly);
        if (!QImageWriter(&buf, kind).write(img)) return false;
        const QImage back = decode(bytes, pictureKind(bytes));
        if (back.size() != img.size()) return false;
        if (jpeg(fitted(back, 128), 85).isEmpty()) return false;
    }
    return true;
}

QJsonObject readFile(const QString &path, Memo &memo)
{
    QJsonObject line{{"path", path}};
    auto fail = [&line](const QString &why) {
        line.insert("ok", false);
        line.insert("error", why);
        return line;
    };
    const QByteArray name = QFile::encodeName(path);
    // Read only: TagLib would otherwise try to open it for writing first
    TagLib::FileStream stream(name.constData(), true);
    if (!stream.isOpen()) return fail(QStringLiteral("can't be read"));
    TagLib::FileRef ref(&stream, true, TagLib::AudioProperties::Average);
    if (ref.isNull() || !ref.file() || !ref.file()->isValid()) return fail(QStringLiteral("not a sound file TagLib knows"));

    const TagLib::PropertyMap pm = ref.properties();
    QJsonObject tags;
    // A file's words, never at any length: a doctored tag can't flood the app
    // (names to 1,000 characters, words of a song to 64,000)
    auto put = [&tags](const char *key, const QString &v) {
        if (v.isEmpty()) return;
        const qsizetype most = qstrcmp(key, "lyrics") == 0 ? 64000 : qstrcmp(key, "comment") == 0 ? 4000 : 1000;
        tags.insert(key, v.size() > most ? v.left(most) : v);
    };
    put("title", value(pm, "TITLE"));
    put("artist", value(pm, "ARTIST"));
    put("album", value(pm, "ALBUM"));
    put("albumArtist", value(pm, "ALBUMARTIST"));
    put("genre", value(pm, "GENRE"));
    put("composer", value(pm, "COMPOSER"));
    put("comment", value(pm, "COMMENT"));
    QString lyrics = value(pm, "LYRICS");
    if (lyrics.isEmpty())
        for (const auto &[key, values] : pm)
            if (q(key).startsWith(QLatin1String("LYRICS:")) && !values.isEmpty()) { lyrics = q(values.front()); break; }
    put("lyrics", lyrics);
    const QString date = value(pm, "DATE").isEmpty() ? value(pm, "ORIGINALDATE") : value(pm, "DATE");
    if (const int year = date.left(4).toInt(); year > 0) tags.insert("year", year);
    int tracks = 0, discs = 0;
    if (const int t = number(value(pm, "TRACKNUMBER"), &tracks); t > 0) tags.insert("track", t);
    if (tracks <= 0) tracks = number(value(pm, "TRACKTOTAL").isEmpty() ? value(pm, "TOTALTRACKS") : value(pm, "TRACKTOTAL"));
    if (tracks > 0) tags.insert("tracks", tracks);
    if (const int d = number(value(pm, "DISCNUMBER"), &discs); d > 0) tags.insert("disc", d);
    if (discs <= 0) discs = number(value(pm, "DISCTOTAL").isEmpty() ? value(pm, "TOTALDISCS") : value(pm, "DISCTOTAL"));
    if (discs > 0) tags.insert("discs", discs);
    const struct { const char *tag, *key; } gains[] = {{"REPLAYGAIN_TRACK_GAIN", "rgTrackGain"}, {"REPLAYGAIN_TRACK_PEAK", "rgTrackPeak"},
                                                       {"REPLAYGAIN_ALBUM_GAIN", "rgAlbumGain"}, {"REPLAYGAIN_ALBUM_PEAK", "rgAlbumPeak"}};
    for (const auto &g : gains)
        if (const double v = decibels(value(pm, g.tag)); std::isfinite(v)) tags.insert(g.key, v);
    line.insert("tags", tags);

    QJsonObject audio;
    if (const TagLib::AudioProperties *p = ref.audioProperties()) {
        audio.insert("length", p->lengthInMilliseconds() / 1000.0);
        audio.insert("bitrate", p->bitrate());
        audio.insert("rate", p->sampleRate());
        audio.insert("channels", p->channels());
    }
    describeSound(ref.file(), audio);
    line.insert("audio", audio);

    // The front cover in the file, else the first picture, else the folder's
    QByteArray picture;
    QString source = QStringLiteral("embedded");
    const TagLib::List<TagLib::VariantMap> pictures = ref.complexProperties("PICTURE");
    for (const TagLib::VariantMap &p : pictures) {
        const TagLib::ByteVector data = p.value("data").toByteVector();
        if (data.isEmpty() || qint64(data.size()) > kMaxPicture) continue;
        const bool front = p.value("pictureType").toString() == "Front Cover";
        if (picture.isEmpty() || front) picture = QByteArray(data.data(), int(data.size()));
        if (front) break;
    }
    if (picture.isEmpty() || pictureKind(picture).isEmpty()) {
        picture = folderPicture(QFileInfo(path).absolutePath(), memo);
        source = QStringLiteral("folder");
    }
    if (!picture.isEmpty()) {
        const QJsonObject art = artLine(picture, source, memo);
        if (!art.isEmpty()) line.insert("art", art);
    }
    line.insert("ok", true);
    return line;
}
}
