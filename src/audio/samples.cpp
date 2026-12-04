#include "samples.h"

#include <QBuffer>
#include <QColor>
#include <QFile>
#include <QImage>
#include <QtEndian>

#include <cmath>
#include <vector>

namespace Audio::Samples
{
namespace
{
constexpr int kDsdRate = 2822400;   // DSD64

// One channel of DSD: 1 bit a sample, from a sine (amplitude 0.3) through a
// second-order error-feedback modulator, (1 - z⁻¹)² shaping the noise up and away
std::vector<uint8_t> dsdChannel(qint64 samples, double frequency, double phase, bool lsbFirst)
{
    std::vector<uint8_t> out(size_t((samples + 7) / 8), 0);
    double q1 = 0, q2 = 0;
    for (qint64 k = 0; k < samples; ++k) {
        const double x = 0.3 * std::sin(2 * M_PI * frequency * double(k) / kDsdRate + phase);
        const double u = x - 2 * q1 + q2;
        const double y = u >= 0 ? 1.0 : -1.0;
        q2 = q1;
        q1 = y - u;
        if (y > 0) out[size_t(k / 8)] |= uint8_t(1u << (lsbFirst ? (k % 8) : (7 - k % 8)));
    }
    return out;
}

void le32(QByteArray &b, quint32 v) { char c[4]; qToLittleEndian(v, c); b.append(c, 4); }
void le64(QByteArray &b, quint64 v) { char c[8]; qToLittleEndian(v, c); b.append(c, 8); }
void le16(QByteArray &b, quint16 v) { char c[2]; qToLittleEndian(v, c); b.append(c, 2); }
void be32(QByteArray &b, quint32 v) { char c[4]; qToBigEndian(v, c); b.append(c, 4); }
void be64(QByteArray &b, quint64 v) { char c[8]; qToBigEndian(v, c); b.append(c, 8); }
void be16(QByteArray &b, quint16 v) { char c[2]; qToBigEndian(v, c); b.append(c, 2); }

bool save(const QString &path, const QByteArray &bytes)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(bytes) == bytes.size();
}

quint32 crc32(const QByteArray &data)
{
    quint32 crc = 0xFFFFFFFFu;
    for (const char ch : data) {
        crc ^= quint8(ch);
        for (int i = 0; i < 8; ++i) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}
}

bool writeDsf(const QString &path, double seconds, double frequency)
{
    // Sony's DSD Stream File: "DSD ", "fmt " and "data" chunks, little-endian;
    // each channel's bits LSB first in blocks of 4096 bytes, the channels' blocks in turn
    const qint64 samples = qint64(seconds * kDsdRate);
    const std::vector<uint8_t> left = dsdChannel(samples, frequency, 0, true), right = dsdChannel(samples, frequency, 0.4, true);
    constexpr qint64 block = 4096;
    const qint64 blocks = (qint64(left.size()) + block - 1) / block;
    QByteArray data;
    data.reserve(int(blocks * block * 2));
    for (qint64 b = 0; b < blocks; ++b) {
        for (const auto *ch : {&left, &right}) {
            QByteArray part(int(block), char(0x69));   // DSD's silence pattern pads the last block
            const qint64 from = b * block, n = std::min<qint64>(block, qint64(ch->size()) - from);
            memcpy(part.data(), ch->data() + from, size_t(n));
            data += part;
        }
    }
    QByteArray f;
    f += "DSD ";
    le64(f, 28);
    le64(f, quint64(28 + 52 + 12 + data.size()));
    le64(f, 0);              // no metadata yet (TagLib adds an ID3v2 tag at the end)
    f += "fmt ";
    le64(f, 52);
    le32(f, 1);              // format version
    le32(f, 0);              // DSD raw
    le32(f, 2);              // stereo
    le32(f, 2);              // channels
    le32(f, kDsdRate);
    le32(f, 1);              // bits per sample: 1 = LSB first
    le64(f, quint64(samples));
    le32(f, quint32(block));
    le32(f, 0);
    f += "data";
    le64(f, quint64(12 + data.size()));
    f += data;
    return save(path, f);
}

bool writeDff(const QString &path, double seconds, double frequency)
{
    // Philips' DSDIFF: big-endian IFF with 64-bit sizes; the channels' bytes
    // interleaved, MSB first
    const qint64 samples = qint64(seconds * kDsdRate) / 8 * 8;
    const std::vector<uint8_t> left = dsdChannel(samples, frequency, 0, false), right = dsdChannel(samples, frequency, 0.4, false);
    QByteArray data;
    data.reserve(int(left.size() * 2));
    for (size_t i = 0; i < left.size(); ++i) {
        data += char(left[i]);
        data += char(right[i]);
    }
    QByteArray prop = "SND ";
    prop += "FS  ";
    be64(prop, 4);
    be32(prop, kDsdRate);
    prop += "CHNL";
    be64(prop, 2 + 4 * 2);
    be16(prop, 2);
    prop += "SLFTSRGT";
    prop += "CMPR";
    be64(prop, 20);
    prop += "DSD ";
    prop += char(14);
    prop += "not compressed";
    prop += char(0);          // the name's pad byte
    QByteArray body = "DSD ";
    body += "FVER";
    be64(body, 4);
    be32(body, 0x01050000);
    body += "PROP";
    be64(body, quint64(prop.size()));
    body += prop;
    body += "DSD ";
    be64(body, quint64(data.size()));
    body += data;
    QByteArray f = "FRM8";
    be64(f, quint64(body.size()));
    f += body;
    return save(path, f);
}

bool writeApe(const QString &path, double seconds)
{
    // Monkey's Audio 3.99: descriptor, header, a one-entry seek table, then one
    // frame. The frame says "stereo silence" in its flags, so it has no coded
    // samples; its CRC is the real one of the silence (CRC-32 of the 16-bit PCM, ÷2)
    const quint32 blocks = quint32(seconds * 44100);
    constexpr quint32 descriptor = 52, header = 24, seekTable = 4;
    const quint32 firstFrame = descriptor + header + seekTable;
    QByteArray frame;
    le32(frame, (crc32(QByteArray(int(blocks) * 4, '\0')) >> 1) | 0x80000000u);   // top bit: frame flags follow
    le32(frame, 3);           // APE_FRAMECODE_STEREO_SILENCE
    frame += QByteArray(16, '\0');
    QByteArray f = "MAC ";
    le16(f, 3990);            // version
    le16(f, 0);
    le32(f, descriptor);
    le32(f, header);
    le32(f, seekTable);
    le32(f, 0);               // no WAV header kept
    le32(f, quint32(frame.size()));
    le32(f, 0);
    le32(f, 0);               // no WAV tail
    f += QByteArray(16, '\0');   // MD5 (not checked by readers)
    le16(f, 2000);            // "normal" compression
    le16(f, 32);              // flags: make a WAV header when decoding to a file
    le32(f, 73728 * 4);       // blocks per frame
    le32(f, blocks);          // in the final (only) frame
    le32(f, 1);               // frames
    le16(f, 16);              // bits
    le16(f, 2);               // channels
    le32(f, 44100);
    le32(f, firstFrame);      // the seek table
    f += frame;
    return save(path, f);
}

QByteArray coverJpeg(int size, int hue)
{
    QImage img(size, size, QImage::Format_RGB32);
    const double c = size / 2.0;
    for (int y = 0; y < size; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < size; ++x) {
            const double d = std::hypot(x - c, y - c) / c;
            const int v = int(120 + 100 * (1.0 - double(y) / size));
            QColor col = QColor::fromHsv(hue % 360, 150, std::clamp(v, 0, 255));
            if (d > 0.42 && d < 0.5) col = QColor(235, 235, 240);
            line[x] = col.rgb();
        }
    }
    QByteArray bytes;
    QBuffer buf(&bytes);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "JPEG", 90);
    return bytes;
}
}
