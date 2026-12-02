#pragma once
// Small helpers for Downloads: file names from what a site says, checksums in
// the forms sites publish them, and sizes, speeds and times in plain words.
#include <QByteArray>
#include <QString>
#include <QUrl>

namespace dl
{
/** The name in a Content-Disposition header (filename* first), or "". */
QString nameFromDisposition(const QByteArray &header);
/** The last part of a URL's path, decoded, or "". */
QString nameFromUrl(const QUrl &url);
/** A name safe to create in a folder: no slashes, no leading dot, not too long. */
QString safeName(const QString &name);
/** folder/name, or folder/"name (2).ext" when that exists. */
QString uniquePath(const QString &folder, const QString &name);

/** "bytes 0-99/1000" → first, last, total (-1 when "*"). */
bool parseContentRange(const QByteArray &header, qint64 &first, qint64 &last, qint64 &total);

/**
 * A checksum as people paste it or sites print it: "sha256:<hex>", a bare
 * 64- or 128-digit hex value, "SHA256 (name) = <hex>". Sets algo to
 * "sha256" or "sha512" and returns the lower-case hex, or "".
 */
QString normalizeChecksum(const QString &text, QString *algo);
/** Find the checksum for fileName in a checksums file (SHA256SUMS, name.sha256...). */
QString checksumFor(const QByteArray &text, const QString &fileName, QString *algo);

/** What kind of file, for its tile: disk, video, audio, image, archive, pdf, doc, font, program, other. */
QString kindOf(const QString &name, const QString &mime = {});

QString size(qint64 bytes);           // "3.1 GB", "410 MB", "18 KB"
QString speed(double bytesPerSecond); // "24.6 MB/s"
QString duration(qint64 seconds);     // "49 s", "1 min 20 s", "2 h 5 min"
}
