#include "media.h"

#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>

namespace media
{
namespace
{
const QStringList kTextSubs{QStringLiteral("subrip"), QStringLiteral("ass"), QStringLiteral("ssa"), QStringLiteral("webvtt"),
                            QStringLiteral("mov_text"), QStringLiteral("text"), QStringLiteral("srt")};
const QStringList kPictureSubs{QStringLiteral("hdmv_pgs_subtitle"), QStringLiteral("dvd_subtitle"), QStringLiteral("dvb_subtitle"),
                               QStringLiteral("xsub")};
const QStringList kSubExtensions{QStringLiteral("srt"), QStringLiteral("vtt"), QStringLiteral("ass"), QStringLiteral("ssa")};

bool isMp4(const Probe &p) { return p.format.contains(QLatin1String("mp4")) || p.format.contains(QLatin1String("mov")); }

bool videoOk(const Stream &s, const Capabilities &c, QString *why)
{
    const bool big = s.height > 1088 || s.width > 1920;
    if (s.codec == QLatin1String("h264")) {
        if (s.bits > 8 || s.profile.contains(QLatin1String("10")) || s.profile.contains(QLatin1String("4:2:2")) || s.profile.contains(QLatin1String("4:4:4"))) {
            *why = QStringLiteral("10-bit H.264");
            return false;
        }
        if (s.level > (c.h264Level42 ? 42 : 41) && !(c.hevc && s.level <= 51)) {
            *why = QStringLiteral("H.264 level %1").arg(s.level / 10.0);
            return false;
        }
        if (big && !c.hevc) {
            *why = QStringLiteral("larger than this TV's player takes");
            return false;
        }
        return true;
    }
    if (s.codec == QLatin1String("vp8")) return !big;
    if (s.codec == QLatin1String("vp9")) return c.vp9 && s.bits <= 10;
    if (s.codec == QLatin1String("hevc")) return c.hevc && s.bits <= 10;
    if (s.codec == QLatin1String("av1")) return c.av1;
    *why = codecName(s.codec);
    return false;
}

bool audioOk(const Stream &s, bool mp4)
{
    const QString &c = s.codec;
    if (s.channels > 6) return false;
    if (c == QLatin1String("aac") || c == QLatin1String("mp3")) return true;
    if (c == QLatin1String("opus") || c == QLatin1String("vorbis") || c == QLatin1String("flac")) return true;
    // Plain PCM plays from WAV, not from MP4
    if (c.startsWith(QLatin1String("pcm_s16")) || c == QLatin1String("pcm_u8")) return !mp4;
    return false;   // AC-3, E-AC-3, DTS, TrueHD...: depends on the TV behind; converted
}

QString hhmmss(double t)
{
    if (t < 0) t = 0;
    const qint64 ms = qint64(t * 1000 + 0.5);
    return QStringLiteral("%1:%2:%3.%4")
        .arg(ms / 3600000, 2, 10, QLatin1Char('0'))
        .arg(ms / 60000 % 60, 2, 10, QLatin1Char('0'))
        .arg(ms / 1000 % 60, 2, 10, QLatin1Char('0'))
        .arg(ms % 1000, 3, 10, QLatin1Char('0'));
}

double parseCueTime(const QString &s, bool *ok)
{
    // hh:mm:ss.mmm or mm:ss.mmm
    const QStringList parts = s.split(QLatin1Char(':'));
    *ok = parts.size() == 2 || parts.size() == 3;
    if (!*ok) return 0;
    double t = 0;
    for (const QString &p : parts) {
        bool good = false;
        const double v = QString(p).replace(QLatin1Char(','), QLatin1Char('.')).toDouble(&good);
        *ok = *ok && good;
        t = t * 60 + v;
    }
    return t;
}
}

Capabilities Capabilities::forModel(const QString &model)
{
    Capabilities c;
    const QString m = model.toLower();
    // The first three Chromecasts (model "Chromecast"), Nest displays and
    // speakers decode H.264 (and VP8); everything newer (Ultra, Google TV,
    // TVs with Google TV or Android TV inside) also HEVC and VP9
    const bool basic = m == QLatin1String("chromecast") || m.contains(QLatin1String("nest")) || m.contains(QLatin1String("audio"))
                       || m.contains(QLatin1String("home")) || m.isEmpty();
    if (!basic) {
        c.hevc = c.vp9 = true;
        c.h264Level42 = true;
    }
    c.av1 = m.contains(QLatin1String("streamer")) || m.contains(QLatin1String("chromecast hd"));
    return c;
}

QString codecName(const QString &codec)
{
    static const QHash<QString, QString> names{
        {"h264", "H.264"}, {"hevc", "HEVC"}, {"vp8", "VP8"}, {"vp9", "VP9"}, {"av1", "AV1"}, {"mpeg4", "MPEG-4 (DivX)"},
        {"msmpeg4v3", "DivX 3"}, {"mpeg2video", "MPEG-2"}, {"mpeg1video", "MPEG-1"}, {"wmv3", "Windows Media"}, {"vc1", "VC-1"},
        {"theora", "Theora"}, {"prores", "ProRes"}, {"aac", "AAC"}, {"mp3", "MP3"}, {"opus", "Opus"}, {"vorbis", "Vorbis"},
        {"flac", "FLAC"}, {"ac3", "Dolby Digital"}, {"eac3", "Dolby Digital Plus"}, {"dts", "DTS"}, {"truehd", "Dolby TrueHD"},
        {"wmav2", "Windows Media Audio"}, {"alac", "Apple Lossless"}};
    if (codec.startsWith(QLatin1String("pcm_"))) return QStringLiteral("PCM");
    return names.value(codec, codec.toUpper());
}

Probe parseProbe(const QByteArray &json)
{
    Probe p;
    QJsonParseError err;
    const QJsonObject root = QJsonDocument::fromJson(json, &err).object();
    if (err.error != QJsonParseError::NoError) {
        p.error = QStringLiteral("ffprobe said something unreadable");
        return p;
    }
    const QJsonObject format = root.value(QLatin1String("format")).toObject();
    p.format = format.value(QLatin1String("format_name")).toString();
    p.duration = format.value(QLatin1String("duration")).toString().toDouble();
    p.title = format.value(QLatin1String("tags")).toObject().value(QLatin1String("title")).toString();
    for (const QJsonValue &v : root.value(QLatin1String("streams")).toArray()) {
        const QJsonObject o = v.toObject();
        const QJsonObject disp = o.value(QLatin1String("disposition")).toObject();
        if (disp.value(QLatin1String("attached_pic")).toInt()) continue;   // cover art, not a picture to play
        Stream s;
        s.index = o.value(QLatin1String("index")).toInt(-1);
        s.type = o.value(QLatin1String("codec_type")).toString();
        s.codec = o.value(QLatin1String("codec_name")).toString();
        s.profile = o.value(QLatin1String("profile")).toString();
        s.level = o.value(QLatin1String("level")).toInt();
        s.width = o.value(QLatin1String("width")).toInt();
        s.height = o.value(QLatin1String("height")).toInt();
        s.channels = o.value(QLatin1String("channels")).toInt();
        s.pixfmt = o.value(QLatin1String("pix_fmt")).toString();
        s.bits = (s.pixfmt.contains(QLatin1String("10")) || s.pixfmt.contains(QLatin1String("12"))) ? 10 : 8;
        const QJsonObject tags = o.value(QLatin1String("tags")).toObject();
        s.language = tags.value(QLatin1String("language")).toString();
        s.title = tags.value(QLatin1String("title")).toString();
        s.isDefault = disp.value(QLatin1String("default")).toInt() != 0;
        if (s.index >= 0) p.streams.append(s);
    }
    p.ok = !p.streams.isEmpty();
    if (!p.ok) p.error = QStringLiteral("there's no picture or sound in it");
    return p;
}

Probe probe(const QString &path)
{
    QProcess ff;
    ff.start(QStringLiteral("ffprobe"), {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-print_format"), QStringLiteral("json"),
                                         QStringLiteral("-show_format"), QStringLiteral("-show_streams"), QStringLiteral("--"), path});
    if (!ff.waitForFinished(15000)) {
        ff.kill();
        Probe p;
        p.error = QStringLiteral("reading the file took too long");
        return p;
    }
    if (ff.exitCode() != 0) {
        Probe p;
        p.error = QStringLiteral("it isn't a video or sound file ffmpeg knows");
        return p;
    }
    return parseProbe(ff.readAllStandardOutput());
}

Plan plan(const QString &path, const Probe &p, const Capabilities &caps, int audioIndex)
{
    Plan pl;
    pl.duration = p.duration;
    const QFileInfo fi(path);
    const QString ext = fi.suffix().toLower();
    const Stream *v = nullptr, *a = nullptr;
    for (const Stream &s : p.streams) {
        if (s.type == QLatin1String("video") && !v) v = &s;
        if (s.type == QLatin1String("audio")) {
            if (audioIndex >= 0 ? s.index == audioIndex : (!a || (s.isDefault && !a->isDefault))) a = &s;
        }
    }
    if (!v && !a) {
        pl.why = QStringLiteral("There's no picture or sound in it.");
        return pl;
    }
    pl.video = v ? v->index : -1;
    pl.videoCodec = v ? v->codec : QString();
    pl.audio = a ? a->index : -1;
    pl.audioOnly = !v;
    QString vWhy;
    const bool vOk = !v || videoOk(*v, caps, &vWhy);
    const bool mp4 = isMp4(p);
    const bool webm = ext == QLatin1String("webm");
    const bool aOk = !a || audioOk(*a, mp4);

    pl.steps.append(fi.fileName());
    QStringList codecs;
    if (v) codecs << codecName(v->codec);
    if (a) codecs << codecName(a->codec);
    pl.steps.append(codecs.join(QStringLiteral(" · ")));

    pl.copyVideo = vOk;
    pl.copyAudio = aOk;
    if (pl.audioOnly) {
        const bool plain = QStringList{"mp3", "m4a", "aac", "flac", "ogg", "opus", "oga", "wav"}.contains(ext);
        if (aOk && plain) {
            pl.how = Plan::AsIs;
            static const QHash<QString, QString> mimes{{"mp3", "audio/mpeg"}, {"m4a", "audio/mp4"}, {"aac", "audio/aac"}, {"flac", "audio/flac"},
                                                       {"ogg", "audio/ogg"}, {"oga", "audio/ogg"}, {"opus", "audio/ogg"}, {"wav", "audio/wav"}};
            pl.mime = mimes.value(ext);
            pl.steps.append(QStringLiteral("Sent as it is"));
        } else {
            pl.how = aOk ? Plan::Remux : Plan::Transcode;
            pl.mime = QStringLiteral("audio/mp4");
            pl.steps.append(aOk ? QStringLiteral("Repackaged, no loss") : QStringLiteral("Converted as it plays"));
        }
    } else if (vOk && aOk && ((mp4 && v->codec != QLatin1String("vp8")) || (webm && QStringList{"vp8", "vp9", "av1"}.contains(v->codec)))) {
        pl.how = Plan::AsIs;
        pl.mime = webm ? QStringLiteral("video/webm") : QStringLiteral("video/mp4");
        pl.steps.append(QStringLiteral("Sent as it is"));
    } else if (vOk && aOk) {
        pl.how = Plan::Remux;
        pl.mime = v->codec == QLatin1String("vp8") ? QStringLiteral("video/webm") : QStringLiteral("video/mp4");
        pl.steps.append(pl.mime == QLatin1String("video/webm") ? QStringLiteral("Repackaged as WebM, no loss") : QStringLiteral("Repackaged as MP4, no loss"));
    } else {
        pl.how = Plan::Transcode;
        pl.mime = QStringLiteral("video/mp4");
        pl.steps.append(vOk ? QStringLiteral("Sound converted as it plays") : QStringLiteral("Converted as it plays"));
    }
    pl.steps.append(QStringLiteral("TV plays it"));

    // Subtitles: inside the file, then files beside it ("Film.srt", "Film.en.srt")
    for (const Stream &s : p.streams) {
        if (s.type != QLatin1String("subtitle")) continue;
        Subtitle sub;
        sub.id = QStringLiteral("s%1").arg(s.index);
        sub.stream = s.index;
        sub.language = s.language;
        // "eng" → "English", in the person's own language where Qt knows it
        const QLocale::Language lang = QLocale::codeToLanguage(s.language, QLocale::ISO639Part2 | QLocale::ISO639Part1);
        const QString langName = lang != QLocale::AnyLanguage ? QLocale::languageToString(lang) : s.language;
        sub.name = !s.title.isEmpty() ? s.title : !langName.isEmpty() ? langName : QStringLiteral("Subtitles %1").arg(pl.subtitles.size() + 1);
        sub.picture = kPictureSubs.contains(s.codec) || !kTextSubs.contains(s.codec);
        sub.isDefault = s.isDefault;
        pl.subtitles.append(sub);
    }
    const QString base = fi.completeBaseName();
    const QFileInfoList beside = fi.dir().entryInfoList(QDir::Files | QDir::Readable, QDir::Name);
    int n = 0;
    for (const QFileInfo &f : beside) {
        if (!kSubExtensions.contains(f.suffix().toLower())) continue;
        const QString b = f.completeBaseName();
        if (b != base && !b.startsWith(base + QLatin1Char('.'))) continue;
        Subtitle sub;
        sub.id = QStringLiteral("f%1").arg(n++);
        sub.file = f.absoluteFilePath();
        sub.language = b == base ? QString() : b.mid(base.size() + 1);
        sub.name = sub.language.isEmpty() ? f.fileName() : sub.language;
        pl.subtitles.append(sub);
    }
    return pl;
}

QString defaultSubtitle(const Plan &plan)
{
    for (const Subtitle &s : plan.subtitles)
        if (!s.file.isEmpty()) return s.id;
    for (const Subtitle &s : plan.subtitles)
        if (s.isDefault && !s.picture) return s.id;
    return {};
}

QStringList streamArgs(const QString &path, const Plan &plan, double start)
{
    QStringList a{QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"), QStringLiteral("error")};
    if (start > 0.5) a << QStringLiteral("-ss") << QString::number(start, 'f', 3);
    a << QStringLiteral("-i") << path;
    if (plan.video >= 0) a << QStringLiteral("-map") << QStringLiteral("0:%1").arg(plan.video);
    if (plan.audio >= 0) a << QStringLiteral("-map") << QStringLiteral("0:%1").arg(plan.audio);
    const bool webm = plan.mime == QLatin1String("video/webm");
    if (plan.video >= 0) {
        if (plan.copyVideo) {
            a << QStringLiteral("-c:v") << QStringLiteral("copy");
            // HEVC in MP4 must be tagged hvc1 for the TV's player to take it
            if (plan.videoCodec == QLatin1String("hevc")) a << QStringLiteral("-tag:v") << QStringLiteral("hvc1");
        } else {
            // Fast enough to keep ahead of playback on a laptop, 1080p at most
            a << QStringLiteral("-c:v") << QStringLiteral("libx264") << QStringLiteral("-preset") << QStringLiteral("veryfast")
              << QStringLiteral("-crf") << QStringLiteral("21") << QStringLiteral("-maxrate") << QStringLiteral("14M")
              << QStringLiteral("-bufsize") << QStringLiteral("28M") << QStringLiteral("-g") << QStringLiteral("48")
              << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p") << QStringLiteral("-profile:v") << QStringLiteral("high")
              << QStringLiteral("-level:v") << QStringLiteral("4.1")
              << QStringLiteral("-vf") << QStringLiteral("scale='min(1920,iw)':'min(1080,ih)':force_original_aspect_ratio=decrease:force_divisible_by=2");
        }
    }
    if (plan.audio >= 0) {
        if (plan.copyAudio) a << QStringLiteral("-c:a") << QStringLiteral("copy");
        else if (webm) a << QStringLiteral("-c:a") << QStringLiteral("libopus") << QStringLiteral("-b:a") << QStringLiteral("160k");
        else a << QStringLiteral("-c:a") << QStringLiteral("aac") << QStringLiteral("-b:a") << QStringLiteral("192k") << QStringLiteral("-ac") << QStringLiteral("2");
    }
    a << QStringLiteral("-sn") << QStringLiteral("-dn");
    if (webm) {
        a << QStringLiteral("-f") << QStringLiteral("webm") << QStringLiteral("-live") << QStringLiteral("1");
    } else {
        a << QStringLiteral("-f") << QStringLiteral("mp4") << QStringLiteral("-movflags") << QStringLiteral("frag_keyframe+empty_moov+default_base_moof")
          << QStringLiteral("-frag_duration") << QStringLiteral("2000000");
    }
    a << QStringLiteral("pipe:1");
    return a;
}

QStringList subtitleArgs(const QString &path, const Subtitle &s)
{
    QStringList a{QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"), QStringLiteral("error")};
    if (!s.file.isEmpty()) a << QStringLiteral("-i") << s.file << QStringLiteral("-map") << QStringLiteral("0:s:0");
    else a << QStringLiteral("-i") << path << QStringLiteral("-map") << QStringLiteral("0:%1").arg(s.stream);
    a << QStringLiteral("-f") << QStringLiteral("webvtt") << QStringLiteral("pipe:1");
    return a;
}

QByteArray shiftVtt(const QByteArray &vtt, double seconds)
{
    if (seconds <= 0) return vtt;
    static const QRegularExpression cue(QStringLiteral(R"(^\s*([0-9:.,]+)\s+-->\s+([0-9:.,]+)(.*)$)"));
    const QStringList lines = QString::fromUtf8(vtt).split(QLatin1Char('\n'));
    QStringList out;
    bool skipping = false;
    for (const QString &line : lines) {
        const QRegularExpressionMatch m = cue.match(line);
        if (m.hasMatch()) {
            bool ok1 = false, ok2 = false;
            const double a = parseCueTime(m.captured(1), &ok1) - seconds;
            const double b = parseCueTime(m.captured(2), &ok2) - seconds;
            if (ok1 && ok2) {
                skipping = b <= 0;
                if (skipping) {
                    // drop this cue's id line too, if it had one
                    if (!out.isEmpty() && !out.last().trimmed().isEmpty() && !out.last().startsWith(QLatin1String("WEBVTT"))) out.removeLast();
                    continue;
                }
                out.append(hhmmss(a) + QStringLiteral(" --> ") + hhmmss(b) + m.captured(3));
                continue;
            }
        }
        if (skipping) {
            if (line.trimmed().isEmpty()) {
                skipping = false;
                out.append(line);
            }
            continue;
        }
        out.append(line);
    }
    return out.join(QLatin1Char('\n')).toUtf8();
}

bool photoToVideo(const QString &photo, const QString &outMp4, QSize screen, QString *error)
{
    QImageReader reader(photo);
    reader.setAutoTransform(true);   // the camera's rotation
    // Huge panoramas: let the reader shrink while decoding when it can
    const QSize full = reader.size();
    if (full.isValid() && (full.width() > screen.width() * 2 || full.height() > screen.height() * 2))
        reader.setScaledSize(full.scaled(screen * 2, Qt::KeepAspectRatio));
    QImage img = reader.read();
    if (img.isNull()) {
        if (error) *error = reader.errorString();
        return false;
    }
    if (img.width() > screen.width() || img.height() > screen.height())
        img = img.scaled(screen, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    // H.264 wants even sides; transparency goes on black, as on the TV
    const QSize even((img.width() + 1) & ~1, (img.height() + 1) & ~1);
    // Premultiplied colour over black is the colour itself: copy it, drop alpha
    const QImage src = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QImage canvas(even, QImage::Format_RGB32);
    canvas.fill(Qt::black);
    for (int y = 0; y < src.height(); ++y) {
        const auto *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        auto *d = reinterpret_cast<QRgb *>(canvas.scanLine(y));
        for (int x = 0; x < src.width(); ++x) d[x] = s[x] | 0xFF000000u;
    }
    QTemporaryDir tmp;
    if (!tmp.isValid()) {
        if (error) *error = QStringLiteral("no room for a temporary file");
        return false;
    }
    const QString png = tmp.filePath(QStringLiteral("photo.png"));
    if (!canvas.save(png, "PNG", 10)) {
        if (error) *error = QStringLiteral("couldn't write the picture");
        return false;
    }
    QProcess ff;
    ff.setProcessChannelMode(QProcess::MergedChannels);
    // Six frames ten minutes apart: an hour of the same picture, a few hundred KB
    ff.start(QStringLiteral("ffmpeg"),
             {QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-y"),
              QStringLiteral("-loop"), QStringLiteral("1"), QStringLiteral("-framerate"), QStringLiteral("1/600"), QStringLiteral("-i"), png,
              QStringLiteral("-t"), QStringLiteral("3600"), QStringLiteral("-c:v"), QStringLiteral("libx264"), QStringLiteral("-preset"),
              QStringLiteral("medium"), QStringLiteral("-tune"), QStringLiteral("stillimage"), QStringLiteral("-crf"), QStringLiteral("14"),
              QStringLiteral("-vf"), QStringLiteral("scale=out_color_matrix=bt709:out_range=tv,format=yuv420p"),
              QStringLiteral("-colorspace"), QStringLiteral("bt709"), QStringLiteral("-color_primaries"), QStringLiteral("bt709"),
              QStringLiteral("-color_trc"), QStringLiteral("bt709"), QStringLiteral("-profile:v"), QStringLiteral("high"),
              QStringLiteral("-level:v"), QStringLiteral("4.1"), QStringLiteral("-movflags"), QStringLiteral("+faststart"), outMp4});
    if (!ff.waitForFinished(30000) || ff.exitCode() != 0) {
        if (error) *error = QString::fromLocal8Bit(ff.readAll()).trimmed();
        ff.kill();
        return false;
    }
    return true;
}
}
