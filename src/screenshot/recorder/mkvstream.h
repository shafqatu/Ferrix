#pragma once
// The recorder hands ffmpeg a live Matroska stream on its stdin: raw BGRA
// frames and raw PCM, each block stamped with the moment it was captured.
// A bare rawvideo pipe has no timestamps, so a dropped frame would shift
// everything after it and the sound would drift away from the picture; with
// stamps, ffmpeg simply repeats the last frame where one is missing.
//
// Only what a live stream needs: an EBML header, a Segment of unknown size,
// the track list, then one small Cluster per block (each carries its own
// absolute timestamp, so blocks of different tracks may arrive in any order
// between tracks, as long as each track's own stamps go forward).
#include <QByteArray>
#include <QList>
#include <QString>

namespace rec::mkv {

struct AudioTrack {
    QString name;          // shown by players and kept as the stem's title
    int rate = 48000;
    int channels = 2;      // 16-bit signed little-endian samples, interleaved
};

// EBML header, Segment start, Info (1 ms timestamps) and Tracks. Track 1 is
// the video (V_UNCOMPRESSED, ColourSpace "BGRA", width × height), tracks 2…
// follow `audio` in order (A_PCM/INT/LIT).
QByteArray header(int width, int height, int fps, const QList<AudioTrack> &audio);

// Everything that comes before a block's payload: a Cluster with the
// timestamp (ms) and a SimpleBlock of `payloadSize` bytes for `track`. The
// caller writes the payload right after it (no copy of a large frame).
QByteArray blockPrefix(int track, qint64 timestampMs, qint64 payloadSize);

}
