#include "presets.h"

#include "basics.h"

#include <QDir>
#include <QStorageInfo>
#include <QVariantMap>

namespace Rec
{
const QList<Preset> &presets()
{
    // speechMBh / musicMBh: measured by the self-test on 3 Dec 2026 ("bytes an hour"): two
    // minutes of speech-like sound with pauses (mono, a hiss at −62 dBFS) and a minute of
    // music-like sound (stereo). For the lossless and the old formats, which follow the
    // source, the speech figure is one channel and the music figure two.
    static const QList<Preset> all = {
        {"voice", QObject::tr("Voice"), QObject::tr("Opus · mono · 24 kbit/s"), "opus", Preset::Opus, 1, 24000, true, false, 7.2, 11.6},
        {"smallest", QObject::tr("Smallest"), QObject::tr("Opus · mono · 12 kbit/s"), "opus", Preset::Opus, 1, 12000, true, false, 3.7, 5.7},
        {"music", QObject::tr("Music"), QObject::tr("Opus · stereo · 96 kbit/s"), "opus", Preset::Opus, 2, 96000, false, false, 32.8, 52.2},
        {"lossless", QObject::tr("Lossless"), QObject::tr("FLAC · no loss"), "flac", Preset::Flac, 0, 0, false, false, 173, 199},
        {"m4a-voice", QObject::tr("M4A"), QObject::tr("AAC · mono · 48 kbit/s"), "m4a", Preset::Aac, 1, 48000, true, true, 23.6, 23.3},
        {"m4a", QObject::tr("M4A"), QObject::tr("AAC · 64 kbit/s a channel"), "m4a", Preset::Aac, 0, 64000, false, true, 30.2, 64.3},
        {"wav", QObject::tr("WAV"), QObject::tr("PCM · uncompressed"), "wav", Preset::Pcm, 0, 0, false, true, 346, 691},
    };
    return all;
}

const Preset *presetById(const QString &id)
{
    for (const Preset &p : presets())
        if (p.id == id) return &p;
    return nullptr;
}

const Preset &defaultPreset()
{
    return presets().first();
}

const Preset &presetFor(const QString &quality, const QString &kind)
{
    auto by = [](const char *id) -> const Preset & { return *presetById(QString::fromLatin1(id)); };
    if (kind == QLatin1String("wav")) return by("wav");
    if (kind == QLatin1String("flac") || quality == QLatin1String("lossless")) return kind == QLatin1String("m4a") ? by("m4a") : by("lossless");
    if (kind == QLatin1String("m4a")) return quality == QLatin1String("music") ? by("m4a") : by("m4a-voice");
    if (const Preset *p = presetById(quality)) return *p;
    return defaultPreset();
}

const Preset &presetForStream(const QString &codec, int channels, qint64 bitrate)
{
    auto by = [](const char *id) -> const Preset & { return *presetById(QString::fromLatin1(id)); };
    if (codec == QLatin1String("flac")) return by("lossless");
    if (codec == QLatin1String("aac")) return channels == 1 && bitrate > 0 && bitrate < 56000 ? by("m4a-voice") : by("m4a");
    if (codec.startsWith(QLatin1String("pcm_"))) return by("wav");
    if (channels >= 2) return by("music");
    if (bitrate > 0 && bitrate < 16000) return by("smallest");
    return by("voice");
}

Presets::Presets(QObject *parent) : QObject(parent)
{
    refresh();
}

Presets *Presets::instance()
{
    static Presets *one = new Presets;
    return one;
}

Presets *Presets::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership);
    return instance();
}

void Presets::refresh()
{
    // The folder may not be there yet: ask about the nearest one that is
    QString dir = recordingsFolder();
    while (!dir.isEmpty() && !QDir(dir).exists()) {
        const QString up = QFileInfo(dir).absolutePath();
        if (up == dir) break;
        dir = up;
    }
    const qint64 free = QStorageInfo(dir).bytesAvailable();
    if (free != m_free) {
        m_free = free;
        emit changed();
    }
}

double Presets::mbPerHour(const QString &id, int channels) const
{
    const Preset *p = presetById(id);
    if (!p) return 0;
    // Lossless and the old formats follow the source: one channel costs about half of two
    if (p->channels == 0 && channels == 1) return p->speechMBh;
    if (p->channels == 0 && channels == 2) return p->musicMBh;
    return p->typicalMBh();
}

double Presets::hoursLeft(const QString &id, int channels) const
{
    const double mb = mbPerHour(id, channels);
    return mb > 0 ? double(m_free) / (mb * 1e6) : 0;
}

QString Presets::freeText() const
{
    return sizeText(m_free);
}

QString Presets::estimateText(const QString &id, int channels) const
{
    const double mb = mbPerHour(id, channels);
    const double hours = hoursLeft(id, channels);
    const QString rate = mb >= 100 ? tr("About %1 MB an hour").arg(qRound(mb / 10) * 10) : tr("About %1 MB an hour").arg(qRound(mb));
    QString left;
    if (hours >= 100) left = tr("%L1 hours left").arg(qRound(hours / 10) * 10);
    else if (hours >= 2) left = tr("%1 hours left").arg(qRound(hours));
    else left = tr("%1 minutes left").arg(qRound(hours * 60));
    return rate + QStringLiteral(" · ") + left;
}

QVariantList Presets::list() const
{
    QVariantList out;
    for (const Preset &p : presets()) {
        out << QVariantMap{{"id", p.id}, {"name", p.name}, {"detail", p.detail}, {"extension", p.extension},
                           {"lossless", p.lossless()}, {"oldDevices", p.oldDevices}, {"mbPerHour", p.typicalMBh()},
                           {"speechMBh", p.speechMBh}, {"musicMBh", p.musicMBh}, {"hoursLeft", hoursLeft(p.id)},
                           {"isDefault", p.id == defaultPreset().id}};
    }
    return out;
}
}
