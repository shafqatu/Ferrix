// SPDX-License-Identifier: GPL-3.0-or-later
#include "tarstream.h"

#include <algorithm>
#include <string.h>

namespace travel
{
namespace
{
QByteArray field(const char *b, int size) { return QByteArray(b, qsizetype(::strnlen(b, size_t(size)))); }

qint64 number(const char *b, int size, bool *ok)
{
    if (uchar(b[0]) & 0x80) {                              // base-256 (GNU)
        quint64 v = uchar(b[0]) & 0x7f;
        for (int i = 1; i < size; ++i) {
            if (v >> 55) { *ok = false; return 0; }
            v = (v << 8) | uchar(b[i]);
        }
        return qint64(v);
    }
    const QByteArray text = field(b, size).trimmed();
    if (text.isEmpty()) return 0;
    return text.toLongLong(ok, 8);
}

// "27 path=…\n27 size=…\n"
bool paxRecords(const QByteArray &text, QMap<QByteArray, QByteArray> *out)
{
    for (qsizetype at = 0; at < text.size();) {
        const qsizetype space = text.indexOf(' ', at);
        bool ok = false;
        const qint64 length = space < 0 ? 0 : text.mid(at, space - at).toLongLong(&ok);
        if (!ok || length < 5 || length > text.size() - at || text.at(at + length - 1) != '\n') return false;
        const QByteArray record = text.mid(space + 1, at + length - 1 - (space + 1));
        const qsizetype eq = record.indexOf('=');
        if (eq < 0) return false;
        out->insert(record.left(eq), record.mid(eq + 1));
        at += length;
    }
    return true;
}
}

bool TarStream::block(const char *b)
{
    if (std::all_of(b, b + 512, [](char c) { return c == 0; })) { ++m_zeros; return true; }
    if (m_zeros) return false;                             // something after the end
    bool ok = true;
    const qint64 sum = number(b + 148, 8, &ok);
    qint64 mine = 0;
    for (int i = 0; i < 512; ++i) mine += i >= 148 && i < 156 ? ' ' : uchar(b[i]);
    if (!ok || sum != mine) return false;
    qint64 size = number(b + 124, 12, &ok);
    if (!ok || size < 0) return false;
    const char type = b[156];
    auto meta = [&](auto what) { m_reading = what; m_meta.clear(); m_left = size; m_pad = (512 - size % 512) % 512; return size <= 64 * 1024 * 1024; };
    if (type == 'x') return meta(Pax);
    if (type == 'L') return meta(LongName);
    if (type == 'K') return meta(LongLink);
    if (type == 'g') return meta(Skip);

    m_header = {};
    QByteArray name = field(b, 100);
    if (!::memcmp(b + 257, "ustar\0", 6) && b[345]) name = field(b + 345, 155) + '/' + name;
    m_header.path = m_longName.isEmpty() ? name : m_longName;
    m_header.target = m_longLink.isEmpty() ? field(b + 157, 100) : m_longLink;
    if (m_pax.contains("path")) m_header.path = m_pax.value("path");
    if (m_pax.contains("linkpath")) m_header.target = m_pax.value("linkpath");
    if (m_pax.contains("size")) {
        size = m_pax.value("size").toLongLong(&ok);
        if (!ok || size < 0) return false;
    }
    for (auto it = m_pax.cbegin(); it != m_pax.cend(); ++it)
        if (it.key().startsWith("SCHILY.xattr.")) m_header.xattrs.insert(it.key().mid(13), it.value());
    m_pax.clear();
    m_longName.clear();
    m_longLink.clear();
    m_header.type = type == '0' || type == 0 || type == '7' ? 'f' : type == '5' ? 'd' : type == '2' ? 'l' : type == '1' ? 'h' : 'o';
    while (m_header.path.endsWith('/')) m_header.path.chop(1);
    while (m_header.path.startsWith('/')) m_header.path.remove(0, 1);
    while (m_header.path.startsWith("./")) m_header.path.remove(0, 2);
    if (m_header.type != 'f') size = m_header.type == 'o' ? size : 0;
    m_header.size = size;
    if (onHeader && !onHeader(m_header)) return false;
    m_reading = m_header.type == 'f' ? File : Skip;
    m_left = size;
    m_pad = (512 - size % 512) % 512;
    if (m_left == 0) {
        m_reading = None;
        if (m_header.type == 'f' && onEnd) return onEnd();
    }
    return true;
}

bool TarStream::feed(const char *data, qint64 size)
{
    if (m_failed) return false;
    auto no = [this] { m_failed = true; return false; };
    while (size > 0) {
        if (m_left > 0) {
            const qint64 n = std::min(size, m_left);
            if (m_reading == File) { if (onData && !onData(data, n)) return no(); }
            else if (m_reading != Skip) m_meta.append(data, n);
            m_left -= n;
            data += n;
            size -= n;
            if (m_left > 0) return true;
            const auto was = m_reading;
            m_reading = None;
            if (was == File && onEnd && !onEnd()) return no();
            if (was == Pax && !paxRecords(m_meta, &m_pax)) return no();
            if (was == LongName) m_longName = field(m_meta.constData(), int(m_meta.size()));
            if (was == LongLink) m_longLink = field(m_meta.constData(), int(m_meta.size()));
            continue;
        }
        if (m_pad > 0) {
            const qint64 n = std::min(size, m_pad);
            m_pad -= n;
            data += n;
            size -= n;
            continue;
        }
        if (m_part.isEmpty() && size >= 512) {
            if (!block(data)) return no();
            data += 512;
            size -= 512;
            continue;
        }
        const qint64 n = std::min<qint64>(size, 512 - m_part.size());
        m_part.append(data, n);
        data += n;
        size -= n;
        if (m_part.size() == 512) {
            const QByteArray b = m_part;
            m_part.clear();
            if (!block(b.constData())) return no();
        }
    }
    return true;
}
}
