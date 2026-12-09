#include "loudness.h"

#include <QFile>
#include <QJsonArray>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libswresample/swresample.h>
}
#include <ebur128.h>

#include <cmath>
#include <functional>
#include <vector>

namespace scan
{
namespace
{
constexpr double kReference = -18.0;   // ReplayGain 2.0's loudness, in LUFS

struct Measured
{
    ebur128_state *state = nullptr;
    double loudness = -HUGE_VAL, peak = 0;
    QString error;
};

// Whatever ends a measure ends its FFmpeg parts too
struct Defer
{
    std::function<void()> f;
    ~Defer() { f(); }
};

// FFmpeg's channel → its weight in the loudness sum (the LFE channel doesn't count)
int ebuChannel(AVChannel ch)
{
    switch (ch) {
    case AV_CHAN_FRONT_LEFT: return EBUR128_LEFT;
    case AV_CHAN_FRONT_RIGHT: return EBUR128_RIGHT;
    case AV_CHAN_FRONT_CENTER: return EBUR128_CENTER;
    case AV_CHAN_LOW_FREQUENCY: case AV_CHAN_LOW_FREQUENCY_2: return EBUR128_UNUSED;
    case AV_CHAN_SIDE_LEFT: case AV_CHAN_BACK_LEFT: return EBUR128_LEFT_SURROUND;
    case AV_CHAN_SIDE_RIGHT: case AV_CHAN_BACK_RIGHT: return EBUR128_RIGHT_SURROUND;
    default: return EBUR128_LEFT;   // any other speaker counts as much as a front one
    }
}

Measured measure(const QString &path)
{
    Measured m;
    AVFormatContext *fmt = nullptr;
    AVCodecContext *dec = nullptr;
    AVPacket *pkt = nullptr;
    AVFrame *frame = nullptr;
    SwrContext *swr = nullptr;
    AVChannelLayout inLayout{}, outLayout{};
    Defer cleanup{[&] {
        av_channel_layout_uninit(&inLayout);
        av_channel_layout_uninit(&outLayout);
        swr_free(&swr);
        av_frame_free(&frame);
        av_packet_free(&pkt);
        avcodec_free_context(&dec);
        avformat_close_input(&fmt);
    }};
    auto fail = [&m](const QString &why) {
        if (m.state) ebur128_destroy(&m.state);
        m.error = why;
        return m;
    };

    // FFmpeg's notes about odd files aren't for the person (a file that fails says why in its line)
    av_log_set_level(AV_LOG_ERROR);
    // Local files only: nothing in a file can make FFmpeg reach anything else
    AVDictionary *opts = nullptr;
    av_dict_set(&opts, "protocol_whitelist", "file", 0);
    const QByteArray name = QFile::encodeName(path);
    const int rc = avformat_open_input(&fmt, name.constData(), nullptr, &opts);
    av_dict_free(&opts);
    if (rc < 0) return fail(QStringLiteral("can't be opened"));
    if (avformat_find_stream_info(fmt, nullptr) < 0) return fail(QStringLiteral("not a sound file FFmpeg knows"));
    const AVCodec *codec = nullptr;
    const int si = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, &codec, 0);
    if (si < 0 || !codec) return fail(QStringLiteral("no sound in it"));
    for (unsigned i = 0; i < fmt->nb_streams; ++i)
        if (int(i) != si) fmt->streams[i]->discard = AVDISCARD_ALL;
    dec = avcodec_alloc_context3(codec);
    if (!dec || avcodec_parameters_to_context(dec, fmt->streams[si]->codecpar) < 0) return fail(QStringLiteral("no decoder"));
    dec->thread_count = 1;
    if (avcodec_open2(dec, codec, nullptr) < 0) return fail(QStringLiteral("the decoder didn't start"));
    pkt = av_packet_alloc();
    frame = av_frame_alloc();
    if (!pkt || !frame) return fail(QStringLiteral("out of memory"));

    // Decoded sound goes to the meter as floats, interleaved; DSD (decoded at
    // 352.8 kHz) and other very high rates are measured at 96 kHz
    int channels = 0, outRate = 0, inFormat = -1, inRate = 0;
    std::vector<float> buf;
    bool broken = false;
    auto convert = [&](const AVFrame *f) {
        const int room = swr_get_out_samples(swr, f ? f->nb_samples : 0);
        if (room <= 0) return;
        buf.resize(size_t(room) * size_t(channels));
        uint8_t *out[1] = {reinterpret_cast<uint8_t *>(buf.data())};
        const int n = swr_convert(swr, out, room, f ? const_cast<const uint8_t **>(f->extended_data) : nullptr, f ? f->nb_samples : 0);
        if (n > 0) ebur128_add_frames_float(m.state, buf.data(), size_t(n));
    };
    auto feed = [&](const AVFrame *f) {
        // A file can change its format, rate or channels mid-stream (a crafted one too): read
        // with the first frame's set-up, a frame's planes and samples would be overrun, so it
        // gets a new resampler, still giving the meter the first frame's channels and rate
        if (swr && f && (f->format != inFormat || f->sample_rate != inRate || av_channel_layout_compare(&f->ch_layout, &inLayout) != 0)) {
            convert(nullptr);   // what the old one still holds
            swr_free(&swr);
        }
        if (!swr) {
            if (!f || f->ch_layout.nb_channels <= 0 || f->sample_rate <= 0) return;
            AVChannelLayout layout{};
            if (f->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC) av_channel_layout_default(&layout, f->ch_layout.nb_channels);
            else av_channel_layout_copy(&layout, &f->ch_layout);
            if (!m.state) {
                av_channel_layout_copy(&outLayout, &layout);
                channels = outLayout.nb_channels;
                outRate = f->sample_rate > 192000 ? 96000 : f->sample_rate;
                m.state = ebur128_init(unsigned(channels), unsigned(outRate), EBUR128_MODE_I | EBUR128_MODE_HISTOGRAM | EBUR128_MODE_SAMPLE_PEAK);
                if (m.state) {
                    if (channels == 1) ebur128_set_channel(m.state, 0, EBUR128_DUAL_MONO);   // one speaker's sound, heard as on two
                    else
                        for (int c = 0; c < channels; ++c) ebur128_set_channel(m.state, unsigned(c), ebuChannel(av_channel_layout_channel_from_index(&outLayout, unsigned(c))));
                }
                if (!m.state) {
                    av_channel_layout_uninit(&layout);
                    broken = true;
                    return;
                }
            }
            const int rc = swr_alloc_set_opts2(&swr, &outLayout, AV_SAMPLE_FMT_FLT, outRate, &layout, AVSampleFormat(f->format), f->sample_rate, 0, nullptr);
            av_channel_layout_uninit(&layout);
            if (rc < 0 || swr_init(swr) < 0) {
                broken = true;
                return;
            }
            inFormat = f->format;
            inRate = f->sample_rate;
            av_channel_layout_uninit(&inLayout);
            if (av_channel_layout_copy(&inLayout, &f->ch_layout) < 0) {
                broken = true;
                return;
            }
        }
        convert(f);
    };
    auto drain = [&] {
        while (!broken && avcodec_receive_frame(dec, frame) == 0) {
            feed(frame);
            av_frame_unref(frame);
        }
    };
    while (!broken && av_read_frame(fmt, pkt) >= 0) {
        if (pkt->stream_index == si && avcodec_send_packet(dec, pkt) >= 0) drain();
        av_packet_unref(pkt);
    }
    avcodec_send_packet(dec, nullptr);
    drain();
    if (swr && !broken) feed(nullptr);
    if (broken || !m.state) return fail(QStringLiteral("couldn't be decoded"));

    ebur128_loudness_global(m.state, &m.loudness);
    for (int c = 0; c < channels; ++c) {
        double p = 0;
        if (ebur128_sample_peak(m.state, unsigned(c), &p) == EBUR128_SUCCESS) m.peak = std::max(m.peak, p);
    }
    if (!std::isfinite(m.loudness)) return fail(QStringLiteral("silent"));
    return m;
}

double rounded(double v) { return std::round(v * 100.0) / 100.0; }
}

AlbumLoudness::~AlbumLoudness()
{
    for (ebur128_state *s : m_states) ebur128_destroy(&s);
}

QJsonObject AlbumLoudness::add(const QString &path)
{
    Measured m = measure(path);
    if (!m.error.isEmpty()) return {{"path", path}, {"ok", false}, {"error", m.error}};
    m_states << m.state;
    m_paths << path;
    m_peak = std::max(m_peak, m.peak);
    return {{"path", path}, {"ok", true}, {"loudness", rounded(m.loudness)}, {"gain", rounded(kReference - m.loudness)}, {"peak", m.peak}};
}

QJsonObject AlbumLoudness::finish()
{
    QJsonObject line{{"album", true}, {"paths", QJsonArray::fromStringList(m_paths)}};
    double loudness = -HUGE_VAL;
    if (!m_states.isEmpty()) ebur128_loudness_global_multiple(m_states.data(), size_t(m_states.size()), &loudness);
    if (std::isfinite(loudness)) {
        line.insert("ok", true);
        line.insert("loudness", rounded(loudness));
        line.insert("gain", rounded(kReference - loudness));
        line.insert("peak", m_peak);
    } else {
        line.insert("ok", false);
        line.insert("error", QStringLiteral("nothing to measure"));
    }
    for (ebur128_state *s : m_states) ebur128_destroy(&s);
    m_states.clear();
    m_paths.clear();
    m_peak = 0;
    return line;
}
}
