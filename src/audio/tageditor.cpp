#include "tageditor.h"

#include "artcache.h"
#include "library.h"
#include "scanclient.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QUrl>

#include <taglib/fileref.h>
#include <taglib/flacfile.h>
#include <taglib/mpegfile.h>
#include <taglib/oggfile.h>
#include <taglib/tpropertymap.h>

#include <cmath>
#include <memory>

namespace Audio
{
namespace
{
TagLib::String t(const QString &s) { return TagLib::String(s.toUtf8().constData(), TagLib::String::UTF8); }
QString q(const TagLib::String &s) { return QString::fromUtf8(s.toCString(true)).trimmed(); }

QString value(const TagLib::PropertyMap &pm, const char *key)
{
    const auto it = pm.find(key);
    if (it == pm.end()) return {};
    QStringList parts;
    for (const TagLib::String &s : it->second)
        if (!q(s).isEmpty()) parts << q(s);
    return parts.join(QStringLiteral(", "));
}

int number(const QString &text, int *total = nullptr)
{
    if (total && text.contains(u'/')) *total = text.section(u'/', 1, 1).trimmed().toInt();
    return text.section(u'/', 0, 0).trimmed().toInt();
}

double decibels(const QString &text)
{
    QString s = text;
    s.remove(QStringLiteral("dB"), Qt::CaseInsensitive);
    bool ok = false;
    const double v = s.trimmed().toDouble(&ok);
    return ok ? v : NAN;
}

// Text fields and the tag keys they're kept under (the same for every format: TagLib's PropertyMap)
const QList<QPair<QString, const char *>> &textKeys()
{
    static const QList<QPair<QString, const char *>> k = {
        {"title", "TITLE"}, {"artist", "ARTIST"}, {"album", "ALBUM"}, {"albumArtist", "ALBUMARTIST"}, {"genre", "GENRE"},
        {"composer", "COMPOSER"}, {"comment", "COMMENT"}, {"lyrics", "LYRICS"}};
    return k;
}

QString shownValue(const QVariant &v)
{
    if (v.typeId() == QMetaType::Double) return std::isfinite(v.toDouble()) ? QString::number(v.toDouble(), 'f', 2) : QString();
    if (v.typeId() == QMetaType::Int || v.typeId() == QMetaType::LongLong) return v.toLongLong() > 0 ? v.toString() : QString();
    return v.toString();
}
}

TagEditor::TagEditor(QObject *parent) : QObject(parent) {}

TagEditor::~TagEditor() = default;

QStringList TagEditor::fieldNames() const
{
    return {QStringLiteral("title"), QStringLiteral("artist"), QStringLiteral("album"), QStringLiteral("albumArtist"), QStringLiteral("track"),
            QStringLiteral("tracks"), QStringLiteral("disc"), QStringLiteral("discs"), QStringLiteral("year"), QStringLiteral("genre"),
            QStringLiteral("composer"), QStringLiteral("comment"), QStringLiteral("lyrics")};
}

QVariantMap TagEditor::read(const QString &path)
{
    QVariantMap out;
    TagLib::FileRef f(QFile::encodeName(path).constData(), false);
    if (f.isNull() || !f.file() || !f.file()->isValid()) return out;
    const TagLib::PropertyMap pm = f.properties();
    for (const auto &[field, key] : textKeys()) out.insert(field, value(pm, key));
    if (out.value("lyrics").toString().isEmpty())
        for (const auto &[key, values] : pm)
            if (q(key).startsWith(QLatin1String("LYRICS:")) && !values.isEmpty()) { out.insert("lyrics", q(values.front())); break; }
    const QString date = value(pm, "DATE");
    out.insert("year", date.left(4).toInt());
    int tracks = 0, discs = 0;
    out.insert("track", number(value(pm, "TRACKNUMBER"), &tracks));
    if (tracks <= 0) tracks = number(value(pm, "TRACKTOTAL").isEmpty() ? value(pm, "TOTALTRACKS") : value(pm, "TRACKTOTAL"));
    out.insert("tracks", tracks);
    out.insert("disc", number(value(pm, "DISCNUMBER"), &discs));
    if (discs <= 0) discs = number(value(pm, "DISCTOTAL").isEmpty() ? value(pm, "TOTALDISCS") : value(pm, "DISCTOTAL"));
    out.insert("discs", discs);
    out.insert("rgTrackGain", decibels(value(pm, "REPLAYGAIN_TRACK_GAIN")));
    out.insert("rgTrackPeak", decibels(value(pm, "REPLAYGAIN_TRACK_PEAK")));
    out.insert("rgAlbumGain", decibels(value(pm, "REPLAYGAIN_ALBUM_GAIN")));
    out.insert("rgAlbumPeak", decibels(value(pm, "REPLAYGAIN_ALBUM_PEAK")));
    out.insert("pictures", int(f.complexProperties("PICTURE").size()));
    return out;
}

bool TagEditor::write(const QString &path, const QVariantMap &changes, const QByteArray *art, QString *error)
{
    auto fail = [error, &path](const QString &why) {
        if (error) *error = QStringLiteral("%1: %2").arg(QFileInfo(path).fileName(), why);
        return false;
    };
    if (!QFileInfo(path).isWritable()) return fail(tr("it can't be changed (read only)"));
    TagLib::FileRef f(QFile::encodeName(path).constData(), false);
    if (f.isNull() || !f.file() || !f.file()->isValid()) return fail(tr("its tags can't be written"));
    TagLib::PropertyMap pm = f.properties();
    auto put = [&pm](const char *key, const QString &v) {
        if (v.trimmed().isEmpty()) pm.erase(key);
        else pm.replace(key, TagLib::StringList(t(v.trimmed())));
    };
    for (const auto &[field, key] : textKeys())
        if (changes.contains(field)) put(key, changes.value(field).toString());
    if (changes.contains("lyrics")) {
        // The words under another description go too
        TagLib::StringList other;
        for (const auto &[key, values] : pm)
            if (q(key).startsWith(QLatin1String("LYRICS:"))) other.append(key);
        for (const TagLib::String &k : other) pm.erase(k);
    }
    if (changes.contains("year")) {
        const int y = changes.value("year").toInt();
        put("DATE", y > 0 ? QString::number(y) : QString());
    }
    // Vorbis comments (FLAC, Ogg) keep the totals apart; other tags as "3/12"
    const bool xiph = dynamic_cast<TagLib::FLAC::File *>(f.file()) || dynamic_cast<TagLib::Ogg::File *>(f.file());
    auto numbers = [&](const char *key, const char *totalKey, const QString &field, const QString &totalField) {
        if (!changes.contains(field) && !changes.contains(totalField)) return;
        int total = 0;
        const int n = changes.contains(field) ? changes.value(field).toInt() : number(value(pm, key), &total);
        if (total <= 0) total = number(value(pm, totalKey));
        if (changes.contains(totalField)) total = changes.value(totalField).toInt();
        pm.erase(totalKey);
        pm.erase(QByteArray(totalKey) == "TRACKTOTAL" ? "TOTALTRACKS" : "TOTALDISCS");
        if (n <= 0) {
            pm.erase(key);
            return;
        }
        if (xiph) {
            put(key, QString::number(n));
            if (total > 0) put(totalKey, QString::number(total));
        } else {
            put(key, total > 0 ? QStringLiteral("%1/%2").arg(n).arg(total) : QString::number(n));
        }
    };
    numbers("TRACKNUMBER", "TRACKTOTAL", QStringLiteral("track"), QStringLiteral("tracks"));
    numbers("DISCNUMBER", "DISCTOTAL", QStringLiteral("disc"), QStringLiteral("discs"));
    const struct { const char *field, *key; bool peak; } gains[] = {{"rgTrackGain", "REPLAYGAIN_TRACK_GAIN", false},
                                                                    {"rgTrackPeak", "REPLAYGAIN_TRACK_PEAK", true},
                                                                    {"rgAlbumGain", "REPLAYGAIN_ALBUM_GAIN", false},
                                                                    {"rgAlbumPeak", "REPLAYGAIN_ALBUM_PEAK", true}};
    for (const auto &g : gains) {
        if (!changes.contains(g.field)) continue;
        const double v = changes.value(g.field).toDouble();
        if (!changes.value(g.field).isValid() || !std::isfinite(v)) pm.erase(g.key);
        else put(g.key, g.peak ? QString::number(v, 'f', 6) : QStringLiteral("%1 dB").arg(v, 0, 'f', 2));
    }
    f.setProperties(pm);
    if (art) {
        if (art->isEmpty()) {
            f.setComplexProperties("PICTURE", {});
        } else {
            TagLib::VariantMap pic;
            pic.insert("data", TagLib::ByteVector(art->constData(), unsigned(art->size())));
            pic.insert("mimeType", TagLib::String(art->startsWith("\x89PNG") ? "image/png" : "image/jpeg"));
            pic.insert("pictureType", TagLib::String("Front Cover"));
            pic.insert("description", TagLib::String(""));
            f.setComplexProperties("PICTURE", {pic});
        }
    }
    bool ok;
    if (auto *mp3 = dynamic_cast<TagLib::MPEG::File *>(f.file())) {
        // ID3v2.4 (and the old ID3v1 kept up to date only if the file had one)
        const int tags = TagLib::MPEG::File::ID3v2 | (mp3->hasID3v1Tag() ? TagLib::MPEG::File::ID3v1 : 0);
        ok = mp3->save(tags, TagLib::File::StripNone, TagLib::ID3v2::v4, TagLib::File::DoNotDuplicate);
    } else {
        ok = f.save();
    }
    return ok ? true : fail(tr("it couldn't be saved"));
}

void TagEditor::setPaths(const QStringList &paths)
{
    if (paths == m_paths) return;
    m_paths = paths;
    emit pathsChanged();
    reset();
}

void TagEditor::load()
{
    m_read.clear();
    m_songChanges.clear();
    for (const QString &p : std::as_const(m_paths)) {
        QVariantMap f = read(p);
        // A file TagLib can't read (or one that isn't there, for screenshots): what the library knows
        if (f.isEmpty())
            if (Library *lib = Library::current(); lib && lib->contains(p)) {
                const Song s = lib->song(p);
                f = {{"title", s.title}, {"artist", s.artist}, {"album", s.album}, {"albumArtist", s.albumArtist}, {"genre", s.genre},
                     {"composer", s.composer}, {"comment", s.comment}, {"lyrics", s.lyrics}, {"year", s.year}, {"track", s.track},
                     {"tracks", s.tracks}, {"disc", s.disc}, {"discs", s.discs}, {"rgTrackGain", s.rgTrackGain},
                     {"rgTrackPeak", s.rgTrackPeak}, {"rgAlbumGain", s.rgAlbumGain}, {"rgAlbumPeak", s.rgAlbumPeak},
                     {"pictures", s.art.isEmpty() ? 0 : 1}};
            }
        m_read << f;
        m_songChanges << QVariantMap();
    }
}

bool TagEditor::dirty() const
{
    if (!m_changes.isEmpty() || m_artChange != ArtKeep) return true;
    for (const QVariantMap &c : m_songChanges)
        if (!c.isEmpty()) return true;
    return false;
}

QVariantList TagEditor::songs() const
{
    QVariantList out;
    for (int i = 0; i < m_paths.size(); ++i) {
        QVariantMap f = m_read.value(i);
        const QVariantMap own = m_songChanges.value(i);
        for (auto it = m_changes.cbegin(); it != m_changes.cend(); ++it) f.insert(it.key(), it.value());
        for (auto it = own.cbegin(); it != own.cend(); ++it) f.insert(it.key(), it.value());
        out << QVariantMap{{"path", m_paths[i]}, {"title", f.value("title")}, {"artist", f.value("artist")}, {"track", f.value("track")},
                           {"disc", f.value("disc")}, {"lyrics", f.value("lyrics")}, {"changed", !own.isEmpty()}};
    }
    return out;
}

void TagEditor::setForSong(int index, const QString &field, const QVariant &value)
{
    if (index < 0 || index >= m_songChanges.size() || !fieldNames().contains(field)) return;
    QVariant v = value;
    if (field == QLatin1String("year") || field == QLatin1String("track") || field == QLatin1String("tracks") || field == QLatin1String("disc")
        || field == QLatin1String("discs"))
        v = value.toString().trimmed().toInt();
    m_songChanges[index].insert(field, v);
    emit fieldsChanged();
}

void TagEditor::numberTracks()
{
    for (int i = 0; i < m_songChanges.size(); ++i) {
        m_songChanges[i].insert("track", i + 1);
        m_songChanges[i].insert("tracks", int(m_songChanges.size()));
    }
    emit fieldsChanged();
}

void TagEditor::reset()
{
    m_changes.clear();
    m_artChange = ArtKeep;
    m_newArt.clear();
    m_newArtKey.clear();
    m_loudnessSummary.clear();
    load();
    setError({});
    emit fieldsChanged();
}

QVariantMap TagEditor::fields() const
{
    QVariantMap out;
    for (const QString &name : fieldNames()) {
        QString shown;
        bool mixed = false;
        for (int i = 0; i < m_read.size(); ++i) {
            const QString v = shownValue(m_read[i].value(name));
            if (i == 0) shown = v;
            else if (v != shown) mixed = true;
        }
        const bool changed = m_changes.contains(name);
        if (changed) shown = shownValue(m_changes.value(name));
        out.insert(name, QVariantMap{{"value", mixed && !changed ? QString() : shown}, {"mixed", mixed && !changed}, {"changed", changed}});
    }
    return out;
}

QVariantMap TagEditor::loudness() const
{
    QVariantMap out;
    for (const char *key : {"rgTrackGain", "rgAlbumGain"}) {
        QString shown;
        bool mixed = false;
        for (int i = 0; i < m_read.size(); ++i) {
            const double v = m_read[i].value(key).toDouble();
            const QString s = std::isfinite(v) ? QStringLiteral("%1 dB").arg(v, 0, 'f', 1) : QString();
            if (i == 0) shown = s;
            else if (s != shown) mixed = true;
        }
        out.insert(QLatin1String(key) == QLatin1String("rgTrackGain") ? QStringLiteral("track") : QStringLiteral("album"),
                   mixed ? QStringLiteral("mixed") : shown);
    }
    return out;
}

QVariantMap TagEditor::art() const
{
    if (m_artChange == ArtSet) return {{"url", ArtCache::url(m_newArtKey, 512)}, {"mixed", false}, {"present", true}, {"changed", true}, {"removed", false}};
    if (m_artChange == ArtRemove) return {{"url", QString()}, {"mixed", false}, {"present", false}, {"changed", true}, {"removed", true}};
    // The songs' covers as the library knows them (the app never decodes a picture from a file)
    QString key;
    bool mixed = false, present = false;
    Library *lib = Library::current();
    for (int i = 0; i < m_paths.size(); ++i) {
        const QString k = lib ? lib->song(m_paths[i]).art : QString();
        if (i > 0 && k != key) mixed = true;
        if (i == 0) key = k;
        if (m_read.value(i).value("pictures").toInt() > 0) present = true;
    }
    return {{"url", mixed ? QString() : ArtCache::url(key, 512)}, {"mixed", mixed}, {"present", present}, {"changed", false}, {"removed", false}};
}

void TagEditor::set(const QString &field, const QVariant &value)
{
    if (!fieldNames().contains(field)) return;
    QVariant v = value;
    if (field == QLatin1String("year") || field == QLatin1String("track") || field == QLatin1String("tracks") || field == QLatin1String("disc")
        || field == QLatin1String("discs"))
        v = value.toString().trimmed().toInt();
    m_changes.insert(field, v);
    emit fieldsChanged();
}

bool TagEditor::setArtFile(const QString &path)
{
    const QString local = path.startsWith(QLatin1String("file:")) ? QUrl(path).toLocalFile() : path;
    QFile f(local);
    if (f.size() > (40 << 20) || !f.open(QIODevice::ReadOnly)) return false;
    QByteArray bytes = f.readAll();
    // A picture the person chose: decoded here, kept as JPEG or PNG, 1600 px at most
    QBuffer buf(&bytes);
    buf.open(QIODevice::ReadOnly);
    QImageReader r(&buf);
    QImage img = r.read();
    if (img.isNull()) return false;
    const bool kept = (bytes.startsWith("\xFF\xD8\xFF") || bytes.startsWith("\x89PNG")) && img.width() <= 1600 && img.height() <= 1600;
    if (!kept) {
        if (img.width() > 1600 || img.height() > 1600) img = img.scaled(1600, 1600, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        QByteArray jpeg;
        QBuffer out(&jpeg);
        out.open(QIODevice::WriteOnly);
        QImage flat(img.size(), QImage::Format_RGB32);
        flat.fill(Qt::white);
        {
            QImage src = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            for (int y = 0; y < flat.height(); ++y) {
                const QRgb *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
                QRgb *d = reinterpret_cast<QRgb *>(flat.scanLine(y));
                for (int x = 0; x < flat.width(); ++x) d[x] = qRgb(qRed(s[x]) + 255 - qAlpha(s[x]), qGreen(s[x]) + 255 - qAlpha(s[x]), qBlue(s[x]) + 255 - qAlpha(s[x]));
            }
        }
        if (!flat.save(&out, "JPEG", 90)) return false;
        bytes = jpeg;
    }
    m_newArt = bytes;
    m_newArtKey = ArtCache::storeImage(img, bytes);
    m_artChange = ArtSet;
    emit fieldsChanged();
    return true;
}

void TagEditor::removeArt()
{
    m_artChange = ArtRemove;
    m_newArt.clear();
    m_newArtKey.clear();
    emit fieldsChanged();
}

bool TagEditor::save()
{
    if (!dirty() || m_paths.isEmpty()) return true;
    QStringList errors;
    const QByteArray *art = m_artChange == ArtKeep ? nullptr : &m_newArt;
    for (int i = 0; i < m_paths.size(); ++i) {
        QVariantMap changes = m_changes;
        const QVariantMap own = m_songChanges.value(i);
        for (auto it = own.cbegin(); it != own.cend(); ++it) changes.insert(it.key(), it.value());
        if (changes.isEmpty() && !art) continue;
        QString why;
        if (!write(m_paths[i], changes, art, &why)) errors << why;
    }
    if (Library *lib = Library::current()) lib->rescanFiles(m_paths);
    emit saved(m_paths);
    m_changes.clear();
    m_artChange = ArtKeep;
    load();
    emit fieldsChanged();
    setError(errors.isEmpty() ? QString() : errors.join(u'\n'));
    return errors.isEmpty();
}

void TagEditor::evenLoudness()
{
    if (m_busy || m_paths.isEmpty()) return;
    // Album by album: each album's gain is measured over all its songs; a song on no album is its own
    QHash<QString, QStringList> albums;
    QStringList order;
    QStringList roots;
    for (int i = 0; i < m_paths.size(); ++i) {
        const QVariantMap f = m_read.value(i);
        const QString owner = f.value("albumArtist").toString().isEmpty() ? f.value("artist").toString() : f.value("albumArtist").toString();
        const QString key = f.value("album").toString().isEmpty() ? m_paths[i] : owner + QChar(0x1f) + f.value("album").toString();
        if (!albums.contains(key)) order << key;
        albums[key] << m_paths[i];
        const QString dir = QFileInfo(m_paths[i]).absolutePath();
        if (!roots.contains(dir)) roots << dir;
    }
    QList<QStringList> groups;
    for (const QString &k : order) groups << albums.value(k);
    if (!m_scanner) m_scanner = new ScanClient(ScanClient::Loudness, this);
    m_scanner->disconnect(this);
    auto track = std::make_shared<QHash<QString, QPair<double, double>>>();
    auto album = std::make_shared<QHash<QString, QPair<double, double>>>();
    auto failed = std::make_shared<QStringList>();
    connect(m_scanner, &ScanClient::result, this, [this, track, album, failed](const QJsonObject &line) {
        if (line.value("album").toBool()) {
            if (line.value("ok").toBool())
                for (const QJsonValue &p : line.value("paths").toArray())
                    album->insert(p.toString(), {line.value("gain").toDouble(), line.value("peak").toDouble()});
            return;
        }
        if (line.value("ok").toBool()) track->insert(line.value("path").toString(), {line.value("gain").toDouble(), line.value("peak").toDouble()});
        else if (!failed->contains(line.value("path").toString())) *failed << line.value("path").toString();
        m_done = int(track->size() + failed->size());
        emit busyChanged();
    });
    connect(m_scanner, &ScanClient::finished, this, [this, track, album, failed] {
        QStringList written, errors;
        for (const QString &p : std::as_const(m_paths)) {
            if (!track->contains(p)) continue;
            const auto [gain, peak] = track->value(p);
            QVariantMap rg{{"rgTrackGain", gain}, {"rgTrackPeak", peak}};
            if (album->contains(p)) {
                rg.insert("rgAlbumGain", album->value(p).first);
                rg.insert("rgAlbumPeak", album->value(p).second);
            }
            QString why;
            if (write(p, rg, nullptr, &why)) written << p;
            else errors << why;
        }
        if (Library *lib = Library::current()) lib->rescanFiles(written);
        // "album −6.2 dB, songs −4.9 to −7.8 dB"
        double lo = INFINITY, hi = -INFINITY;
        for (const auto &v : std::as_const(*track)) {
            lo = std::min(lo, v.first);
            hi = std::max(hi, v.first);
        }
        QStringList albumGains;
        for (const auto &v : std::as_const(*album)) {
            const QString g = QStringLiteral("%1 dB").arg(v.first, 0, 'f', 1).replace(u'-', QChar(0x2212));
            if (!albumGains.contains(g)) albumGains << g;
        }
        auto db = [](double v) { return QString::number(v, 'f', 1).replace(u'-', QChar(0x2212)); };
        QStringList parts;
        if (albumGains.size() == 1) parts << tr("album %1").arg(albumGains.first());
        if (track->size() == 1) parts << tr("song %1 dB").arg(db(lo));
        else if (track->size() > 1) parts << tr("songs %1 to %2 dB").arg(db(hi), db(lo));
        m_loudnessSummary = parts.join(QStringLiteral(", "));
        load();
        emit fieldsChanged();
        setBusy(false);
        QString message;
        if (!failed->isEmpty()) message = (failed->size() == 1 ? tr("1 song couldn't be measured.") : tr("%1 songs couldn't be measured.").arg(failed->size()));
        if (!errors.isEmpty()) message += (message.isEmpty() ? QString() : QStringLiteral("\n")) + errors.join(u'\n');
        setError(message);
        emit loudnessDone(errors.isEmpty() && !written.isEmpty(), message);
    });
    m_done = 0;
    setBusy(true);
    m_scanner->start(roots, groups);
}

void TagEditor::setError(const QString &text)
{
    if (m_error == text) return;
    m_error = text;
    emit errorChanged();
}

void TagEditor::setBusy(bool on)
{
    m_busy = on;
    emit busyChanged();
}
}
