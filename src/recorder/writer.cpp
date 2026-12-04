#include "writer.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
}
#include <opus/opus.h>

#include <QFile>
#include <QFileInfo>
#include <QtEndian>

#include <cstring>

namespace Rec
{
namespace
{
QString avError(int code)
{
    char text[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(code, text, sizeof text);
    return QString::fromUtf8(text);
}

// Float to whole numbers, scaled by a power of two so that decoding (which
// divides by the same) gives back exactly the same numbers: FLAC and WAV
// edits stay bit for bit.
inline qint16 toS16(float x)
{
    const long v = std::lrintf(x * 32768.0f);
    return qint16(std::clamp(v, -32768L, 32767L));
}
inline qint32 toS24in32(float x)
{
    const long v = std::lrintf(x * 8388608.0f);
    return qint32(std::clamp(v, -8388608L, 8388607L)) * 256;   // the top 24 bits of 32, as FFmpeg keeps them
}

constexpr int kOpusFrame = 960;          // 20 ms: cuts by packet land within 20 ms
constexpr int kMaxOpusPacket = 4000;
}

const char *FileWriter::muxerFor(const Preset &preset, bool part)
{
    switch (preset.codec) {
    case Preset::Opus: return "ogg";
    case Preset::Flac: return "flac";
    case Preset::Aac: return part ? "mp4" : "ipod";
    case Preset::Pcm: return "wav";
    }
    return "ogg";
}

void FileWriter::addMp4Chapters(AVFormatContext *fmt, const Markers &given, double duration)
{
    Markers markers = given;
    sortMarkers(markers);
    if (markers.isEmpty()) return;
    if (markers.first().time > 0.0005) markers.prepend(Marker{QStringLiteral("Start"), 0});
    for (int i = 0; i < markers.size(); ++i) {
        const Marker &m = markers[i];
        auto *ch = static_cast<AVChapter *>(av_mallocz(sizeof(AVChapter)));
        if (!ch) return;
        ch->id = i + 1;
        ch->time_base = AVRational{1, 1000};
        ch->start = std::llround(m.time * 1000);
        const double end = i + 1 < markers.size() ? markers[i + 1].time : std::max(m.time, duration);
        ch->end = std::max<int64_t>(ch->start, std::llround(end * 1000));
        av_dict_set(&ch->metadata, "title", m.name.toUtf8().constData(), 0);
        auto **list = static_cast<AVChapter **>(av_realloc_array(fmt->chapters, fmt->nb_chapters + 1, sizeof(AVChapter *)));
        if (!list) {
            av_dict_free(&ch->metadata);
            av_free(ch);
            return;
        }
        fmt->chapters = list;
        list[fmt->nb_chapters++] = ch;
    }
}

FileWriter::~FileWriter()
{
    close();
}

bool FileWriter::fail(const QString &why)
{
    if (m_error.isEmpty()) m_error = why;
    return false;
}

void FileWriter::close()
{
    if (m_opus) {
        opus_encoder_destroy(m_opus);
        m_opus = nullptr;
    }
    avcodec_free_context(&m_enc);
    av_frame_free(&m_frame);
    av_packet_free(&m_pkt);
    if (m_fmt) {
        if (m_fmt->pb) avio_closep(&m_fmt->pb);
        avformat_free_context(m_fmt);
        m_fmt = nullptr;
        m_st = nullptr;
    }
}

bool FileWriter::open(const QString &path, const WriterOptions &options)
{
    close();
    m_o = options;
    m_path = path;
    m_error.clear();
    m_pending.clear();
    m_inFrames = m_codedFrames = m_sinceFlush = m_flushedBytes = 0;
    m_finished = false;
    if (!m_o.preset) return fail(QObject::tr("No format was chosen."));
    m_o.channels = std::clamp(m_o.channels, 1, 2);
    m_o.bits = m_o.bits > 16 ? 24 : 16;

    const char *muxer = muxerFor(*m_o.preset, m_o.part);
    const QByteArray file = QFile::encodeName(path);
    if (int rc = avformat_alloc_output_context2(&m_fmt, nullptr, muxer, file.constData()); rc < 0 || !m_fmt)
        return fail(QObject::tr("The file couldn't be started (%1).").arg(avError(rc)));
    m_pkt = av_packet_alloc();
    m_frame = av_frame_alloc();
    if (!(m_o.preset->codec == Preset::Opus ? openOpus() : openLav())) {
        close();
        return false;
    }

    if (int rc = avio_open(&m_fmt->pb, file.constData(), AVIO_FLAG_WRITE); rc < 0) {
        close();
        return fail(QObject::tr("The file couldn't be written (%1).").arg(avError(rc)));
    }
    AVDictionary *opts = nullptr;
    switch (m_o.preset->codec) {
    case Preset::Aac:
        if (m_o.part) {
            // A fragment every half second: a crash leaves all but the last half second playable
            av_dict_set(&opts, "movflags", "empty_moov+default_base_moof", 0);
            av_dict_set(&opts, "frag_duration", "500000", 0);
        } else {
            av_dict_set(&opts, "movflags", "+faststart", 0);
        }
        break;
    case Preset::Pcm: av_dict_set(&opts, "rf64", "auto", 0); break;   // past 4 GB, RF64
    // Short pages while recording (a crash loses less); a page a second in the final file (less overhead)
    case Preset::Opus: av_dict_set(&opts, "page_duration", m_o.part ? "250000" : "1000000", 0); break;
    case Preset::Flac: break;
    }
    // MP4 chapters come from the muxer (Ogg and FLAC get Vorbis comments from Tags)
    if (!m_o.part && m_o.preset->codec == Preset::Aac) addMp4Chapters(m_fmt, m_o.chapters, m_o.duration);
    // WAV: no INFO list from FFmpeg ("Lavf…"); TagLib writes the only one
    if (m_o.preset->codec == Preset::Pcm) m_fmt->flags |= AVFMT_FLAG_BITEXACT;
    const int rc = avformat_write_header(m_fmt, &opts);
    av_dict_free(&opts);
    if (rc < 0) {
        close();
        return fail(QObject::tr("The file couldn't be started (%1).").arg(avError(rc)));
    }
    flush();
    return true;
}

bool FileWriter::openOpus()
{
    int err = 0;
    const int app = m_o.preset->voice ? OPUS_APPLICATION_VOIP : OPUS_APPLICATION_AUDIO;
    m_opus = opus_encoder_create(kRate, m_o.channels, app, &err);
    if (!m_opus || err != OPUS_OK) return fail(QObject::tr("The Opus encoder didn't start (%1).").arg(QString::fromUtf8(opus_strerror(err))));
    opus_encoder_ctl(m_opus, OPUS_SET_BITRATE(m_o.preset->bitrate));
    opus_encoder_ctl(m_opus, OPUS_SET_VBR(1));
    opus_encoder_ctl(m_opus, OPUS_SET_VBR_CONSTRAINT(0));
    opus_encoder_ctl(m_opus, OPUS_SET_COMPLEXITY(10));
    opus_encoder_ctl(m_opus, OPUS_SET_SIGNAL(m_o.preset->voice ? OPUS_SIGNAL_VOICE : OPUS_SIGNAL_MUSIC));
    // DTX: in a pause the encoder sends a byte instead of a packet
    opus_encoder_ctl(m_opus, OPUS_SET_DTX(m_o.dtx ? 1 : 0));
    opus_encoder_ctl(m_opus, OPUS_SET_INBAND_FEC(0));
    opus_encoder_ctl(m_opus, OPUS_SET_PACKET_LOSS_PERC(0));
    opus_encoder_ctl(m_opus, OPUS_GET_LOOKAHEAD(&m_lookahead));
    m_frameSize = kOpusFrame;

    m_st = avformat_new_stream(m_fmt, nullptr);
    if (!m_st) return fail(QObject::tr("The file couldn't be started."));
    AVCodecParameters *par = m_st->codecpar;
    par->codec_type = AVMEDIA_TYPE_AUDIO;
    par->codec_id = AV_CODEC_ID_OPUS;
    par->sample_rate = kRate;
    av_channel_layout_default(&par->ch_layout, m_o.channels);
    par->initial_padding = m_lookahead;
    par->bit_rate = m_o.preset->bitrate;
    // OpusHead (RFC 7845): version 1, channels, pre-skip, input rate, gain 0, mapping 0
    par->extradata = static_cast<uint8_t *>(av_mallocz(19 + AV_INPUT_BUFFER_PADDING_SIZE));
    if (!par->extradata) return fail(QObject::tr("Out of memory."));
    par->extradata_size = 19;
    uint8_t *h = par->extradata;
    std::memcpy(h, "OpusHead", 8);
    h[8] = 1;
    h[9] = uint8_t(m_o.channels);
    qToLittleEndian<quint16>(quint16(m_lookahead), h + 10);
    qToLittleEndian<quint32>(quint32(kRate), h + 12);
    qToLittleEndian<quint16>(0, h + 16);
    h[18] = 0;
    m_st->time_base = AVRational{1, kRate};
    return true;
}

bool FileWriter::openLav()
{
    AVCodecID id = AV_CODEC_ID_FLAC;
    AVSampleFormat fmt = m_o.bits == 24 ? AV_SAMPLE_FMT_S32 : AV_SAMPLE_FMT_S16;
    switch (m_o.preset->codec) {
    case Preset::Flac: id = AV_CODEC_ID_FLAC; break;
    case Preset::Aac: id = AV_CODEC_ID_AAC; fmt = AV_SAMPLE_FMT_FLTP; break;
    case Preset::Pcm: id = m_o.bits == 24 ? AV_CODEC_ID_PCM_S24LE : AV_CODEC_ID_PCM_S16LE; break;
    case Preset::Opus: break;
    }
    const AVCodec *codec = avcodec_find_encoder(id);
    if (!codec) return fail(QObject::tr("FFmpeg has no %1 encoder.").arg(QString::fromLatin1(avcodec_get_name(id))));
    m_enc = avcodec_alloc_context3(codec);
    if (!m_enc) return fail(QObject::tr("Out of memory."));
    m_enc->sample_rate = kRate;
    av_channel_layout_default(&m_enc->ch_layout, m_o.channels);
    m_enc->sample_fmt = fmt;
    m_enc->time_base = AVRational{1, kRate};
    if (m_o.preset->codec == Preset::Flac) {
        m_enc->compression_level = 8;
        m_enc->bits_per_raw_sample = m_o.bits;
    } else if (m_o.preset->codec == Preset::Aac) {
        m_enc->bit_rate = qint64(m_o.preset->bitrate) * m_o.channels;
    } else {
        m_enc->bits_per_raw_sample = m_o.bits;
    }
    if (m_fmt->oformat->flags & AVFMT_GLOBALHEADER) m_enc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    if (int rc = avcodec_open2(m_enc, codec, nullptr); rc < 0)
        return fail(QObject::tr("The %1 encoder didn't start (%2).").arg(QString::fromLatin1(codec->name), avError(rc)));
    m_frameSize = m_enc->frame_size > 0 ? m_enc->frame_size : 4800;

    m_st = avformat_new_stream(m_fmt, nullptr);
    if (!m_st) return fail(QObject::tr("The file couldn't be started."));
    avcodec_parameters_from_context(m_st->codecpar, m_enc);
    m_st->time_base = m_enc->time_base;
    return true;
}

bool FileWriter::write(const float *samples, qint64 frames)
{
    if (!m_fmt || m_finished) return fail(QObject::tr("The file isn't open."));
    if (frames <= 0) return true;
    const int ch = m_o.channels;
    m_inFrames += frames;
    m_sinceFlush += frames;
    m_pending.insert(m_pending.end(), samples, samples + frames * ch);
    const size_t whole = size_t(m_frameSize) * ch;
    size_t used = 0;
    while (m_pending.size() - used >= whole) {
        const float *frame = m_pending.data() + used;
        const bool ok = m_opus ? encodeOpusFrame(frame, m_frameSize) : encodeLavFrame(frame, m_frameSize);
        if (!ok) return false;
        used += whole;
    }
    m_pending.erase(m_pending.begin(), m_pending.begin() + qsizetype(used));
    if (m_sinceFlush >= kRate / 4) flush();
    return true;
}

bool FileWriter::encodeOpusFrame(const float *frame, int duration)
{
    uint8_t packet[kMaxOpusPacket];
    const int len = opus_encode_float(m_opus, frame, kOpusFrame, packet, sizeof packet);
    if (len < 0) return fail(QObject::tr("Opus couldn't encode (%1).").arg(QString::fromUtf8(opus_strerror(len))));
    // DTX packets (a byte or two) are written too: Ogg Opus has no gaps, and
    // a decoder makes them the quiet they stand for
    av_packet_unref(m_pkt);
    if (av_new_packet(m_pkt, len) < 0) return fail(QObject::tr("Out of memory."));
    std::memcpy(m_pkt->data, packet, size_t(len));
    // Times count from minus the pre-skip, so the Ogg granule positions come out right
    m_pkt->pts = m_pkt->dts = m_codedFrames - m_lookahead;
    m_pkt->duration = duration;
    m_pkt->stream_index = 0;
    m_codedFrames += kOpusFrame;
    av_packet_rescale_ts(m_pkt, AVRational{1, kRate}, m_st->time_base);
    return writePacket(m_pkt);
}

bool FileWriter::encodeLavFrame(const float *samples, int frames)
{
    const int ch = m_o.channels;
    av_frame_unref(m_frame);
    m_frame->format = m_enc->sample_fmt;
    m_frame->sample_rate = kRate;
    m_frame->nb_samples = frames;
    av_channel_layout_copy(&m_frame->ch_layout, &m_enc->ch_layout);
    if (av_frame_get_buffer(m_frame, 0) < 0) return fail(QObject::tr("Out of memory."));
    switch (m_enc->sample_fmt) {
    case AV_SAMPLE_FMT_S16: {
        auto *d = reinterpret_cast<qint16 *>(m_frame->data[0]);
        for (int i = 0; i < frames * ch; ++i) d[i] = toS16(samples[i]);
        break;
    }
    case AV_SAMPLE_FMT_S32: {
        auto *d = reinterpret_cast<qint32 *>(m_frame->data[0]);
        for (int i = 0; i < frames * ch; ++i) d[i] = toS24in32(samples[i]);
        break;
    }
    case AV_SAMPLE_FMT_FLTP:
        for (int c = 0; c < ch; ++c) {
            auto *d = reinterpret_cast<float *>(m_frame->data[c]);
            for (int i = 0; i < frames; ++i) d[i] = samples[i * ch + c];
        }
        break;
    default: return fail(QObject::tr("Unexpected sample format."));
    }
    m_frame->pts = m_codedFrames;
    m_codedFrames += frames;
    if (int rc = avcodec_send_frame(m_enc, m_frame); rc < 0) return fail(QObject::tr("Encoding failed (%1).").arg(avError(rc)));
    return drainLav();
}

bool FileWriter::drainLav()
{
    for (;;) {
        const int rc = avcodec_receive_packet(m_enc, m_pkt);
        if (rc == AVERROR(EAGAIN) || rc == AVERROR_EOF) return true;
        if (rc < 0) return fail(QObject::tr("Encoding failed (%1).").arg(avError(rc)));
        av_packet_rescale_ts(m_pkt, m_enc->time_base, m_st->time_base);
        m_pkt->stream_index = 0;
        if (!writePacket(m_pkt)) return false;
    }
}

bool FileWriter::writePacket(AVPacket *pkt)
{
    if (int rc = av_interleaved_write_frame(m_fmt, pkt); rc < 0)
        return fail(QObject::tr("The file couldn't be written (%1). Is the disk full?").arg(avError(rc)));
    return true;
}

void FileWriter::flush()
{
    if (!m_fmt || !m_fmt->pb) return;
    // The muxer's own buffers (a page, a fragment) go out when they're full;
    // what is in the file's buffer goes to the disk now
    avio_flush(m_fmt->pb);
    m_flushedBytes = avio_tell(m_fmt->pb);
    m_sinceFlush = 0;
}

qint64 FileWriter::bytes() const
{
    if (m_fmt && m_fmt->pb) return avio_tell(m_fmt->pb);
    return QFileInfo(m_path).size();
}

bool FileWriter::finish()
{
    if (!m_fmt) return fail(QObject::tr("The file isn't open."));
    if (m_finished) return true;
    const int ch = m_o.channels;
    bool ok = true;
    if (m_opus) {
        // The real samples plus the encoder's lookahead must come out; the
        // last packet's duration ends the file exactly at the last real sample
        const qint64 wanted = m_inFrames + m_lookahead;
        std::vector<float> frame(size_t(kOpusFrame) * ch, 0.0f);
        size_t offset = 0;
        while (ok && m_codedFrames < wanted) {
            std::fill(frame.begin(), frame.end(), 0.0f);
            const size_t take = std::min(frame.size(), m_pending.size() - offset);
            std::copy(m_pending.begin() + qsizetype(offset), m_pending.begin() + qsizetype(offset + take), frame.begin());
            offset += take;
            const int duration = int(std::min<qint64>(kOpusFrame, wanted - m_codedFrames));
            ok = encodeOpusFrame(frame.data(), duration);
        }
    } else {
        if (!m_pending.empty()) ok = encodeLavFrame(m_pending.data(), int(m_pending.size() / ch));
        if (ok) {
            avcodec_send_frame(m_enc, nullptr);
            ok = drainLav();
        }
    }
    m_pending.clear();
    if (ok) {
        if (int rc = av_write_trailer(m_fmt); rc < 0) ok = fail(QObject::tr("The file couldn't be finished (%1).").arg(avError(rc)));
    }
    m_finished = true;
    close();
    return ok;
}

void FileWriter::abandon()
{
    if (!m_fmt) return;
    const qint64 kept = m_flushedBytes;
    m_finished = true;
    close();
    // What a crash leaves: only what had reached the disk
    QFile f(m_path);
    if (f.open(QIODevice::ReadWrite)) f.resize(kept);
}
}
