#pragma once
// ffmpeg command lines for the recorder and the trim window, kept in one
// place so the test program checks exactly what the app runs.
#include <QSize>
#include <QString>
#include <QStringList>

namespace rec::ffmpeg {

// While recording: the live Matroska stream on stdin (see mkvstream.h) →
// the picture and the two sounds mixed, in the final codecs, into `partial`
// (.mkv for MP4, which is remuxed at the end so a crash still leaves a
// playable file; .webm for WebM), and the microphone and app sound on their
// own into `stems`, so the trim window can switch each off later.
// format: "mp4" | "webm".
QStringList record(const QString &format, int fps, const QString &partial, const QString &stems);

// MKV → MP4 without re-encoding; the index goes first so it plays while it loads.
QStringList remuxToMp4(const QString &input, const QString &output);

// What the trim window's Save and Copy write.
struct Export {
    QString input;
    QString stems;              // "" when there are none
    double start = 0, end = 0;  // seconds kept
    QString format = "mp4";     // mp4 | webm | gif
    QString quality = "balanced";   // smaller | balanced | best
    enum Sound { NoSound, Recorded, MicOnly, AppOnly } sound = Recorded;
    QString output;
};
QStringList exportVideo(const Export &e);

// One frame at `at` seconds, scaled to `height` pixels high, as JPEG.
QStringList thumbnail(const QString &input, double at, int height, const QString &output);

// ffprobe: streams and format as JSON.
QStringList probe(const QString &input);

}
