#pragma once
// What can be done to a recording, as plain functions (they block: the QML
// objects run them on a worker thread, the self-test calls them directly).
//
// Every change writes a new hidden file beside the recording and swaps it in
// with rename(2), so the recording is always whole. Trims, cuts, splits and
// noise reduction put the old version in the Trash (under the recording's own
// path, so Files can put it back); renames, tags and markers only change
// tags, so nothing goes to the Trash for them.
//
// Opus and AAC are cut by copying packets (no loss; the cut lands within
// about 20 ms); FLAC and WAV are cut exactly (FLAC re-encoded, losslessly).
// Markers move with the edit, by where the cut really landed.
#include "basics.h"
#include "media.h"
#include "presets.h"

#include <QString>
#include <QVariantMap>
#include <functional>

namespace Rec::Edit
{
struct Result
{
    bool ok = false;
    QString error;
    QString path;            // the recording (its new name after a rename)
    QString path2;           // a split's second part
    Markers markers, markers2;
    double duration = 0, duration2 = 0;
    QString trashed;         // where the old version went in the Trash
};
using Progress = std::function<bool(double)>;

// Stop: the .part file remuxed into the final file, with tags and the markers
// as chapters; the .part is removed
Result finalize(const QString &part, const QString &finalPath, const Preset &preset, const Markers &markers,
                const QVariantMap &tags, double duration);
// A .part left by a crash, made into a recording (finalPathForPart's name, or a free one)
Result recover(const QString &part, const Preset *preset, const Markers &markers, const QVariantMap &tags);

Result trim(const QString &path, double from, double to, const Markers &markers, const Preset &preset, const Progress &progress = {});
Result cut(const QString &path, double from, double to, const Markers &markers, const Preset &preset, const Progress &progress = {});
Result split(const QString &path, double at, const Markers &markers, const Preset &preset, const Progress &progress = {});
// The file's name (no extension) and its title tag
Result rename(const QString &path, const QString &newName);
Result setTags(const QString &path, const QVariantMap &tags);
// The file's chapters (Ogg, FLAC, M4A; WAV keeps markers only in the index)
Result setMarkers(const QString &path, const Markers &markers, double duration);
// Noise reduction, re-encoded with the recording's own preset
Result denoise(const QString &path, const Media::NoiseSettings &noise, const Markers &markers, const Preset &preset,
               const Progress &progress = {});
// Undo: the old version (`trashed`, inside Trash/files) comes back to `path`
// and the current one goes to the Trash in its place
Result restore(const QString &path, const QString &trashed);
// Ten seconds (or `seconds`) from `at`, before and after, as WAV files to compare
bool preview(const QString &path, const Media::NoiseSettings &noise, double at, double seconds, const QString &before,
             const QString &after, QString *error = nullptr);

// The quietest stretch (default half a second) in a waveform's peaks; {-1, -1} if none
Media::Range quietestStretch(const QByteArray &peaks, double seconds = 0.5);
// A free "FOLDER/BASE.EXT", adding " (2)", " (3)" … when taken
QString uniquePath(const QString &folder, const QString &base, const QString &ext);
// The name a new recording gets: "Recording 2026-12-03 at 14.22"
QString newRecordingName(const QDateTime &when);
// Markers after keeping `kept` (in order) of a recording
Markers moveMarkers(const Markers &markers, const Media::Ranges &kept);
// Whether this file is cut by copying packets (Opus, AAC, MP3) or decoded and re-encoded
bool cutsByCopy(const QString &path);
}
