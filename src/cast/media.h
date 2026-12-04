#pragma once
// What the TV can play, and how a file gets there: as it is (the TV reads the
// file with byte ranges and seeks by itself), repackaged as fragmented MP4
// without touching the picture or sound (Matroska and the like), or
// converted as it plays (codecs the TV doesn't know). ffprobe looks, ffmpeg
// does the work, both already in the image; nothing is written to disk but
// photos, which go as a still video the size of the TV (the TV's own photo
// viewer stops at 720p).
#include <QJsonObject>
#include <QList>
#include <QSize>
#include <QString>
#include <QStringList>

namespace media
{
/** What a Google Cast device's player decodes, guessed from its model name. */
struct Capabilities
{
    bool hevc = false, vp9 = false, av1 = false;
    bool h264Level42 = false;   // 1080p60
    QSize screen{1920, 1080};   // how large a photo goes
    static Capabilities forModel(const QString &model);
};

struct Stream
{
    int index = -1;
    QString type;      // video, audio, subtitle
    QString codec;     // ffprobe's codec_name
    QString profile;
    int level = 0, width = 0, height = 0, bits = 8, channels = 0;
    QString language, title, pixfmt;
    bool isDefault = false;
};

struct Probe
{
    bool ok = false;
    QString error;
    QString format;          // ffprobe's format_name ("matroska,webm", "mov,mp4,m4a,3gp,3g2,mj2", ...)
    double duration = 0;     // seconds, 0 if unknown
    QList<Stream> streams;
    QString title;           // from the file's tags, if any
};

struct Subtitle
{
    QString id;              // "s<stream index>" or "f<n>" for a file next to the video
    QString name, language;
    int stream = -1;         // inside the video
    QString file;            // or beside it (.srt, .vtt, .ass)
    bool picture = false;    // PGS/DVD pictures: the TV can't draw them as text
    bool isDefault = false;  // the file marks it to show by default
};

struct Plan
{
    enum How { AsIs, Remux, Transcode, Unplayable } how = Unplayable;
    QString why;                 // Unplayable: said to the person
    QString mime;                // what the TV is told it gets
    int video = -1, audio = -1;  // stream indexes used
    QString videoCodec;
    bool copyVideo = true, copyAudio = true;
    bool audioOnly = false;
    double duration = 0;
    QStringList steps;           // the "How it gets to the TV" chips: name, codecs, what happens, "TV plays it"
    QList<Subtitle> subtitles;
};

/** Runs ffprobe (blocking, up to 15 s). */
Probe probe(const QString &path);
/** Reads ffprobe's JSON (split out for tests). */
Probe parseProbe(const QByteArray &json);

/** How to get this file to a device with these capabilities. audioIndex/-1: the default track. */
Plan plan(const QString &path, const Probe &p, const Capabilities &caps, int audioIndex = -1);

/**
 * The subtitles to show when nobody chose: a subtitle file beside the video
 * (it was put there to be seen), else a text track the file marks as default.
 * "" when none.
 */
QString defaultSubtitle(const Plan &plan);

/** ffmpeg's arguments to repackage or convert from @start seconds onto standard output. */
QStringList streamArgs(const QString &path, const Plan &plan, double start);

/** ffmpeg's arguments to turn one subtitle into WebVTT on standard output. */
QStringList subtitleArgs(const QString &path, const Subtitle &s);

/** WebVTT with every cue moved earlier by @seconds (cues that end before 0 dropped). */
QByteArray shiftVtt(const QByteArray &vtt, double seconds);

/** Short codec names for people: "H.264", "AAC", "DivX". */
QString codecName(const QString &codec);

/**
 * A photo as a still video the TV shows at its own sharpness: read with Qt's
 * image readers (rotation from the camera applied), fitted into the screen,
 * encoded as H.264 that lasts an hour (six frames). Blocking, ~0.5 s.
 */
bool photoToVideo(const QString &photo, const QString &outMp4, QSize screen, QString *error);
}
