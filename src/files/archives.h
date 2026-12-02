#pragma once
// Zip, tar (every compression), 7z, rar, cab, lha, cpio, xar, ISO and single
// compressed files (.gz, .xz, .zst, …): unpacking (with libarchive,
// guarded: nothing outside the new folder, no "../", no absolute paths, no
// links pointing out, no devices, no setuid bits, stops if the disk fills)
// and making a .zip. Both run as jobs (jobs.h), pausable and stoppable.
#include "jobs.h"
#include <QVariantMap>

namespace archives
{
/** Built with libarchive? */
bool available();
/** Can Files unpack this (by its name: .zip, .tar.* of every kind, .rar, .7z,
 *  .cab, .lha, .cpio, .xar, .iso, and single compressed files: .gz, .bz2,
 *  .xz, .zst, .lz4, .lzma, .lz, .Z)? */
bool isArchive(const QString &path);
/** …and does a double-click unpack it (not a disc image, which is usually
 *  written to a stick instead)? */
bool unpacksOnOpen(const QString &path);
/** Unpack @archive next to it: into a folder named after it, or, when it
 *  holds just one folder or file, that one itself. made = what was made. */
JobResult extract(const QString &archive, JobState *state);
/** Make @zipPath from @paths (all in one folder) */
JobResult compress(const QStringList &paths, const QString &zipPath, JobState *state);
/** What's inside, for Quick Look: { entries: [{ name, size, dir }], count, size, encrypted, more } */
QVariantMap list(const QString &archive, int max);
}
