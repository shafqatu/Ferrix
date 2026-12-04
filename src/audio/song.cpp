#include "song.h"

#include "artcache.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QLocale>

namespace Audio
{
QString Song::shownArtist() const
{
    if (!artist.isEmpty()) return artist;
    if (!albumArtist.isEmpty()) return albumArtist;
    return QCoreApplication::translate("Audio", "Unknown artist");
}

QString Song::albumOwner() const
{
    if (!albumArtist.isEmpty()) return albumArtist;
    if (!artist.isEmpty()) return artist;
    return QCoreApplication::translate("Audio", "Unknown artist");
}

QVariantMap Song::toMap() const
{
    return {{"path", path},
            {"songId", id},
            {"title", title},
            {"artist", shownArtist()},
            {"album", album},
            {"albumArtist", albumOwner()},
            {"year", year},
            {"track", track},
            {"tracks", tracks},
            {"disc", disc},
            {"discs", discs},
            {"length", length},
            {"lengthText", clockText(length)},
            {"artKey", art},
            {"artUrl", ArtCache::url(art, 128)},
            {"artUrlLarge", ArtCache::url(art, 512)},
            {"genre", genre},
            {"composer", composer},
            {"codec", codec},
            {"quality", qualityText(*this)},
            {"plays", plays},
            {"lastPlayed", lastPlayed},
            {"loved", loved},
            {"added", added},
            {"recording", recording},
            {"inLibrary", id > 0},
            {"albumId", albumId},
            {"artistId", artistId}};
}

Song Song::fromScan(const QJsonObject &line)
{
    Song s = fromPath(line.value("path").toString());
    if (!line.value("ok").toBool()) return s;
    s.known = true;
    const QJsonObject t = line.value("tags").toObject();
    if (!t.value("title").toString().isEmpty()) s.title = t.value("title").toString();
    s.artist = t.value("artist").toString();
    s.album = t.value("album").toString();
    s.albumArtist = t.value("albumArtist").toString();
    s.genre = t.value("genre").toString();
    s.composer = t.value("composer").toString();
    s.comment = t.value("comment").toString();
    s.lyrics = t.value("lyrics").toString();
    s.year = t.value("year").toInt();
    s.track = t.value("track").toInt();
    s.tracks = t.value("tracks").toInt();
    s.disc = t.value("disc").toInt();
    s.discs = t.value("discs").toInt();
    auto gain = [&t](const char *key) { return t.contains(key) ? t.value(key).toDouble() : NAN; };
    s.rgTrackGain = gain("rgTrackGain");
    s.rgTrackPeak = gain("rgTrackPeak");
    s.rgAlbumGain = gain("rgAlbumGain");
    s.rgAlbumPeak = gain("rgAlbumPeak");
    const QJsonObject a = line.value("audio").toObject();
    s.length = a.value("length").toDouble();
    s.bitrate = a.value("bitrate").toInt();
    s.rate = a.value("rate").toInt();
    s.channels = a.value("channels").toInt();
    s.bits = a.value("bits").toInt();
    s.codec = a.value("codec").toString();
    s.art = line.value("art").toObject().value("key").toString();
    return s;
}

Song Song::fromPath(const QString &path)
{
    Song s;
    s.path = path;
    s.title = QFileInfo(path).completeBaseName();
    s.codec = QFileInfo(path).suffix().toUpper();
    return s;
}

QString clockText(double seconds)
{
    if (seconds < 0 || !std::isfinite(seconds)) seconds = 0;
    const qint64 t = qint64(seconds);
    return t >= 3600 ? QStringLiteral("%1:%2:%3").arg(t / 3600).arg((t / 60) % 60, 2, 10, QLatin1Char('0')).arg(t % 60, 2, 10, QLatin1Char('0'))
                     : QStringLiteral("%1:%2").arg(t / 60).arg(t % 60, 2, 10, QLatin1Char('0'));
}

QString qualityText(const Song &s)
{
    QStringList parts;
    if (!s.codec.isEmpty()) parts << s.codec;
    static const QStringList lossy = {"MP3", "MP2", "AAC", "Vorbis", "Opus", "WMA", "WMA Pro", "Musepack", "Speex"};
    if (lossy.contains(s.codec)) {
        if (s.bitrate > 0) parts << QCoreApplication::translate("Audio", "%1 kbit/s").arg(s.bitrate);
    } else if (s.codec == QLatin1String("DSD")) {
        if (s.rate > 0) parts << QStringLiteral("DSD%1").arg(s.rate / 44100);
    } else {
        if (s.bits > 1) parts << QCoreApplication::translate("Audio", "%1-bit").arg(s.bits);
        if (s.rate > 0) parts << QCoreApplication::translate("Audio", "%1 kHz").arg(QLocale::c().toString(s.rate / 1000.0, 'g', 4));
    }
    return parts.join(QStringLiteral(" · "));
}
}
