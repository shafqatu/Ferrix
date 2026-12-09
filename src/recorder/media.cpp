#include "media.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavfilter/avfilter.h>
#include <libavfilter/buffersink.h>
#include <libavfilter/buffersrc.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

#include <QFile>
#include <QFileInfo>

#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

namespace Rec::Media
{
namespace
{
QString avError(int code)
{
    char text[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(code, text, sizeof text);
    return QString::fromUtf8(text);
}

// An input file, opened for local reading only
struct Input
{
    AVFormatContext *fmt = nullptr;
    int stream = -1;
    const AVCodec *codec = nullptr;
    QString error;

    explicit Input(const QString &path)
    {
        AVDictionary *opts = nullptr;
        av_dict_set(&opts, "protocol_whitelist", "file", 0);
        const QByteArray file = QFile::encodeName(path);
        const int rc = avformat_open_input(&fmt, file.constData(), nullptr, &opts);
        av_dict_free(&opts);
        if (rc < 0) {
            error = QObject::tr("“%1” couldn't be opened (%2).").arg(QFileInfo(path).fileName(), avError(rc));
            fmt = nullptr;
            return;
        }
        if (avformat_find_stream_info(fmt, nullptr) < 0) {
            error = QObject::tr("“%1” couldn't be read.").arg(QFileInfo(path).fileName());
            return;
        }
        stream = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, &codec, 0);
        if (stream < 0) error = QObject::tr("“%1” has no sound in it.").arg(QFileInfo(path).fileName());
    }
    ~Input()
    {
        if (fmt) avformat_close_input(&fmt);
    }
    bool ok() const { return fmt && stream >= 0; }
    AVStream *st() const { return fmt->streams[stream]; }
};

QVariantMap tagsOf(const AVDictionary *a, const AVDictionary *b)
{
    QVariantMap out;
    for (const AVDictionary *d : {a, b}) {
        const AVDictionaryEntry *e = nullptr;
        while ((e = av_dict_iterate(d, e))) {
            const QString key = QString::fromUtf8(e->key).toLower();
            if (key.startsWith(QLatin1String("chapter"))) continue;
            if (!out.contains(key)) out.insert(key, QString::fromUtf8(e->value));
        }
    }
    return out;
}

const char *layoutName(int channels)
{
    return channels == 1 ? "mono" : "stereo";
}
}

QString formatLabel(const QString &codec)
{
    if (codec == QLatin1String("opus")) return QStringLiteral("Opus");
    if (codec == QLatin1String("flac")) return QStringLiteral("FLAC");
    if (codec == QLatin1String("aac")) return QStringLiteral("AAC");
    if (codec == QLatin1String("mp3")) return QStringLiteral("MP3");
    if (codec == QLatin1String("vorbis")) return QStringLiteral("Vorbis");
    if (codec.startsWith(QLatin1String("pcm_"))) return QStringLiteral("WAV");
    return codec.toUpper();
}

Info probe(const QString &path)
{
    Info info;
    Input in(path);
    if (!in.ok()) {
        info.error = in.error;
        return info;
    }
    const AVStream *st = in.st();
    const AVCodecParameters *par = st->codecpar;
    info.ok = true;
    info.codec = QString::fromLatin1(avcodec_get_name(par->codec_id));
    info.container = QString::fromLatin1(in.fmt->iformat->name);
    info.channels = par->ch_layout.nb_channels;
    info.sampleRate = par->sample_rate;
    const int raw = par->bits_per_raw_sample > 0 ? par->bits_per_raw_sample : par->bits_per_coded_sample;
    info.bits = raw > 16 ? 24 : 16;
    info.bitrate = par->bit_rate > 0 ? par->bit_rate : in.fmt->bit_rate;
    if (in.fmt->duration != AV_NOPTS_VALUE && in.fmt->duration > 0) info.duration = double(in.fmt->duration) / AV_TIME_BASE;
    else if (st->duration != AV_NOPTS_VALUE) info.duration = st->duration * av_q2d(st->time_base);
    for (unsigned i = 0; i < in.fmt->nb_chapters; ++i) {
        const AVChapter *c = in.fmt->chapters[i];
        const AVDictionaryEntry *t = av_dict_get(c->metadata, "title", nullptr, 0);
        info.chapters << Marker{t ? QString::fromUtf8(t->value) : QObject::tr("Marker %1").arg(i + 1), c->start * av_q2d(c->time_base)};
    }
    sortMarkers(info.chapters);
    // MP4 chapters start at 0: the "Start" chapter put there (writer.cpp) isn't a marker
    if (info.container.startsWith(QLatin1String("mov")) && !info.chapters.isEmpty() && info.chapters.first().time < 0.001
        && info.chapters.first().name == QLatin1String("Start"))
        info.chapters.removeFirst();
    info.tags = tagsOf(in.fmt->metadata, st->metadata);
    // Opus in Ogg: the bit rate on average, from the size, when the stream doesn't say
    if (info.bitrate <= 0 && info.duration > 0) info.bitrate = qint64(QFileInfo(path).size() * 8 / info.duration);
    return info;
}

CopyResult copyPackets(const QString &inPath, const QString &outPath, const char *muxer, const Ranges &keep,
                       const Markers &mp4Chapters, double chaptersEnd, double realDuration, int primingSamples)
{
    CopyResult r;
    Input in(inPath);
    if (!in.ok()) {
        r.error = in.error;
        return r;
    }
    AVStream *ist = in.st();
    AVFormatContext *out = nullptr;
    const QByteArray file = QFile::encodeName(outPath);
    if (int rc = avformat_alloc_output_context2(&out, nullptr, muxer, file.constData()); rc < 0 || !out) {
        r.error = QObject::tr("The new file couldn't be started (%1).").arg(avError(rc));
        return r;
    }
    std::unique_ptr<AVFormatContext, void (*)(AVFormatContext *)> guard(out, [](AVFormatContext *f) {
        if (f->pb) avio_closep(&f->pb);
        avformat_free_context(f);
    });
    AVStream *ost = avformat_new_stream(out, nullptr);
    if (!ost || avcodec_parameters_copy(ost->codecpar, ist->codecpar) < 0) {
        r.error = QObject::tr("The new file couldn't be started.");
        return r;
    }
    ost->codecpar->codec_tag = 0;
    ost->time_base = ist->time_base;

    const bool mp4 = qstrcmp(muxer, "ipod") == 0 || qstrcmp(muxer, "mp4") == 0;
    if (mp4) FileWriter::addMp4Chapters(out, mp4Chapters, chaptersEnd);
    if (qstrcmp(muxer, "wav") == 0) out->flags |= AVFMT_FLAG_BITEXACT;   // TagLib writes the INFO list
    if (int rc = avio_open(&out->pb, file.constData(), AVIO_FLAG_WRITE); rc < 0) {
        r.error = QObject::tr("The new file couldn't be written (%1).").arg(avError(rc));
        return r;
    }
    AVDictionary *opts = nullptr;
    if (mp4) av_dict_set(&opts, "movflags", "+faststart", 0);
    if (qstrcmp(muxer, "wav") == 0) av_dict_set(&opts, "rf64", "auto", 0);
    const int hrc = avformat_write_header(out, &opts);
    av_dict_free(&opts);
    if (hrc < 0) {
        r.error = QObject::tr("The new file couldn't be started (%1).").arg(avError(hrc));
        return r;
    }

    const double tb = av_q2d(ist->time_base);
    // Where the real sound of the input ends, in its time base
    double real = realDuration > 0 ? realDuration : 0;
    if (real <= 0 && in.fmt->duration != AV_NOPTS_VALUE && in.fmt->duration > 0) real = double(in.fmt->duration) / AV_TIME_BASE;
    const qint64 realEnd = real > 0 ? qint64(std::llround(real / tb)) : std::numeric_limits<qint64>::max();
    const bool runUp = ist->codecpar->codec_id == AV_CODEC_ID_AAC;
    const qint64 shift = primingSamples > 0 ? av_rescale_q(primingSamples, AVRational{1, std::max(1, ist->codecpar->sample_rate)}, ist->time_base) : 0;

    r.actual = Ranges(keep.size(), Range{-1, -1});
    qint64 firstPts = AV_NOPTS_VALUE, outPos = 0, lastPts = AV_NOPTS_VALUE, lastDur = 0;
    AVPacket *pkt = av_packet_alloc();
    AVPacket *held = av_packet_alloc();     // the last packet, written once the next one comes (or shortened at the end)
    AVPacket *skipped = av_packet_alloc();  // the packet just before a kept stretch (AAC's run-up)
    bool haveHeld = false, haveSkipped = false, wroteAny = false, ok = true;
    qint64 heldEnd = 0;                     // the held packet's end in the input's own times

    auto writeHeld = [&](qint64 shortenTo) {
        if (!haveHeld) return;
        if (shortenTo >= 0) held->duration = std::clamp<qint64>(shortenTo, 1, held->duration);
        av_packet_rescale_ts(held, ist->time_base, ost->time_base);
        held->stream_index = 0;
        held->pos = -1;
        if (int rc = av_interleaved_write_frame(out, held); rc < 0) {
            r.error = QObject::tr("The new file couldn't be written (%1).").arg(avError(rc));
            ok = false;
        }
        av_packet_unref(held);
        haveHeld = false;
    };
    // A packet into the output: rebased (ranges) or as it is (everything)
    auto put = [&](AVPacket *p, qint64 sourceEnd) {
        writeHeld(-1);
        av_packet_free_side_data(p);
        if (!keep.isEmpty()) {
            p->pts = p->dts = firstPts + outPos;
            outPos += p->duration;
        }
        av_packet_move_ref(held, p);
        haveHeld = true;
        heldEnd = sourceEnd;
        wroteAny = true;
    };

    while (ok && av_read_frame(in.fmt, pkt) >= 0) {
        if (pkt->stream_index != in.stream) {
            av_packet_unref(pkt);
            continue;
        }
        if (pkt->pts == AV_NOPTS_VALUE) pkt->pts = pkt->dts != AV_NOPTS_VALUE ? pkt->dts : (lastPts == AV_NOPTS_VALUE ? 0 : lastPts + lastDur);
        if (pkt->dts == AV_NOPTS_VALUE) pkt->dts = pkt->pts;
        if (pkt->duration <= 0) pkt->duration = lastDur > 0 ? lastDur : 1;
        pkt->pts -= shift;
        pkt->dts -= shift;
        if (firstPts == AV_NOPTS_VALUE) firstPts = pkt->pts;
        lastPts = pkt->pts + shift;
        lastDur = pkt->duration;
        const qint64 end = pkt->pts + pkt->duration;
        // Nothing but the encoder's padding past the real end
        if (pkt->pts >= realEnd && wroteAny) {
            av_packet_unref(pkt);
            continue;
        }
        if (keep.isEmpty()) {
            put(pkt, end);
            continue;
        }
        // A packet's time is where its sound plays (the first Opus packet
        // starts before 0 by the pre-skip, which the decoder drops)
        const double t0 = pkt->pts * tb, t1 = end * tb, mid = (t0 + t1) / 2;
        int which = -1;
        for (int i = 0; i < keep.size(); ++i)
            if (mid >= keep[i].from && mid < keep[i].to) { which = i; break; }
        if (which < 0) {
            av_packet_unref(skipped);
            av_packet_move_ref(skipped, pkt);
            haveSkipped = true;
            continue;
        }
        if (r.actual[which].from < 0) {
            r.actual[which].from = std::max(0.0, t0);
            // AAC: the first packet of the new file is eaten as priming, so the one before goes first
            if (runUp && !wroteAny && haveSkipped) put(skipped, skipped->pts + skipped->duration);
        }
        r.actual[which].to = std::min(t1, real > 0 ? real : t1);
        put(pkt, end);
        haveSkipped = false;
    }
    // The last packet ends where the sound does
    if (haveHeld && ok) {
        const qint64 over = std::max<qint64>(0, heldEnd - realEnd);
        writeHeld(over > 0 ? held->duration - over : -1);
    }
    av_packet_free(&pkt);
    av_packet_free(&held);
    av_packet_free(&skipped);
    if (ok) {
        if (int rc = av_write_trailer(out); rc < 0) {
            r.error = QObject::tr("The new file couldn't be finished (%1).").arg(avError(rc));
            ok = false;
        }
    }
    // A range nothing fell in (too short): it starts and ends where it was asked
    for (int i = 0; i < r.actual.size(); ++i)
        if (r.actual[i].from < 0) r.actual[i] = Range{keep[i].from, keep[i].from};
    r.ok = ok;
    return r;
}

DecodeResult decode(const QString &path, const Sink &sink, int channels, double from, double to)
{
    DecodeResult r;
    Input in(path);
    if (!in.ok()) {
        r.error = in.error;
        return r;
    }
    AVStream *st = in.st();
    AVCodecContext *dec = avcodec_alloc_context3(in.codec);
    std::unique_ptr<AVCodecContext, void (*)(AVCodecContext *)> decGuard(dec, [](AVCodecContext *c) { avcodec_free_context(&c); });
    if (!dec || avcodec_parameters_to_context(dec, st->codecpar) < 0) {
        r.error = QObject::tr("The sound couldn't be decoded.");
        return r;
    }
    dec->pkt_timebase = st->time_base;
    if (int rc = avcodec_open2(dec, in.codec, nullptr); rc < 0) {
        r.error = QObject::tr("The sound couldn't be decoded (%1).").arg(avError(rc));
        return r;
    }
    const int outCh = channels > 0 ? std::clamp(channels, 1, 2) : std::clamp(st->codecpar->ch_layout.nb_channels, 1, 2);
    r.channels = outCh;
    AVChannelLayout outLayout;
    av_channel_layout_default(&outLayout, outCh);

    const qint64 fromSample = from > 0 ? qint64(std::llround(from * kRate)) : 0;
    const qint64 toSample = to >= 0 ? qint64(std::llround(to * kRate)) : std::numeric_limits<qint64>::max();
    qint64 pos = 0;            // the next output sample's place in the recording
    bool placed = from <= 0;   // after a seek, the first frame's time places it
    if (from > 0) {
        // A second early: decoders need a little run-up
        const qint64 ts = qint64((std::max(0.0, from - 1.0)) / av_q2d(st->time_base));
        if (av_seek_frame(in.fmt, in.stream, ts, AVSEEK_FLAG_BACKWARD) < 0) {
            av_seek_frame(in.fmt, in.stream, 0, AVSEEK_FLAG_BACKWARD);
        }
        avcodec_flush_buffers(dec);
    }

    SwrContext *swr = nullptr;
    std::unique_ptr<SwrContext *, void (*)(SwrContext **)> swrGuard(&swr, [](SwrContext **s) { swr_free(s); });
    // What the resampler was set up for: it reads every frame as these say
    AVChannelLayout inLayout{};
    int inFormat = -1, inRate = 0;
    std::vector<float> buf;
    AVFrame *frame = av_frame_alloc();
    AVPacket *pkt = av_packet_alloc();
    bool stop = false, ok = true;

    // Samples from the resampler, placed on the recording's timeline and cut to from/to
    auto deliver = [&](const float *x, int n) {
        qint64 start = pos, end = pos + n;
        pos = end;
        const qint64 a = std::max(start, fromSample), b = std::min(end, toSample);
        if (start >= toSample) { stop = true; return; }
        if (b <= a) return;
        if (!sink(x + (a - start) * outCh, int(b - a))) stop = true;
        r.frames += b - a;
        if (end >= toSample) stop = true;
    };
    // What the resampler still holds (only when the rate changes)
    auto drain = [&] {
        for (;;) {
            const int room = swr_get_out_samples(swr, 0);
            if (room <= 0) break;
            buf.resize(size_t(room) * outCh);
            uint8_t *outPtr = reinterpret_cast<uint8_t *>(buf.data());
            const int n = swr_convert(swr, &outPtr, room, nullptr, 0);
            if (n <= 0) break;
            deliver(buf.data(), n);
            if (stop) break;
        }
    };
    auto convert = [&](AVFrame *f) {
        if (f->ch_layout.nb_channels <= 0 || f->sample_rate <= 0) return;   // a damaged frame
        // A file can change its format, rate or channels mid-stream (a crafted one too): read
        // with the old set-up, the frame's planes and samples would be overrun, so it gets a new one
        if (swr && (f->format != inFormat || f->sample_rate != inRate || av_channel_layout_compare(&f->ch_layout, &inLayout) != 0)) {
            drain();
            swr_free(&swr);
            if (stop) return;
        }
        if (!swr) {
            if (swr_alloc_set_opts2(&swr, &outLayout, AV_SAMPLE_FMT_FLT, kRate, &f->ch_layout, AVSampleFormat(f->format), f->sample_rate, 0, nullptr) < 0
                || swr_init(swr) < 0) {
                r.error = QObject::tr("The sound couldn't be converted.");
                ok = false;
                stop = true;
                return;
            }
            inFormat = f->format;
            inRate = f->sample_rate;
            av_channel_layout_uninit(&inLayout);
            if (av_channel_layout_copy(&inLayout, &f->ch_layout) < 0) {
                r.error = QObject::tr("The sound couldn't be converted.");
                ok = false;
                stop = true;
                return;
            }
        }
        if (!placed) {
            placed = true;
            const qint64 t = f->best_effort_timestamp != AV_NOPTS_VALUE ? f->best_effort_timestamp : f->pts;
            pos = t != AV_NOPTS_VALUE ? qint64(std::llround(t * av_q2d(st->time_base) * kRate)) : 0;
        }
        const int room = swr_get_out_samples(swr, f ? f->nb_samples : 0);
        if (room <= 0) return;
        buf.resize(size_t(room) * outCh);
        uint8_t *outPtr = reinterpret_cast<uint8_t *>(buf.data());
        const int n = swr_convert(swr, &outPtr, room, f ? const_cast<const uint8_t **>(f->extended_data) : nullptr, f ? f->nb_samples : 0);
        if (n > 0) deliver(buf.data(), n);
    };
    auto receive = [&] {
        while (!stop) {
            const int rc = avcodec_receive_frame(dec, frame);
            if (rc == AVERROR(EAGAIN) || rc == AVERROR_EOF) break;
            if (rc < 0) break;   // a damaged frame: go on with the next
            convert(frame);
            av_frame_unref(frame);
        }
    };
    while (!stop && av_read_frame(in.fmt, pkt) >= 0) {
        if (pkt->stream_index == in.stream) {
            // A broken packet (the torn end of a crashed file) is skipped, not fatal
            if (avcodec_send_packet(dec, pkt) >= 0) receive();
        }
        av_packet_unref(pkt);
    }
    if (!stop) {
        avcodec_send_packet(dec, nullptr);
        receive();
    }
    if (!stop && swr) drain();
    av_frame_free(&frame);
    av_packet_free(&pkt);
    av_channel_layout_uninit(&outLayout);
    av_channel_layout_uninit(&inLayout);
    r.ok = ok;
    return r;
}

qint64 decodedFrames(const QString &path)
{
    const DecodeResult r = decode(path, [](const float *, int) { return true; });
    return r.ok ? r.frames : -1;
}

// ---- filters -------------------------------------------------------------------------------------

FilterChain::~FilterChain()
{
    avfilter_graph_free(&m_graph);
    av_frame_free(&m_in);
    av_frame_free(&m_out);
}

bool FilterChain::open(const QString &description, int channels, QString *error)
{
    auto fail = [error](const QString &why) {
        if (error) *error = why;
        return false;
    };
    m_channels = std::clamp(channels, 1, 2);
    m_graph = avfilter_graph_alloc();
    m_in = av_frame_alloc();
    m_out = av_frame_alloc();
    if (!m_graph || !m_in || !m_out) return fail(QObject::tr("Out of memory."));
    const QByteArray args = QStringLiteral("sample_rate=%1:sample_fmt=flt:channel_layout=%2:time_base=1/%1")
                                .arg(kRate).arg(QString::fromLatin1(layoutName(m_channels))).toLatin1();
    if (avfilter_graph_create_filter(&m_src, avfilter_get_by_name("abuffer"), "in", args.constData(), nullptr, m_graph) < 0
        || avfilter_graph_create_filter(&m_sink, avfilter_get_by_name("abuffersink"), "out", nullptr, nullptr, m_graph) < 0)
        return fail(QObject::tr("The filters couldn't be set up."));
    // The chain ends in the same format it starts with
    const QByteArray chain = (description + QStringLiteral(",aformat=sample_fmts=flt:sample_rates=%1:channel_layouts=%2")
                                                .arg(kRate).arg(QString::fromLatin1(layoutName(m_channels)))).toUtf8();
    AVFilterInOut *outputs = avfilter_inout_alloc(), *inputs = avfilter_inout_alloc();
    outputs->name = av_strdup("in");
    outputs->filter_ctx = m_src;
    outputs->pad_idx = 0;
    outputs->next = nullptr;
    inputs->name = av_strdup("out");
    inputs->filter_ctx = m_sink;
    inputs->pad_idx = 0;
    inputs->next = nullptr;
    const int rc = avfilter_graph_parse_ptr(m_graph, chain.constData(), &inputs, &outputs, nullptr);
    avfilter_inout_free(&inputs);
    avfilter_inout_free(&outputs);
    if (rc < 0) return fail(QObject::tr("The filters couldn't be set up (%1).").arg(avError(rc)));
    if (int c = avfilter_graph_config(m_graph, nullptr); c < 0) return fail(QObject::tr("The filters couldn't be set up (%1).").arg(avError(c)));
    m_pts = 0;
    return true;
}

bool FilterChain::command(const char *filter, const char *command, const char *argument)
{
    char answer[256] = {};
    return m_graph && avfilter_graph_send_command(m_graph, filter, command, argument, answer, sizeof answer, 0) >= 0;
}

bool FilterChain::push(const float *samples, int frames, const Out &out)
{
    // In pieces of up to 4096, so frames stay small
    while (frames > 0) {
        const int n = std::min(frames, 4096);
        av_frame_unref(m_in);
        m_in->format = AV_SAMPLE_FMT_FLT;
        m_in->sample_rate = kRate;
        m_in->nb_samples = n;
        av_channel_layout_default(&m_in->ch_layout, m_channels);
        if (av_frame_get_buffer(m_in, 0) < 0) return false;
        std::memcpy(m_in->data[0], samples, size_t(n) * m_channels * sizeof(float));
        m_in->pts = m_pts;
        m_pts += n;
        if (av_buffersrc_add_frame_flags(m_src, m_in, AV_BUFFERSRC_FLAG_KEEP_REF) < 0) return false;
        if (!pull(out)) return false;
        samples += size_t(n) * m_channels;
        frames -= n;
    }
    return true;
}

bool FilterChain::pull(const Out &out)
{
    for (;;) {
        const int rc = av_buffersink_get_frame(m_sink, m_out);
        if (rc == AVERROR(EAGAIN) || rc == AVERROR_EOF) return true;
        if (rc < 0) return false;
        const bool go = out(reinterpret_cast<const float *>(m_out->data[0]), m_out->nb_samples);
        av_frame_unref(m_out);
        if (!go) return false;
    }
}

bool FilterChain::finish(const Out &out)
{
    if (av_buffersrc_add_frame_flags(m_src, nullptr, 0) < 0) return false;
    return pull(out);
}

int FilterChain::measureDelay(const QString &description, int channels)
{
    // Half a second of faint noise with a click at 0.1 s; where the click
    // comes out is the delay
    FilterChain probe;
    if (!probe.open(description, channels)) return 0;
    const int n = kRate / 2, at = kRate / 10;
    std::vector<float> x(size_t(n) * probe.channels());
    quint32 seed = 12345;
    for (float &v : x) {
        seed = seed * 1664525u + 1013904223u;
        v = (float(seed >> 8) / float(1 << 24) - 0.5f) * 2e-4f;
    }
    for (int c = 0; c < probe.channels(); ++c) x[size_t(at) * probe.channels() + c] = 0.9f;
    std::vector<float> y;
    auto collect = [&y](const float *s, int frames) {
        y.insert(y.end(), s, s + frames);
        return true;
    };
    // Extra quiet after it, so a late click still comes out
    std::vector<float> tail(size_t(kRate / 5) * probe.channels(), 0.0f);
    if (!probe.push(x.data(), n, collect) || !probe.push(tail.data(), kRate / 5, collect) || !probe.finish(collect)) return 0;
    int best = 0;
    float peak = 0;
    for (size_t i = 0; i < y.size(); ++i)
        if (std::abs(y[i]) > peak) { peak = std::abs(y[i]); best = int(i / size_t(probe.channels())); }
    const int delay = best - at;
    return delay > 0 && delay < kRate / 5 ? delay : 0;
}

QString noiseFilter(const NoiseSettings &s)
{
    // How much the noise is lowered, in dB
    const double nr = s.strength == QLatin1String("light") ? 6 : s.strength == QLatin1String("strong") ? 24 : 12;
    const double nf = std::clamp(s.floorDb, -80.0, -20.0);
    QStringList parts;
    if (s.rumbleCut) parts << QStringLiteral("highpass=f=80");
    parts << QStringLiteral("afftdn=nr=%1:nf=%2:tn=%3").arg(nr).arg(nf, 0, 'f', 1).arg(s.sampleFrom >= 0 ? 0 : 1);
    return parts.join(u',');
}

double levelDb(const QString &path, double from, double to)
{
    double sum = 0;
    qint64 n = 0;
    decode(path, [&](const float *x, int frames) {
        for (int i = 0; i < frames; ++i) { sum += double(x[i]) * x[i]; ++n; }
        return true;
    }, 1, from, to);
    if (n == 0 || sum <= 0) return -80;
    return 10 * std::log10(sum / n);
}

TranscodeResult transcode(const TranscodeJob &job)
{
    TranscodeResult r;
    const Info info = probe(job.in);
    if (!info.ok) {
        r.error = info.error;
        return r;
    }
    const int ch = std::clamp(info.channels, 1, 2);
    WriterOptions o = job.writer;
    o.channels = ch;
    o.bits = info.bits;
    if (o.preset && o.preset->codec == Preset::Opus && o.preset->channels > 0) o.channels = o.preset->channels;
    FileWriter writer;
    if (!writer.open(job.out, o)) {
        r.error = writer.error();
        return r;
    }

    const double total = (job.to > job.from ? job.to - job.from : info.duration - job.from) * kRate;
    const qint64 base = qint64(std::llround(std::max(0.0, job.from) * kRate));   // samples skipped before
    struct SampleRange { qint64 a, b; };
    QList<SampleRange> keep;
    for (const Range &k : job.keep) keep << SampleRange{qint64(std::llround(k.from * kRate)), qint64(std::llround(k.to * kRate))};

    qint64 drop = 0;       // filter output to throw away first (the noise sample, the filter's delay)
    qint64 outPos = base;  // the next sample's place in the recording
    bool cancelled = false, writeFailed = false;
    std::vector<float> mono;
    // Into the writer, cut to the ranges, with the channels the writer wants
    auto sinkOut = [&](const float *x, int frames) -> bool {
        if (drop > 0) {
            const int d = int(std::min<qint64>(drop, frames));
            drop -= d;
            x += size_t(d) * ch;
            frames -= d;
            if (frames == 0) return true;
        }
        const qint64 start = outPos, end = outPos + frames;
        outPos = end;
        auto put = [&](const float *s, qint64 n) {
            if (n <= 0) return;
            if (o.channels == ch) {
                if (!writer.write(s, n)) writeFailed = true;
                return;
            }
            // Mono file into a stereo preset or the other way round
            mono.resize(size_t(n) * o.channels);
            for (qint64 i = 0; i < n; ++i) {
                if (o.channels == 1) mono[size_t(i)] = (s[i * 2] + s[i * 2 + 1]) * 0.5f;
                else mono[size_t(i) * 2] = mono[size_t(i) * 2 + 1] = s[i];
            }
            if (!writer.write(mono.data(), n)) writeFailed = true;
        };
        if (keep.isEmpty()) put(x, frames);
        else
            for (const SampleRange &k : keep) {
                const qint64 a = std::max(start, k.a), b = std::min(end, k.b);
                if (b > a) put(x + (a - start) * ch, b - a);
            }
        if (job.progress && total > 0 && !job.progress(std::clamp((outPos - base) / total, 0.0, 1.0))) cancelled = true;
        return !cancelled && !writeFailed;
    };

    DecodeResult d;
    if (job.denoise) {
        NoiseSettings ns = job.noise;
        const bool sample = ns.sampleTo > ns.sampleFrom && ns.sampleFrom >= 0;
        if (sample) ns.floorDb = levelDb(job.in, ns.sampleFrom, ns.sampleTo);
        const QString desc = noiseFilter(ns);
        const int delay = FilterChain::measureDelay(desc, ch);
        FilterChain chain;
        QString err;
        if (!chain.open(desc, ch, &err)) {
            writer.abandon();
            QFile::remove(job.out);
            r.error = err;
            return r;
        }
        drop = delay;
        if (sample) {
            // Learn the noise from the quiet stretch first: afftdn listens
            // between "start" and "stop" and keeps that as the noise to take away
            std::vector<float> stretch;
            decode(job.in, [&](const float *x, int frames) {
                stretch.insert(stretch.end(), x, x + size_t(frames) * ch);
                return true;
            }, ch, ns.sampleFrom, ns.sampleTo);
            const int frames = int(stretch.size() / size_t(ch));
            if (frames > 0) {
                chain.command("afftdn", "sample_noise", "start");
                drop += frames;
                chain.push(stretch.data(), frames, sinkOut);
                chain.command("afftdn", "sample_noise", "stop");
            }
        }
        d = decode(job.in, [&](const float *x, int frames) { return chain.push(x, frames, sinkOut); }, ch, job.from, job.to);
        if (d.ok && !cancelled && !writeFailed) {
            // The filter holds its last `delay` samples back: quiet pushed in
            // after the end brings them out, and nothing past the recording's
            // own end is kept
            const qint64 end = base + d.frames;
            auto capped = [&](const float *x, int frames) {
                const qint64 stillDropped = std::min<qint64>(drop, frames);
                const qint64 room = end - outPos + stillDropped;
                if (room <= 0) return true;
                return sinkOut(x, int(std::min<qint64>(frames, room)));
            };
            std::vector<float> tail(size_t(std::max(delay, 1)) * ch, 0.0f);
            chain.push(tail.data(), std::max(delay, 1), capped);
            chain.finish(capped);
        }
    } else {
        d = decode(job.in, sinkOut, ch, job.from, job.to);
    }
    if (!d.ok || cancelled || writeFailed) {
        writer.abandon();
        QFile::remove(job.out);
        r.error = cancelled ? QObject::tr("Stopped.") : (!d.ok ? d.error : writer.error());
        return r;
    }
    r.frames = writer.frames();
    if (!writer.finish()) {
        QFile::remove(job.out);
        r.error = writer.error();
        return r;
    }
    r.ok = true;
    return r;
}

QByteArray peaksOf(const QString &path, double *duration)
{
    QByteArray peaks;
    PeakMaker maker;
    const DecodeResult r = decode(path, [&](const float *x, int frames) {
        maker.add(x, frames, 1, peaks);
        return true;
    }, 1);
    maker.flush(peaks);
    if (duration) *duration = r.ok ? double(r.frames) / kRate : 0;
    return peaks;
}
}
