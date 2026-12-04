#include "storematch.h"

#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QSysInfo>
#include <QUrl>
#include <QXmlStreamReader>

#include <functional>

#include <zlib.h>

namespace storematch
{
namespace
{
QString flatpakArch()
{
    const QString cpu = QSysInfo::currentCpuArchitecture();
    if (cpu == QStringLiteral("arm64")) return QStringLiteral("aarch64");
    return cpu;   // x86_64
}

QString dataFolder() { return QStringLiteral("/var/lib/flatpak/appstream/flathub/%1/active").arg(flatpakArch()); }

// "Orbit Browser" and "orbit-browser" are the same name
QString plain(const QString &s)
{
    QString out;
    for (const QChar c : s.toLower())
        if (c.isLetterOrNumber()) out += c;
    return out;
}

// www.orbit.example.com -> example.com (good enough for "the same site")
QString site(const QString &url)
{
    const QStringList parts = QUrl(url.trimmed()).host().toLower().split(u'.', Qt::SkipEmptyParts);
    if (parts.size() < 2) return {};
    // Two-part public suffixes like co.uk keep three labels
    const bool shortSecond = parts.size() >= 3 && parts.at(parts.size() - 2).size() <= 3 && parts.last().size() == 2;
    return parts.mid(parts.size() - (shortSecond ? 3 : 2)).join(u'.');
}

struct Component
{
    QString id, name, developer, summary, homepage, icon;
    QStringList launchables;
};

// Reads the gzip'd (or plain) XML a chunk at a time and hands each desktop app to `take`; stops when it returns true
void readComponents(const QString &path, const std::function<bool(const Component &)> &take)
{
    gzFile gz = gzopen(QFile::encodeName(path).constData(), "rb");
    if (!gz) return;
    QXmlStreamReader xml;
    char buf[1 << 16];
    Component c;
    bool inComponent = false, wanted = false, inDeveloper = false;
    int depth = 0;
    bool done = false, eof = false;
    while (!done) {
        if (!eof) {
            const int n = gzread(gz, buf, sizeof buf);
            if (n <= 0) eof = true;
            else xml.addData(QByteArray(buf, n));
        }
        while (!xml.atEnd() && !done) {
            const auto token = xml.readNext();
            if (token == QXmlStreamReader::Invalid) {
                if (xml.error() == QXmlStreamReader::PrematureEndOfDocumentError && !eof) break;   // more data
                done = true;
                break;
            }
            if (token == QXmlStreamReader::StartElement) {
                const auto name = xml.name();
                if (name == QLatin1String("component")) {
                    const QString type = xml.attributes().value(QLatin1String("type")).toString();
                    inComponent = true;
                    wanted = type == QLatin1String("desktop-application") || type == QLatin1String("desktop");
                    depth = 0;
                    c = Component();
                    continue;
                }
                if (!inComponent) continue;
                ++depth;
                const bool translated = xml.attributes().hasAttribute(QLatin1String("xml:lang"));
                if (name == QLatin1String("developer")) { inDeveloper = true; continue; }
                if (!wanted) continue;
                if (name == QLatin1String("id") && depth == 1) c.id = xml.readElementText().trimmed(), --depth;
                else if (name == QLatin1String("name") && inDeveloper && !translated && c.developer.isEmpty()) c.developer = xml.readElementText().trimmed(), --depth;
                else if (name == QLatin1String("name") && depth == 1 && !translated) c.name = xml.readElementText().trimmed(), --depth;
                else if (name == QLatin1String("developer_name") && !translated && c.developer.isEmpty()) c.developer = xml.readElementText().trimmed(), --depth;
                else if (name == QLatin1String("summary") && depth == 1 && !translated) c.summary = xml.readElementText().trimmed(), --depth;
                else if (name == QLatin1String("url") && xml.attributes().value(QLatin1String("type")) == QLatin1String("homepage")) c.homepage = xml.readElementText().trimmed(), --depth;
                else if (name == QLatin1String("launchable")) c.launchables << xml.readElementText().trimmed(), --depth;
                else if (name == QLatin1String("icon") && xml.attributes().value(QLatin1String("type")) == QLatin1String("cached")) {
                    const QString height = xml.attributes().value(QLatin1String("height")).toString();
                    const QString file = xml.readElementText().trimmed();
                    --depth;
                    if (c.icon.isEmpty() || height == QLatin1String("128")) c.icon = QStringLiteral("%1x%1/%2").arg(height.isEmpty() ? QStringLiteral("64") : height, file);
                }
            } else if (token == QXmlStreamReader::EndElement) {
                const auto name = xml.name();
                if (name == QLatin1String("component")) {
                    if (inComponent && wanted && !c.id.isEmpty() && take(c)) done = true;
                    inComponent = false;
                    continue;
                }
                if (name == QLatin1String("developer")) inDeveloper = false;
                if (inComponent) --depth;
            }
        }
        if (eof && (xml.atEnd() || xml.hasError())) break;
    }
    gzclose(gz);
}
}   // namespace

QVariantMap find(const ferrix::PackageInfo &info)
{
    QString path = qEnvironmentVariable("FERRIX_STORE_APPSTREAM");
    // Flatpak 1.16 keeps it plain (appstream.xml), sometimes also gzip'd; gzread reads both
    if (path.isEmpty()) path = dataFolder() + QStringLiteral("/appstream.xml");
    if (!QFileInfo(path).isFile()) path = dataFolder() + QStringLiteral("/appstream.xml.gz");
    if (!QFileInfo(path).isFile()) return {};

    QSet<QString> ids;
    for (QString id : info.metainfoIds + info.desktopIds) {
        if (id.endsWith(QStringLiteral(".desktop"))) id.chop(8);
        if (!id.isEmpty()) ids << id.toLower();
    }
    const QString name = plain(info.name);
    const QString home = site(info.homepage);
    Component byId, byName;
    int nameMatches = 0;
    readComponents(path, [&](const Component &c) {
        QString cid = c.id.toLower();
        if (cid.endsWith(QStringLiteral(".desktop"))) cid.chop(8);
        bool idMatch = ids.contains(cid);
        for (QString l : c.launchables) {
            if (l.endsWith(QStringLiteral(".desktop"))) l.chop(8);
            idMatch = idMatch || ids.contains(l.toLower());
        }
        if (idMatch) { byId = c; return true; }
        if (!name.isEmpty() && name.size() >= 3 && plain(c.name) == name && !home.isEmpty() && site(c.homepage) == home) {
            ++nameMatches;
            byName = c;
        }
        return false;
    });
    const Component &c = !byId.id.isEmpty() ? byId : (nameMatches == 1 ? byName : Component());
    if (c.id.isEmpty()) return {};
    QString icon;
    if (!c.icon.isEmpty()) {
        const QString file = QFileInfo(path).absolutePath() + QStringLiteral("/icons/") + c.icon;
        if (QFileInfo(file).isFile()) icon = QStringLiteral("file://") + file;
    }
    return {{QStringLiteral("id"), c.id}, {QStringLiteral("name"), c.name}, {QStringLiteral("developer"), c.developer},
            {QStringLiteral("summary"), c.summary}, {QStringLiteral("icon"), icon},
            {QStringLiteral("how"), !byId.id.isEmpty() ? QStringLiteral("id") : QStringLiteral("name")}};
}
}   // namespace storematch
