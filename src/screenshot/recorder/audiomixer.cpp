#include "audiomixer.h"
#include "encoder.h"
#include "timeline.h"

#include <QGuiApplication>
#include <QtEndian>
#include <cmath>
#include <cstring>

namespace rec {
namespace {
constexpr int kFrameBytes = AudioMixer::kChannels * 2;
constexpr qint64 kBlock = 960;                          // 20 ms
// Sound is written this far behind "now", so every source's late chunks are in.
constexpr qint64 kDelay = AudioMixer::kRate * 150 / 1000;
// A chunk that arrives now was heard about this long ago (PipeWire's quantum).
constexpr qint64 kArrival = AudioMixer::kRate * 25 / 1000;
// A source that strays further than this from the clock is set right
// (lost samples, or its own clock running at a slightly different speed).
constexpr qint64 kSlack = AudioMixer::kRate * 60 / 1000;
}

AudioMixer::AudioMixer(Timeline *timeline, bool testTones, QObject *parent)
    : QObject(parent), m_timeline(timeline), m_testTones(testTones)
{
    m_tick.setInterval(20);
    m_tick.setParent(this);   // moves with the mixer to its thread
    connect(&m_tick, &QTimer::timeout, this, &AudioMixer::tick);
}

AudioMixer::~AudioMixer()
{
    for (int i = 0; i < 2; ++i) stopInput(i);
}

qint64 AudioMixer::nowIndex() const
{
    return m_timeline->nowUs() * kRate / 1000000;
}

void AudioMixer::begin(QObject *encoder, bool mic, bool app)
{
    m_encoder = qobject_cast<Encoder *>(encoder);
    m_out = 0;
    m_paused = false;
    m_in[Mic].on = mic;
    m_in[App].on = app;
    for (int i = 0; i < 2; ++i)
        if (m_in[i].on) startInput(i);
    m_levelClock.start();
    m_tick.start();
}

void AudioMixer::setSource(int which, bool on)
{
    if (which < 0 || which > 1 || m_in[which].on == on) return;
    m_in[which].on = on;
    if (on && !m_paused && m_encoder) startInput(which);
    if (!on) stopInput(which);
    if (which == Mic && !on) { m_level = 0; emit level(0); }
}

void AudioMixer::pause()
{
    if (m_paused) return;
    m_paused = true;
    // The timeline stopped at the pause: write everything up to it.
    produce(nowIndex() + kBlock - 1);
    for (int i = 0; i < 2; ++i) stopInput(i);
    m_level = 0;
    emit level(0);
}

void AudioMixer::resume()
{
    if (!m_paused) return;
    m_paused = false;
    for (int i = 0; i < 2; ++i)
        if (m_in[i].on) startInput(i);
}

void AudioMixer::end()
{
    m_tick.stop();
    if (!m_paused) produce(nowIndex() + kBlock - 1);
    for (int i = 0; i < 2; ++i) stopInput(i);
    m_encoder = nullptr;
    m_level = 0;
    emit level(0);
}

void AudioMixer::startInput(int which)
{
    Input &in = m_in[which];
    stopInput(which);
    in.anchored = false;
    in.fifo.clear();
    in.partial.clear();
    if (m_testTones) {
        in.tone = new QTimer(this);
        in.tone->setInterval(21);
        in.toneClock.start();
        in.toneFrames = 0;
        connect(in.tone, &QTimer::timeout, this, [this, which] { makeTone(which); });
        in.tone->start();
        return;
    }
    const QString app = QGuiApplication::applicationDisplayName().isEmpty()
        ? QStringLiteral("Screenshot") : QGuiApplication::applicationDisplayName();
    // Named for the app, so the top bar's microphone light says who listens.
    QString props = QStringLiteral("{ application.name = \"%1\" media.name = \"%2\" %3}")
                        .arg(app, which == Mic ? QStringLiteral("Screen recording: microphone")
                                               : QStringLiteral("Screen recording: sound from apps"),
                             // The default output's monitor: what the apps play
                             which == App ? QStringLiteral("stream.capture.sink = true ") : QString());
    auto *p = new QProcess(this);
    in.process = p;
    p->setStandardErrorFile(QProcess::nullDevice());
    connect(p, &QProcess::readyReadStandardOutput, this, [this, which, p] { take(which, p->readAllStandardOutput()); });
    connect(p, &QProcess::finished, this, [this, which, p](int code, QProcess::ExitStatus) {
        if (m_in[which].process != p) return;   // stopped on purpose
        m_in[which].process = nullptr;
        p->deleteLater();
        emit sourceFailed(which, code == 0 ? tr("The sound device went away.") : tr("PipeWire could not be reached."));
    });
    connect(p, &QProcess::errorOccurred, this, [this, which, p](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart || m_in[which].process != p) return;
        m_in[which].process = nullptr;
        p->deleteLater();
        emit sourceFailed(which, tr("pw-record is missing."));
    });
    p->start(QStringLiteral("pw-record"),
             {QStringLiteral("--raw"), QStringLiteral("--rate"), QString::number(kRate),
              QStringLiteral("--channels"), QString::number(kChannels), QStringLiteral("--format"), QStringLiteral("s16"),
              QStringLiteral("--latency"), QStringLiteral("20ms"), QStringLiteral("-P"), props, QStringLiteral("-")});
}

void AudioMixer::stopInput(int which)
{
    Input &in = m_in[which];
    if (in.tone) {
        in.tone->stop();
        in.tone->deleteLater();
        in.tone = nullptr;
    }
    if (QProcess *p = in.process) {
        in.process = nullptr;   // its finished() is now expected
        p->disconnect(this);
        p->terminate();
        if (!p->waitForFinished(500)) p->kill();
        p->deleteLater();
    }
    in.fifo.clear();
    in.partial.clear();
    in.anchored = false;
}

void AudioMixer::makeTone(int which)
{
    // A test source with its own clock, like a real device: the mic beeps
    // 440 Hz for the first 200 ms of every second, the apps hum 660 Hz.
    Input &in = m_in[which];
    const qint64 due = in.toneClock.nsecsElapsed() * kRate / 1000000000;
    const qint64 n = due - in.toneFrames;
    if (n <= 0) return;
    QByteArray data(int(n * kFrameBytes), '\0');
    auto *s = reinterpret_cast<qint16 *>(data.data());
    for (qint64 i = 0; i < n; ++i) {
        const qint64 f = in.toneFrames + i;
        const double t = double(f) / kRate;
        double v = 0;
        if (which == Mic) v = (std::fmod(t, 1.0) < 0.2) ? 0.4 * std::sin(2 * M_PI * 440 * t) : 0;
        else v = 0.1 * std::sin(2 * M_PI * 660 * t);
        const qint16 sample = qToLittleEndian(qint16(v * 32767));
        s[i * 2] = sample;
        s[i * 2 + 1] = sample;
    }
    in.toneFrames = due;
    take(which, data);
}

void AudioMixer::take(int which, QByteArray data)
{
    Input &in = m_in[which];
    if (m_paused || !in.on || !m_encoder) return;
    if (!in.partial.isEmpty()) { data.prepend(in.partial); in.partial.clear(); }
    const int whole = data.size() - data.size() % kFrameBytes;
    if (whole < data.size()) { in.partial = data.mid(whole); data.truncate(whole); }
    qint64 n = data.size() / kFrameBytes;
    if (n == 0) return;

    if (!in.used) { in.used = true; emit sourceUsed(which); }

    if (which == Mic) {
        int peak = 0;
        const auto *s = reinterpret_cast<const qint16 *>(data.constData());
        for (qint64 i = 0; i < n * kChannels; ++i) peak = std::max(peak, std::abs(int(qFromLittleEndian(s[i]))));
        // On a decibel scale: −60 dB is empty, 0 dB full; rises at once, falls slowly.
        const double db = peak > 0 ? 20 * std::log10(peak / 32768.0) : -96;
        const double now = qBound(0.0, (db + 60) / 60, 1.0);
        m_level = now > m_level ? now : m_level * 0.8 + now * 0.2;
        if (m_levelClock.elapsed() >= 60) { m_levelClock.restart(); emit level(m_level); }
    }

    // Where on the timeline this chunk ends, judging by when it arrived.
    const qint64 end = nowIndex() - kArrival;
    if (!in.anchored) {
        in.anchored = true;
        in.startIndex = end - n;
    } else {
        const qint64 expected = in.startIndex + in.fifo.size() / kFrameBytes + n;
        const qint64 off = end - expected;
        if (off > kSlack) {
            // The source fell behind (lost samples): silence fills the gap.
            in.fifo.append(QByteArray(int(off * kFrameBytes), '\0'));
        } else if (off < -kSlack) {
            // The source runs ahead of the clock: skip what's too much.
            const qint64 drop = std::min(-off, n);
            data.remove(0, int(drop * kFrameBytes));
            n -= drop;
        }
    }
    in.fifo.append(data);
    // Never hold more than a few seconds (nothing is taking it).
    const qint64 maxFrames = kRate * 5;
    const qint64 have = in.fifo.size() / kFrameBytes;
    if (have > maxFrames) {
        in.fifo.remove(0, int((have - maxFrames) * kFrameBytes));
        in.startIndex += have - maxFrames;
    }
}

void AudioMixer::tick()
{
    if (m_paused || !m_encoder) return;
    produce(nowIndex() - kDelay);
}

void AudioMixer::produce(qint64 untilIndex)
{
    if (!m_encoder) return;
    while (m_out + kBlock <= untilIndex) {
        for (int which = 0; which < 2; ++which) {
            Input &in = m_in[which];
            QByteArray block(int(kBlock * kFrameBytes), '\0');
            if (in.anchored && !in.fifo.isEmpty()) {
                // Frames from before this block came too late: they go.
                if (in.startIndex < m_out) {
                    const qint64 late = std::min<qint64>(m_out - in.startIndex, in.fifo.size() / kFrameBytes);
                    in.fifo.remove(0, int(late * kFrameBytes));
                    in.startIndex += late;
                }
                // The part of the block the fifo covers; the rest stays silent.
                const qint64 from = in.startIndex - m_out;     // ≥ 0 now
                if (from < kBlock) {
                    const qint64 count = std::min<qint64>(kBlock - from, in.fifo.size() / kFrameBytes);
                    if (count > 0) {
                        std::memcpy(block.data() + from * kFrameBytes, in.fifo.constData(), size_t(count * kFrameBytes));
                        in.fifo.remove(0, int(count * kFrameBytes));
                        in.startIndex += count;
                    }
                }
            }
            m_encoder->pushAudio(2 + which, m_out * 1000 / kRate, block);
        }
        m_out += kBlock;
    }
}

}
