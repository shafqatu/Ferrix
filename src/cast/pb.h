#pragma once
// Just enough Protocol Buffers for Google Cast's two messages (CastMessage and
// DeviceAuthMessage, openscreen's cast_channel.proto): varints and
// length-delimited fields, written and read by hand, so Cast needs neither
// protoc nor libprotobuf at run time. Unknown fields are skipped, so newer
// devices that add fields still parse.
#include <QByteArray>
#include <QList>
#include <QString>

namespace pb
{
enum Wire { Varint = 0, Fixed64 = 1, Bytes = 2, Fixed32 = 5 };

class Writer
{
  public:
    void varint(quint64 v)
    {
        while (v >= 0x80) {
            m_out.append(char((v & 0x7F) | 0x80));
            v >>= 7;
        }
        m_out.append(char(v));
    }
    void key(int field, Wire wire) { varint((quint64(field) << 3) | quint64(wire)); }
    void number(int field, quint64 v)
    {
        key(field, Varint);
        varint(v);
    }
    void bytes(int field, const QByteArray &b)
    {
        key(field, Bytes);
        varint(quint64(b.size()));
        m_out.append(b);
    }
    void string(int field, const QString &s) { bytes(field, s.toUtf8()); }
    const QByteArray &data() const { return m_out; }

  private:
    QByteArray m_out;
};

struct Field
{
    int number = 0;
    Wire wire = Varint;
    quint64 value = 0;     // Varint, Fixed32, Fixed64
    QByteArray bytes;      // Bytes
};

/** Reads one message's top-level fields. False if it is cut short or malformed. */
inline bool parse(const QByteArray &in, QList<Field> &out)
{
    const auto *p = reinterpret_cast<const unsigned char *>(in.constData());
    const auto *end = p + in.size();
    auto readVarint = [&](quint64 &v) {
        v = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            if (p >= end) return false;
            const unsigned char c = *p++;
            v |= quint64(c & 0x7F) << shift;
            if (!(c & 0x80)) return true;
        }
        return false;
    };
    while (p < end) {
        quint64 k = 0;
        if (!readVarint(k)) return false;
        Field f;
        f.number = int(k >> 3);
        f.wire = Wire(k & 7);
        if (f.number <= 0) return false;
        switch (f.wire) {
        case Varint:
            if (!readVarint(f.value)) return false;
            break;
        case Fixed64:
            if (end - p < 8) return false;
            for (int i = 0; i < 8; ++i) f.value |= quint64(p[i]) << (8 * i);
            p += 8;
            break;
        case Fixed32:
            if (end - p < 4) return false;
            for (int i = 0; i < 4; ++i) f.value |= quint64(p[i]) << (8 * i);
            p += 4;
            break;
        case Bytes: {
            quint64 n = 0;
            if (!readVarint(n) || n > quint64(end - p)) return false;
            f.bytes = QByteArray(reinterpret_cast<const char *>(p), qsizetype(n));
            p += n;
            break;
        }
        default:
            return false;   // groups (3, 4) are not used by Cast
        }
        out.append(f);
    }
    return true;
}

/** The first field with this number, or nullptr. */
inline const Field *find(const QList<Field> &fields, int number)
{
    for (const Field &f : fields)
        if (f.number == number) return &f;
    return nullptr;
}
}
