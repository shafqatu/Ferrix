#include "appstream.h"

#include <climits>

// GLib names a struct field "signals", which Qt defines as a keyword
#pragma push_macro("signals")
#undef signals
#include <gio/gio.h>
#pragma pop_macro("signals")

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QUrl>
#include <QXmlStreamReader>

namespace store
{
namespace
{
QByteArray gunzip(const QByteArray &in)
{
    GZlibDecompressor *dec = g_zlib_decompressor_new(G_ZLIB_COMPRESSOR_FORMAT_GZIP);
    GInputStream *raw = g_memory_input_stream_new_from_data(in.constData(), in.size(), nullptr);
    GInputStream *conv = g_converter_input_stream_new(raw, G_CONVERTER(dec));
    QByteArray out;
    char buf[65536];
    for (;;) {
        const gssize n = g_input_stream_read(conv, buf, sizeof buf, nullptr, nullptr);
        if (n <= 0) break;
        out.append(buf, int(n));
    }
    g_object_unref(conv);
    g_object_unref(raw);
    g_object_unref(dec);
    return out;
}

bool untranslated(const QXmlStreamReader &x)
{
    const auto lang = x.attributes().value(QLatin1String("xml:lang"));
    return lang.isEmpty() || lang == QLatin1String("C") || lang == QLatin1String("en") || lang == QLatin1String("en_US");
}

// <description>: paragraphs and list items as plain lines
QStringList readDescription(QXmlStreamReader &x)
{
    QStringList out;
    QString cur;
    int depth = 1;
    while (depth > 0 && !x.atEnd()) {
        x.readNext();
        if (x.isStartElement()) {
            ++depth;
            if (x.name() == QLatin1String("p") || x.name() == QLatin1String("li")) cur.clear();
        } else if (x.isEndElement()) {
            --depth;
            if (x.name() == QLatin1String("p")) { if (!cur.trimmed().isEmpty()) out << cur.simplified(); cur.clear(); }
            else if (x.name() == QLatin1String("li")) { if (!cur.trimmed().isEmpty()) out << QStringLiteral("• ") + cur.simplified(); cur.clear(); }
        } else if (x.isCharacters()) {
            cur += x.text();
        }
    }
    return out;
}

bool proprietaryLicense(const QString &l)
{
    return l.isEmpty() || l.contains(QLatin1String("LicenseRef-proprietary"), Qt::CaseInsensitive);
}
}   // namespace

QString appstreamFile(const QString &remote, const QString &arch, const QString &root)
{
    const QString dir = QStringLiteral("%1/appstream/%2/%3/active/").arg(root, remote, arch);
    for (const char *name : {"appstream.xml", "appstream.xml.gz"})
        if (QFileInfo::exists(dir + QLatin1String(name))) return dir + QLatin1String(name);
    return {};
}

QString sectionFor(const QStringList &cats)
{
    auto has = [&](std::initializer_list<const char *> list) {
        for (const char *c : list)
            if (cats.contains(QLatin1String(c))) return true;
        return false;
    };
    if (has({"Game", "ActionGame", "AdventureGame", "ArcadeGame", "BoardGame", "BlocksGame", "CardGame", "LogicGame", "RolePlaying", "Shooter",
             "Simulation", "SportsGame", "StrategyGame", "Emulator"}))
        return QStringLiteral("play");
    if (has({"Chat", "InstantMessaging", "IRCClient", "VideoConference", "Telephony", "Email", "ContactManagement"})) return QStringLiteral("talk");
    if (has({"Development", "IDE", "Debugger", "GUIDesigner", "Profiling", "RevisionControl", "Translation", "WebDevelopment", "Building"}))
        return QStringLiteral("develop");
    if (has({"Graphics", "2DGraphics", "3DGraphics", "VectorGraphics", "RasterGraphics", "Photography", "Publishing", "Art", "ArtificialIntelligence"}))
        return QStringLiteral("create");
    if (has({"AudioVideo", "Audio", "Video", "Music", "Player", "Recorder", "Midi", "Mixer", "Sequencer", "Tuner", "TV", "AudioVideoEditing"}))
        return QStringLiteral("media");
    if (has({"Education", "Science", "Languages", "Math", "Astronomy", "Biology", "Chemistry", "Geography", "Geology", "History", "Literature",
             "Physics", "Dictionary", "Spirituality"}))
        return QStringLiteral("learn");
    if (has({"Office", "Finance", "ProjectManagement", "WordProcessor", "Spreadsheet", "Presentation", "Calendar", "Viewer", "Database", "Chart"}))
        return QStringLiteral("work");
    return QStringLiteral("tools");
}

QList<App> readAppstream(const QString &file, const QString &remote)
{
    QList<App> apps;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return apps;
    QByteArray data = f.readAll();
    if (file.endsWith(QLatin1String(".gz"))) data = gunzip(data);
    const QString iconRoot = QFileInfo(file).absolutePath() + QStringLiteral("/icons/");
    QSet<QString> seen;

    QXmlStreamReader x(data);
    while (!x.atEnd()) {
        x.readNext();
        if (!x.isStartElement() || x.name() != QLatin1String("component")) continue;
        const QString type = x.attributes().value(QLatin1String("type")).toString();
        const bool wanted = type == QLatin1String("desktop-application") || type == QLatin1String("desktop") || type == QLatin1String("console-application");
        if (!wanted) { x.skipCurrentElement(); continue; }
        App a;
        a.remote = remote;
        QString icon64, icon128;
        while (!(x.isEndElement() && x.name() == QLatin1String("component")) && !x.atEnd()) {
            x.readNext();
            if (!x.isStartElement()) continue;
            const auto n = x.name();
            if (n == QLatin1String("id")) {
                a.id = x.readElementText().trimmed();
                if (a.id.endsWith(QLatin1String(".desktop"))) a.id.chop(8);
            } else if (n == QLatin1String("name") && untranslated(x)) {
                a.name = x.readElementText().simplified();
            } else if (n == QLatin1String("summary") && untranslated(x)) {
                a.summary = x.readElementText().simplified();
            } else if (n == QLatin1String("developer_name") && untranslated(x)) {
                a.developer = x.readElementText().simplified();
            } else if (n == QLatin1String("developer")) {
                // AppStream 1.0: <developer id=…><name>…</name></developer>
                while (!(x.isEndElement() && x.name() == QLatin1String("developer")) && !x.atEnd()) {
                    x.readNext();
                    if (x.isStartElement() && x.name() == QLatin1String("name") && untranslated(x) && a.developer.isEmpty())
                        a.developer = x.readElementText().simplified();
                }
            } else if (n == QLatin1String("project_license")) {
                a.license = x.readElementText().trimmed();
            } else if (n == QLatin1String("description") && untranslated(x)) {
                const QStringList p = readDescription(x);
                if (a.paragraphs.isEmpty()) a.paragraphs = p;
            } else if (n == QLatin1String("category")) {
                a.categories << x.readElementText().trimmed();
            } else if (n == QLatin1String("keyword") && untranslated(x)) {
                a.keywords << x.readElementText().trimmed();
            } else if (n == QLatin1String("icon")) {
                const QString t = x.attributes().value(QLatin1String("type")).toString();
                const QString h = x.attributes().value(QLatin1String("height")).toString();
                const QString v = x.readElementText().trimmed();
                if (t == QLatin1String("cached")) {
                    if (h == QLatin1String("128")) icon128 = iconRoot + QStringLiteral("128x128/") + v;
                    else if (h == QLatin1String("64")) icon64 = iconRoot + QStringLiteral("64x64/") + v;
                }
            } else if (n == QLatin1String("screenshot")) {
                // Pictures only from Flathub's own servers (10 Dec 2026): a few
                // apps' full-size pictures point at their developers' sites
                // (17 of 31,474 images), which would be asked when the picture
                // is opened; Flathub keeps its own copies, so its biggest is used
                // instead, and a picture with no copy there isn't shown.
                auto onFlathub = [](const QString &u) {
                    const QString h = QUrl(u).host();
                    return h == QLatin1String("flathub.org") || h.endsWith(QLatin1String(".flathub.org"));
                };
                QString big, small, copy;
                int smallW = 0, copyW = 0;
                while (!(x.isEndElement() && x.name() == QLatin1String("screenshot")) && !x.atEnd()) {
                    x.readNext();
                    if (!x.isStartElement() || x.name() != QLatin1String("image")) continue;
                    const QString t = x.attributes().value(QLatin1String("type")).toString();
                    const int w = x.attributes().value(QLatin1String("width")).toInt();
                    const QString url = x.readElementText().trimmed();
                    if (!url.startsWith(QLatin1String("https://"))) continue;
                    if (onFlathub(url) && (t == QLatin1String("source") ? INT_MAX : w) > copyW) {
                        copy = url;
                        copyW = t == QLatin1String("source") ? INT_MAX : w;
                    }
                    if (t == QLatin1String("source")) big = url;
                    else if (w >= 600 && (smallW == 0 || w < smallW)) { small = url; smallW = w; }
                    else if (w > 0 && w < 600 && small.isEmpty()) { small = url; smallW = w; }
                }
                if (!big.isEmpty() && !onFlathub(big)) big = copy;
                if (!small.isEmpty() && !onFlathub(small)) small = copy;
                if (!big.isEmpty() || !small.isEmpty()) {
                    a.shots << (big.isEmpty() ? small : big);
                    a.thumbs << (small.isEmpty() ? big : small);
                }
            } else if (n == QLatin1String("release")) {
                Release r;
                r.version = x.attributes().value(QLatin1String("version")).toString();
                r.when = x.attributes().value(QLatin1String("timestamp")).toLongLong();
                if (r.when == 0) {
                    const QString d = x.attributes().value(QLatin1String("date")).toString();
                    const QDateTime t = QDateTime::fromString(d.left(10), Qt::ISODate);
                    if (t.isValid()) r.when = t.toSecsSinceEpoch();
                }
                while (!(x.isEndElement() && x.name() == QLatin1String("release")) && !x.atEnd()) {
                    x.readNext();
                    if (x.isStartElement() && x.name() == QLatin1String("description") && untranslated(x)) {
                        const QStringList p = readDescription(x);
                        if (r.text.isEmpty()) r.text = p.mid(0, 3).join(QLatin1Char(' '));
                    }
                }
                if (!r.version.isEmpty()) a.releases << r;
            } else if (n == QLatin1String("url")) {
                if (x.attributes().value(QLatin1String("type")) == QLatin1String("homepage")) a.homepage = x.readElementText().trimmed();
                else x.skipCurrentElement();
            } else if (n == QLatin1String("bundle")) {
                if (x.attributes().value(QLatin1String("type")) == QLatin1String("flatpak")) {
                    a.runtime = x.attributes().value(QLatin1String("runtime")).toString();
                    a.ref = x.readElementText().trimmed();
                } else {
                    x.skipCurrentElement();
                }
            } else if (n == QLatin1String("value")) {
                const QString key = x.attributes().value(QLatin1String("key")).toString();
                const QString v = x.readElementText().trimmed();
                if (key == QLatin1String("flathub::verification::verified")) a.verified = v == QLatin1String("true");
            }
        }
        if (a.id.isEmpty() || a.name.isEmpty() || seen.contains(a.id)) continue;
        if (!a.ref.startsWith(QLatin1String("app/"))) continue;
        seen.insert(a.id);
        a.icon = QFileInfo::exists(icon128) ? icon128 : (QFileInfo::exists(icon64) ? icon64 : QString());
        a.proprietary = proprietaryLicense(a.license);
        a.section = sectionFor(a.categories);
        std::sort(a.releases.begin(), a.releases.end(), [](const Release &l, const Release &r) { return l.when > r.when; });
        while (a.releases.size() > 6) a.releases.removeLast();
        apps << a;
    }
    return apps;
}
}
