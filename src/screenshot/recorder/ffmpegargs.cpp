#include "ffmpegargs.h"

namespace rec::ffmpeg {
namespace {

QString num(double v) { return QString::number(v, 'f', 3); }

QStringList common()
{
    // -nostdin: ffmpeg must never wait for keys; errors only, the caller
    // keeps the last lines for its message.
    return {QStringLiteral("-hide_banner"), QStringLiteral("-nostdin"), QStringLiteral("-loglevel"), QStringLiteral("error"),
            QStringLiteral("-y")};
}

}

QStringList record(const QString &format, int fps, const QString &partial, const QString &stems)
{
    const bool webm = format == QLatin1String("webm");
    QStringList a = common();
    // The stream's header says everything about the tracks, so probing can
    // stop at once; a small queue keeps ffmpeg from hoarding frames it can't
    // encode yet (the recorder drops those instead).
    a << "-probesize" << "32" << "-analyzeduration" << "0" << "-thread_queue_size" << "8"
      << "-f" << "matroska" << "-i" << "pipe:0";
    // H.264 and VP9 want even sizes: an odd area loses its last column or row.
    a << "-filter_complex"
      << "[0:v:0]crop=trunc(iw/2)*2:trunc(ih/2)*2,format=yuv420p[v];"
         "[0:a:0][0:a:1]amix=inputs=2:duration=longest:dropout_transition=0:normalize=0[a]";
    // Constant frame rate: where a frame was dropped the one before is shown
    // again, so the picture keeps its place against the sound.
    a << "-map" << "[v]" << "-map" << "[a]" << "-fps_mode" << "cfr" << "-r" << QString::number(fps)
      << "-g" << QString::number(fps * 2)     // a key frame every 2 s keeps trimming and thumbnails quick
      << "-max_muxing_queue_size" << "1024";
    if (webm) {
        a << "-c:v" << "libvpx-vp9" << "-deadline" << "realtime" << "-cpu-used" << "8" << "-row-mt" << "1"
          << "-lag-in-frames" << "0" << "-b:v" << "0" << "-crf" << "32"
          << "-c:a" << "libopus" << "-b:a" << "128k" << "-f" << "webm" << partial;
    } else {
        a << "-c:v" << "libx264" << "-preset" << "veryfast" << "-crf" << "23" << "-pix_fmt" << "yuv420p"
          << "-c:a" << "aac" << "-b:a" << "160k" << "-f" << "matroska" << partial;
    }
    a << "-map" << "0:a:0" << "-map" << "0:a:1" << "-c:a" << "libopus" << "-b:a" << "96k"
      << "-metadata:s:a:0" << "title=Microphone" << "-metadata:s:a:1" << "title=Sound from apps"
      << "-f" << "matroska" << stems;
    return a;
}

QStringList remuxToMp4(const QString &input, const QString &output)
{
    QStringList a = common();
    a << "-i" << input << "-map" << "0" << "-c" << "copy" << "-movflags" << "+faststart" << "-f" << "mp4" << output;
    return a;
}

QStringList exportVideo(const Export &e)
{
    const double length = qMax(0.1, e.end - e.start);
    const int q = e.quality == QLatin1String("smaller") ? 0 : (e.quality == QLatin1String("best") ? 2 : 1);
    const bool gif = e.format == QLatin1String("gif");
    const bool stems = !gif && !e.stems.isEmpty() && (e.sound == Export::MicOnly || e.sound == Export::AppOnly);

    QStringList a = common();
    // Seeking before -i is quick, and exact because the picture is re-encoded.
    a << "-ss" << num(e.start) << "-t" << num(length) << "-i" << e.input;
    if (stems) a << "-ss" << num(e.start) << "-t" << num(length) << "-i" << e.stems;
    a << "-progress" << "pipe:1" << "-nostats";

    if (gif) {
        // Two passes in one graph: the best 256 colours for this clip, then
        // the clip drawn with them. Fewer frames and pixels keep GIFs sane.
        static const int fps[] = {10, 15, 20};
        static const int width[] = {640, 960, 1280};
        a << "-filter_complex"
          << QStringLiteral("[0:v:0]fps=%1,scale='min(%2,iw)':-1:flags=lanczos,split[a][b];"
                            "[a]palettegen=stats_mode=diff[p];"
                            "[b][p]paletteuse=dither=bayer:bayer_scale=5:diff_mode=rectangle")
                 .arg(fps[q]).arg(width[q])
          << "-an" << "-loop" << "0" << "-f" << "gif" << e.output;
        return a;
    }

    a << "-map" << "0:v:0";
    switch (e.sound) {
    case Export::NoSound: a << "-an"; break;
    case Export::Recorded: a << "-map" << "0:a:0?"; break;
    case Export::MicOnly: a << "-map" << (stems ? "1:a:0" : "0:a:0?"); break;
    case Export::AppOnly: a << "-map" << (stems ? "1:a:1" : "0:a:0?"); break;
    }
    if (e.format == QLatin1String("webm")) {
        static const char *crf[] = {"40", "33", "27"};
        a << "-c:v" << "libvpx-vp9" << "-b:v" << "0" << "-crf" << crf[q] << "-deadline" << "good" << "-cpu-used" << "4"
          << "-row-mt" << "1" << "-pix_fmt" << "yuv420p"
          << "-c:a" << "libopus" << "-b:a" << "128k" << "-f" << "webm" << e.output;
    } else {
        static const char *crf[] = {"28", "23", "18"};
        a << "-c:v" << "libx264" << "-preset" << "fast" << "-crf" << crf[q] << "-pix_fmt" << "yuv420p"
          << "-c:a" << "aac" << "-b:a" << "160k" << "-movflags" << "+faststart" << "-f" << "mp4" << e.output;
    }
    return a;
}

QStringList thumbnail(const QString &input, double at, int height, const QString &output)
{
    QStringList a = common();
    a << "-ss" << num(at) << "-i" << input << "-frames:v" << "1" << "-an"
      << "-vf" << QStringLiteral("scale=-2:%1:flags=bilinear").arg(height)
      << "-q:v" << "4" << "-f" << "image2" << "-c:v" << "mjpeg" << output;
    return a;
}

QStringList probe(const QString &input)
{
    return {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-print_format"), QStringLiteral("json"),
            QStringLiteral("-show_format"), QStringLiteral("-show_streams"), input};
}

}
