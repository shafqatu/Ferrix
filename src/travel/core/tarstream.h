#pragma once
// SPDX-License-Identifier: GPL-3.0-or-later
// A tar archive as it comes out of `restic dump --archive tar`, piece by
// piece: headers (ustar and PAX, with GNU's long names and large sizes) to
// onHeader, a file's bytes to onData, its end to onEnd. Nothing is written.
#include <QByteArray>
#include <QMap>

#include <functional>

namespace travel
{
class TarStream
{
  public:
    struct Header
    {
        char type = 'f';                // f file, d folder, l symbolic link, h hard link, o other
        QByteArray path, target;
        qint64 size = 0;
        QMap<QByteArray, QByteArray> xattrs;
    };
    /** Any of them may answer false: the rest isn't read. */
    std::function<bool(const Header &)> onHeader;
    std::function<bool(const char *data, qint64 size)> onData;
    std::function<bool()> onEnd;

    /** More bytes; false when it isn't a tar (or a callback said no). */
    bool feed(const char *data, qint64 size);
    /** The archive ended where one ends. */
    bool complete() const { return m_zeros >= 2 && !m_failed; }
    bool failed() const { return m_failed; }

  private:
    bool block(const char *b);
    QByteArray m_part;                  // a block not yet whole
    Header m_header;
    qint64 m_left = 0, m_pad = 0;       // of the current entry's data
    enum { None, File, Pax, LongName, LongLink, Skip } m_reading = None;
    QByteArray m_meta;                  // PAX records or a long name being read
    QMap<QByteArray, QByteArray> m_pax; // for the next header
    QByteArray m_longName, m_longLink;
    int m_zeros = 0;
    bool m_failed = false;
};
}
