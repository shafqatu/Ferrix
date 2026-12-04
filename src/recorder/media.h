#pragma once
// Reading and rewriting recordings with FFmpeg's libraries: what a file
// holds (probe), copying its packets into a new file (remux, and the trims
// and cuts of the lossy formats), decoding it to 48 kHz float samples, a
// libavfilter chain (noise reduction), and decode → filter → exact cut →
// encode (the trims and cuts of FLAC and WAV, and noise reduction).
//
// A file is only ever opened with FFmpeg's "file" protocol: nothing in a
// recording can make the recorder reach the network.
#include "basics.h"
#include "writer.h"

#include <QString>
#include <QVariantMap>
#include <functional>

struct AVFilterGraph;
struct AVFilterContext;
struct AVFrame;

namespace Rec::Media
{
struct Info
{
    bool ok = false;
    QString error;
    double duration = 0;     // seconds
    QString codec;           // FFmpeg's name: opus, flac, aac, pcm_s16le …
    QString container;       // ogg, flac, mov,mp4,…, wav
    int channels = 0;
    int sampleRate = 0;
    int bits = 16;           // lossless: 16 or 24
    qint64 bitrate = 0;      // bits a second (the stream's, or the file's on average)
    Markers chapters;
    QVariantMap tags;        // title, artist, album, date, comment, encoder (lower-case keys)
};
Info probe(const QString &path);
// "Opus", "FLAC", "AAC", "WAV"
QString formatLabel(const QString &codec);

struct Range
{
    double from = 0, to = 0;   // seconds
};
using Ranges = QList<Range>;

// Copy the audio packets into a new file with a muxer ("ogg", "flac", "ipod",
// "wav"). keep empty: all of it, times as they are (the remux at Done).
// Otherwise only the packets whose middle falls in a range, joined up;
// `actual` says where the kept stretches really began and ended (packet
// edges, within half a packet of what was asked).
//
// The new file ends where the sound really ends (`realDuration`, or the
// input's own length): the last packet's duration is shortened, which Ogg
// keeps as the last granule position and MP4 as its edit list, so the
// encoder's padding isn't heard. AAC drops its first packet as priming, so a
// copy that starts mid-file takes one packet more before it. A fragmented MP4
// (the .part) doesn't say how much priming the encoder put first:
// `primingSamples` moves the times back by it (AAC: 1024), so the new file's
// edit list skips it.
struct CopyResult
{
    bool ok = false;
    QString error;
    Ranges actual;
};
CopyResult copyPackets(const QString &in, const QString &out, const char *muxer, const Ranges &keep = {},
                       const Markers &mp4Chapters = {}, double chaptersEnd = 0, double realDuration = 0, int primingSamples = 0);

// Decoding to float, 48 kHz, interleaved; channels 0: the file's (at most two).
// The sink returns false to stop early. from/to (seconds) limit it.
using Sink = std::function<bool(const float *samples, int frames)>;
struct DecodeResult
{
    bool ok = false;
    QString error;
    int channels = 0;
    qint64 frames = 0;   // samples a channel given to the sink
};
DecodeResult decode(const QString &path, const Sink &sink, int channels = 0, double from = 0, double to = -1);

// Samples a channel the file decodes to (the true length, for tests)
qint64 decodedFrames(const QString &path);

// A libavfilter chain over float 48 kHz samples ("highpass=f=80,afftdn=nr=12").
// Some filters (afftdn) give their output late without saying so: delay()
// is measured once with a click, and transcode() makes up for it.
class FilterChain
{
  public:
    using Out = std::function<bool(const float *samples, int frames)>;
    FilterChain() = default;
    ~FilterChain();
    FilterChain(const FilterChain &) = delete;
    FilterChain &operator=(const FilterChain &) = delete;

    bool open(const QString &description, int channels, QString *error = nullptr);
    bool push(const float *samples, int frames, const Out &out);
    bool finish(const Out &out);          // the end: what the filters still hold
    bool command(const char *filter, const char *command, const char *argument);
    int channels() const { return m_channels; }

    // Samples a channel the chain's output lags its input
    static int measureDelay(const QString &description, int channels);

  private:
    bool pull(const Out &out);
    AVFilterGraph *m_graph = nullptr;
    AVFilterContext *m_src = nullptr, *m_sink = nullptr;
    AVFrame *m_in = nullptr, *m_out = nullptr;
    qint64 m_pts = 0;
    int m_channels = 1;
};

// Noise reduction, offline and without AI: afftdn with the noise learned
// from a quiet stretch, a strength, and an optional rumble cut (80 Hz)
struct NoiseSettings
{
    QString strength = QStringLiteral("medium");   // light, medium, strong
    bool rumbleCut = false;
    double sampleFrom = -1, sampleTo = -1;          // the quiet stretch (seconds); -1: none
    double floorDb = -50;                           // the stretch's level, measured
};
QString noiseFilter(const NoiseSettings &settings);
// The quiet stretch's level in dBFS (RMS), measured from the file
double levelDb(const QString &path, double from, double to);

struct TranscodeJob
{
    QString in, out;
    Ranges keep;                 // empty: all; otherwise exactly these (to the sample)
    WriterOptions writer;        // the output's preset (channels and bits are taken from the file)
    bool denoise = false;
    NoiseSettings noise;
    double from = 0, to = -1;    // only this part of the input (previews)
    std::function<bool(double)> progress;   // 0..1; false cancels
};
struct TranscodeResult
{
    bool ok = false;
    QString error;
    qint64 frames = 0;           // written
};
TranscodeResult transcode(const TranscodeJob &job);

// The waveform's peaks (basics.h) from the file itself
QByteArray peaksOf(const QString &path, double *duration = nullptr);
}
