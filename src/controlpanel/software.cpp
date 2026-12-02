#include "software.h"
#include "opener.h"
#include "sysfacts.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHash>
#include <QProcess>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QTextStream>
#include <QtConcurrent>

namespace
{
QHash<QString, QString> readEntry(const QString &file)
{
    QHash<QString, QString> kv;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text) || f.size() > 256 * 1024) return kv;
    bool inside = false;
    for (const QString &raw : QString::fromUtf8(f.readAll()).split('\n')) {
        const QString line = raw.trimmed();
        if (line.startsWith('[')) { inside = line == "[Desktop Entry]"; continue; }
        const int eq = line.indexOf('=');
        if (inside && eq > 0 && !line.startsWith('#')) kv.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
    }
    return kv;
}
QString localized(const QHash<QString, QString> &kv, const QString &key)
{
    const QString lang = QLocale::system().name(), shortLang = lang.section('_', 0, 0);
    for (const QString &k : {key + "[" + lang + "]", key + "[" + shortLang + "]", key})
        if (kv.contains(k)) return kv.value(k);
    return {};
}

struct Category { const char *id; const char *label; QStringList types; };
const QList<Category> &categories()
{
    static const QList<Category> list{
        {"web", QT_TRANSLATE_NOOP("Software", "Web pages and links"), {"x-scheme-handler/https", "x-scheme-handler/http", "text/html", "application/xhtml+xml"}},
        {"text", QT_TRANSLATE_NOOP("Software", "Text files"), {"text/plain"}},
        {"folders", QT_TRANSLATE_NOOP("Software", "Folders"), {"inode/directory"}},
        {"images", QT_TRANSLATE_NOOP("Software", "Images"), {"image/png", "image/jpeg", "image/gif", "image/webp", "image/svg+xml"}},
        {"pdf", QT_TRANSLATE_NOOP("Software", "PDF documents"), {"application/pdf"}},
        {"music", QT_TRANSLATE_NOOP("Software", "Music"), {"audio/mpeg", "audio/ogg", "audio/flac", "audio/x-wav"}},
        {"video", QT_TRANSLATE_NOOP("Software", "Videos"), {"video/mp4", "video/webm", "video/x-matroska"}},
        {"mail", QT_TRANSLATE_NOOP("Software", "Email links"), {"x-scheme-handler/mailto"}}};
    return list;
}
// An installed app's Icon= (for the page's pictures), or ""
QString iconOf(const QString &id)
{
    for (const QString &dir : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation))
        if (QFileInfo::exists(dir + "/" + id + ".desktop")) return readEntry(dir + "/" + id + ".desktop").value("Icon");
    return {};
}
QString userMimeapps() { return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/mimeapps.list"; }
QString userAutostart() { return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/autostart"; }

// Installed apps with their package and size (dpkg), on a worker thread
QVariantList collectApps()
{
    struct App { QString id, name, comment, path, icon; bool mine = false; qint64 fileSize = -1; };
    QList<App> apps;
    QSet<QString> seen;
    static const QSet<QString> hidden = [] {
        QSet<QString> ids;
        QFile f("/usr/share/ferrix/hidden-apps");
        if (f.open(QIODevice::ReadOnly | QIODevice::Text))
            for (const QString &l : QString::fromUtf8(f.readAll()).split('\n'))
                if (!l.trimmed().isEmpty() && !l.startsWith('#')) ids << l.trimmed();
        return ids;
    }();
    for (const QString &dir : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation)) {
        for (const QFileInfo &fi : QDir(dir).entryInfoList({"*.desktop"}, QDir::Files, QDir::Name)) {
            const QString id = fi.completeBaseName();
            if (seen.contains(id)) continue;
            seen.insert(id);
            const auto kv = readEntry(fi.filePath());
            if (kv.value("Type", "Application") != "Application" || kv.value("NoDisplay") == "true" || kv.value("Hidden") == "true") continue;
            if (hidden.contains(id)) continue;
            if (kv.contains("OnlyShowIn") && !kv.value("OnlyShowIn").split(';', Qt::SkipEmptyParts).contains("Ferrix")) continue;
            App a{id, localized(kv, "Name"), localized(kv, "Comment"), fi.filePath(), kv.value("Icon")};
            // A single-file app Ferrix's installer put in ~/Applications, just for you
            if (kv.value("X-Ferrix-Installed") == "appimage") {
                a.mine = true;
                const QFileInfo file(kv.value("X-Ferrix-File"));
                if (file.isFile()) a.fileSize = file.size();
            }
            apps << a;
        }
    }
    // Which package each came from, and how big the package is
    QHash<QString, QString> pkgOf;
    {
        QStringList paths;
        for (const App &a : apps) paths << a.path;
        QProcess p;
        p.start("dpkg-query", QStringList{"-S"} + paths);
        p.waitForFinished(8000);
        for (const QString &l : QString::fromUtf8(p.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts)) {
            const int sep = l.lastIndexOf(": ");
            if (sep > 0) pkgOf.insert(l.mid(sep + 2), l.left(sep).section(',', 0, 0).section(':', 0, 0));
        }
    }
    QHash<QString, qint64> sizeOf;
    {
        QProcess p;
        p.start("dpkg-query", {"-W", "-f", "${Package}\t${Installed-Size}\n"});
        p.waitForFinished(8000);
        for (const QString &l : QString::fromUtf8(p.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts))
            sizeOf.insert(l.section('\t', 0, 0), l.section('\t', 1).toLongLong() * 1024);
    }
    // Everything the Ferrix image came with stays (the uninstall helper refuses it too)
    QSet<QString> base;
    {
        QFile f("/usr/share/ferrix/base-packages");
        if (f.open(QIODevice::ReadOnly | QIODevice::Text))
            for (const QString &l : QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts)) base.insert(l.section(':', 0, 0).trimmed());
    }
    QVariantList out;
    for (const App &a : apps) {
        const QString pkg = pkgOf.value(a.path);
        const bool ferrixApp = a.id.startsWith("org.ferrix.") || (!pkg.isEmpty() && base.contains(pkg));
        // Where it came from, in plain words (whether it can be removed shows on
        // the right); never the package format
        QString kind = a.id.startsWith("org.ferrix.") ? QObject::tr("Ferrix app")
                     : ferrixApp ? QObject::tr("App")
                     : a.mine ? QObject::tr("App · just for you")
                     : (pkg.isEmpty() ? QObject::tr("Added by you") : QObject::tr("App · for everyone"));
        const qint64 bytes = a.fileSize >= 0 ? a.fileSize : sizeOf.value(pkg, -1);
        const QString size = bytes >= 0 ? ferrix::humanSize(bytes) : QString();
        out << QVariantMap{{"id", a.id}, {"name", a.name}, {"comment", a.comment}, {"kind", kind}, {"builtIn", ferrixApp},
                           {"size", size}, {"bytes", bytes}, {"icon", a.icon}};
    }
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        const QVariantMap x = a.toMap(), y = b.toMap();
        if (x.value("builtIn") != y.value("builtIn")) return x.value("builtIn").toBool();
        return x.value("name").toString().localeAwareCompare(y.value("name").toString()) < 0;
    });
    return out;
}
}

SoftwareCatalog::SoftwareCatalog(QObject *parent) : QObject(parent) { refresh(); }

void SoftwareCatalog::refresh()
{
    loadDefaults();
    loadStartup();
    auto *w = new QFutureWatcher<QVariantList>(this);
    connect(w, &QFutureWatcher<QVariantList>::finished, this, [this, w] {
        m_apps = w->result();
        m_ready = true;
        w->deleteLater();
        emit appsChanged();
    });
    w->setFuture(QtConcurrent::run(collectApps));
}

void SoftwareCatalog::loadDefaults()
{
    m_defaults.clear();
    for (const Category &c : categories()) {
        QSet<QString> ids;
        QStringList options;
        for (const QString &t : c.types)
            for (const QString &id : ferrix::appsForType(t))
                if (!ids.contains(id)) { ids.insert(id); options << id; }
        QVariantList opts;
        for (const QString &id : options) opts << QVariantMap{{"value", id}, {"label", ferrix::appName(id)}, {"icon", iconOf(id)}};
        const QString current = ferrix::defaultAppForTypes(c.types);
        m_defaults << QVariantMap{{"id", c.id}, {"label", QCoreApplication::translate("Software", c.label)},
                                  {"current", current}, {"currentIcon", current.isEmpty() ? QString() : iconOf(current)}, {"options", opts}};
    }
    emit defaultsChanged();
}

QString SoftwareCatalog::setDefault(const QString &categoryId, const QString &appId)
{
    const Category *cat = nullptr;
    for (const Category &c : categories()) if (categoryId == c.id) cat = &c;
    if (!cat || !ferrix::appsForType(cat->types.first()).contains(appId)) {
        bool any = false;
        if (cat) for (const QString &t : cat->types) any = any || ferrix::appsForType(t).contains(appId);
        if (!any) return tr("That app can't open these.");
    }
    // Rewrite [Default Applications] in ~/.config/mimeapps.list, keeping
    // everything else in the file as it was.
    QStringList lines;
    {
        QFile f(userMimeapps());
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) lines = QString::fromUtf8(f.readAll()).split('\n');
    }
    while (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
    int section = lines.indexOf("[Default Applications]");
    if (section < 0) { if (!lines.isEmpty()) lines << ""; lines << "[Default Applications]"; section = lines.size() - 1; }
    int end = section + 1;
    while (end < lines.size() && !lines.at(end).startsWith('[')) ++end;
    for (const QString &type : cat->types) {
        const QString line = type + "=" + appId + ".desktop;";
        bool replaced = false;
        for (int i = section + 1; i < end; ++i)
            if (lines.at(i).startsWith(type + "=")) { lines[i] = line; replaced = true; }
        if (!replaced) { lines.insert(end, line); ++end; }
    }
    QDir().mkpath(QFileInfo(userMimeapps()).path());
    QSaveFile f(userMimeapps());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return tr("Couldn't save the change.");
    f.write((lines.join('\n') + "\n").toUtf8());
    if (!f.commit()) return tr("Couldn't save the change.");
    loadDefaults();
    return {};
}

void SoftwareCatalog::loadStartup()
{
    m_startup.clear();
    QStringList dirs{userAutostart()};
    for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation))
        if (!dirs.contains(d + "/autostart")) dirs << d + "/autostart";
    QSet<QString> seen;
    for (int i = 0; i < dirs.size(); ++i) {
        for (const QFileInfo &fi : QDir(dirs.at(i)).entryInfoList({"*.desktop"}, QDir::Files, QDir::Name)) {
            if (seen.contains(fi.fileName())) continue;
            seen.insert(fi.fileName());
            if (fi.fileName() == "xdg-user-dirs.desktop") continue;   // part of the session
            const auto kv = readEntry(fi.filePath());
            if (kv.contains("OnlyShowIn") && !kv.value("OnlyShowIn").split(';', Qt::SkipEmptyParts).contains("Ferrix")) continue;
            if (kv.value("NotShowIn").split(';', Qt::SkipEmptyParts).contains("Ferrix")) continue;
            const bool system = QFileInfo::exists(dirs.value(1) + "/" + fi.fileName()) || i > 0;
            const bool on = kv.value("Hidden") != "true" && kv.value("X-GNOME-Autostart-enabled") != "false";
            QString name = localized(kv, "Name");
            if (name.isEmpty()) name = fi.completeBaseName();
            m_startup << QVariantMap{{"file", fi.fileName()}, {"name", name}, {"comment", localized(kv, "Comment")},
                                     {"on", on}, {"system", system}, {"icon", kv.value("Icon")}};
        }
    }
    emit startupChanged();
}

QString SoftwareCatalog::setStartup(const QString &file, bool on)
{
    if (file.contains('/') || !file.endsWith(".desktop")) return tr("That isn't a startup entry.");
    const QString mine = userAutostart() + "/" + file;
    QString source = mine;
    if (!QFileInfo::exists(mine)) {
        for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation))
            if (QFileInfo::exists(d + "/autostart/" + file)) { source = d + "/autostart/" + file; break; }
    }
    QStringList lines;
    {
        QFile f(source);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return tr("Couldn't read the startup entry.");
        lines = QString::fromUtf8(f.readAll()).split('\n');
    }
    // Hidden=true turns it off (a copy in your folder shadows the system's)
    int entry = lines.indexOf("[Desktop Entry]");
    if (entry < 0) return tr("Couldn't read the startup entry.");
    int end = entry + 1;
    while (end < lines.size() && !lines.at(end).startsWith('[')) ++end;
    for (int i = end - 1; i > entry; --i)
        if (lines.at(i).startsWith("Hidden=") || lines.at(i).startsWith("X-GNOME-Autostart-enabled=")) { lines.removeAt(i); --end; }
    if (!on) lines.insert(entry + 1, "Hidden=true");
    QDir().mkpath(userAutostart());
    QSaveFile f(mine);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return tr("Couldn't save the change.");
    f.write(lines.join('\n').toUtf8());
    if (!f.commit()) return tr("Couldn't save the change.");
    loadStartup();
    return {};
}

QVariantList SoftwareCatalog::startupCandidates() const
{
    QSet<QString> listed;
    for (const QVariant &v : m_startup) listed << v.toMap().value("file").toString();
    QVariantList out;
    for (const QVariant &v : m_apps) {
        const QVariantMap a = v.toMap();
        if (listed.contains(a.value("id").toString() + ".desktop")) continue;
        out << QVariantMap{{"value", a.value("id")}, {"label", a.value("name")}};
    }
    return out;
}

QString SoftwareCatalog::addStartup(const QString &appId)
{
    QString source;
    for (const QString &dir : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation))
        if (QFileInfo::exists(dir + "/" + appId + ".desktop")) { source = dir + "/" + appId + ".desktop"; break; }
    if (source.isEmpty() || appId.contains('/')) return tr("That app isn't installed.");
    QDir().mkpath(userAutostart());
    const QString target = userAutostart() + "/" + appId + ".desktop";
    QFile::remove(target);
    if (!QFile::copy(source, target)) return tr("Couldn't add it.");
    QFile::setPermissions(target, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther);
    loadStartup();
    return {};
}

QString SoftwareCatalog::removeStartup(const QString &file)
{
    if (file.contains('/') || !file.endsWith(".desktop")) return tr("That isn't a startup entry.");
    QFile::remove(userAutostart() + "/" + file);
    loadStartup();
    return {};
}
