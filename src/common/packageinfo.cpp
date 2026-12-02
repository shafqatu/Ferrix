#include "packageinfo.h"

#include "debversion.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QMap>
#include <QMutex>
#include <QProcess>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QSysInfo>

#include <cstring>
#include <map>
#include <mutex>
#include <set>

namespace ferrix
{
namespace
{
QString tr(const char *s) { return QCoreApplication::translate("ferrix::PackageInfo", s); }

constexpr qint64 kMaxDesktopBytes = 256 * 1024;
constexpr qint64 kMaxIconBytes = 2 * 1024 * 1024;
constexpr qint64 kMaxCollected = 48 * 1024 * 1024;
constexpr int kReadLimitMs = 120000;

struct Ran
{
    int status = -1;
    QByteArray out;
};

Ran run(const QString &program, const QStringList &args, int timeoutMs = 20000)
{
    Ran r;
    QProcess p;
    p.setProcessChannelMode(QProcess::SeparateChannels);
    p.start(program, args);
    if (!p.waitForStarted(5000)) return r;
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(1000);
        return r;
    }
    r.status = p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1;
    r.out = p.readAllStandardOutput();
    return r;
}

// ---- cache ---------------------------------------------------------------------------
QMutex s_lock;
QHash<QString, PackageInfo> s_memory;

QString cacheRoot()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/ferrix/packages");
}

QString cacheKey(const QFileInfo &fi)
{
    const QString id = fi.absoluteFilePath() + u'\n' + QString::number(fi.lastModified().toMSecsSinceEpoch()) + u'\n'
                     + QString::number(fi.size());
    return QString::fromLatin1(QCryptographicHash::hash(id.toUtf8(), QCryptographicHash::Sha256).toHex());
}

PackageInfo fromDisk(const QString &key)
{
    QFile f(cacheRoot() + u'/' + key + QStringLiteral("/info.json"));
    if (!f.open(QIODevice::ReadOnly) || f.size() > 512 * 1024) return {};
    PackageInfo info = PackageInfo::fromJson(QJsonDocument::fromJson(f.readAll()).object());
    if (!info.iconPath.isEmpty()) {
        // Stored as a name inside the entry's folder
        const QString icon = cacheRoot() + u'/' + key + u'/' + QFileInfo(info.iconPath).fileName();
        info.iconPath = QFileInfo::exists(icon) ? icon : QString();
    }
    return info;
}

// Once per run: entries not written for 90 days go
void pruneOldEntries()
{
    static std::once_flag once;
    std::call_once(once, [] {
        const QDateTime cutoff = QDateTime::currentDateTime().addDays(-90);
        for (const QFileInfo &d : QDir(cacheRoot()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
            if (d.lastModified() < cutoff) QDir(d.absoluteFilePath()).removeRecursively();
    });
}

void toDisk(const QString &key, PackageInfo &info, const QByteArray &icon, const QString &iconExt)
{
    const QString dir = cacheRoot() + u'/' + key;
    if (!QDir().mkpath(dir)) return;
    QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    if (!icon.isEmpty()) {
        QSaveFile f(dir + QStringLiteral("/icon.") + iconExt);
        if (f.open(QIODevice::WriteOnly) && f.write(icon) == icon.size() && f.commit()) info.iconPath = f.fileName();
    }
    QSaveFile f(dir + QStringLiteral("/info.json"));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(info.toJson()).toJson(QJsonDocument::Compact));
        f.commit();
    }
    pruneOldEntries();
}

// ---- reading a Debian package -------------------------------------------------------
// The stream of a child process, read in order without holding all of it
class PipeReader
{
  public:
    explicit PipeReader(QProcess &p) : m_p(p) { m_timer.start(); }

    QByteArray read(qint64 n)
    {
        while (m_buf.size() - m_pos < n)
            if (!more()) return {};
        const QByteArray out = m_buf.mid(m_pos, n);
        m_pos += n;
        compact();
        return out;
    }
    bool skip(qint64 n)
    {
        while (n > 0) {
            const qint64 avail = m_buf.size() - m_pos;
            if (avail == 0) {
                m_buf.clear();
                m_pos = 0;
                if (!more()) return false;
                continue;
            }
            const qint64 take = qMin(avail, n);
            m_pos += take;
            n -= take;
        }
        compact();
        return true;
    }

  private:
    bool more()
    {
        if (m_timer.hasExpired(kReadLimitMs)) return false;
        if (m_p.bytesAvailable() == 0 && !m_p.waitForReadyRead(15000) && m_p.bytesAvailable() == 0) return false;
        m_buf.append(m_p.readAll());
        return true;
    }
    void compact()
    {
        if (m_pos > 1024 * 1024) {
            m_buf.remove(0, m_pos);
            m_pos = 0;
        }
    }
    QProcess &m_p;
    QByteArray m_buf;
    qint64 m_pos = 0;
    QElapsedTimer m_timer;
};

qint64 tarNumber(const char *p, int len)
{
    if (static_cast<unsigned char>(p[0]) & 0x80) {   // base-256, for big files
        qint64 v = 0;
        for (int i = 1; i < len; ++i) v = (v << 8) | static_cast<unsigned char>(p[i]);
        return v;
    }
    qint64 v = 0;
    int i = 0;
    while (i < len && (p[i] == ' ' || p[i] == 0)) ++i;
    for (; i < len && p[i] >= '0' && p[i] <= '7'; ++i) v = v * 8 + (p[i] - '0');
    return v;
}

QString tarString(const char *p, int len)
{
    return QString::fromUtf8(p, qstrnlen(p, len));
}

QString normalized(QString name)
{
    while (name.startsWith(QStringLiteral("./"))) name.remove(0, 2);
    while (name.startsWith(u'/')) name.remove(0, 1);
    return name;
}

// "[Desktop Entry]" keys of a desktop file
QHash<QString, QString> desktopEntry(const QByteArray &bytes)
{
    QHash<QString, QString> kv;
    bool inside = false;
    for (const QByteArray &raw : bytes.split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.startsWith(u'[')) { inside = line == QStringLiteral("[Desktop Entry]"); continue; }
        if (!inside || line.isEmpty() || line.startsWith(u'#')) continue;
        const int eq = line.indexOf(u'=');
        if (eq > 0) kv.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
    }
    return kv;
}

QString localized(const QHash<QString, QString> &kv, const QString &key)
{
    const QString lang = QLocale::system().name();          // en_US
    const QString shortLang = lang.section(u'_', 0, 0);     // en
    for (const QString &k : {key + u'[' + lang + u']', key + u'[' + shortLang + u']', key})
        if (kv.contains(k) && !kv.value(k).isEmpty()) return kv.value(k);
    return {};
}

bool isDesktopPath(const QString &name)
{
    return name.startsWith(QStringLiteral("usr/share/applications/")) && name.endsWith(QStringLiteral(".desktop"));
}

bool isIconCandidate(const QString &name)
{
    const bool image = name.endsWith(QStringLiteral(".png")) || name.endsWith(QStringLiteral(".svg"));
    if (!image) return false;
    if (name.startsWith(QStringLiteral("usr/share/pixmaps/"))) return name.count(u'/') == 3;
    if (!name.startsWith(QStringLiteral("usr/share/icons/hicolor/"))) return false;
    static const QStringList sizes{QStringLiteral("scalable"), QStringLiteral("256x256"), QStringLiteral("128x128"),
                                   QStringLiteral("96x96"), QStringLiteral("64x64"), QStringLiteral("48x48")};
    const QStringList parts = name.split(u'/');   // usr share icons hicolor SIZE apps FILE
    return parts.size() == 7 && sizes.contains(parts.at(4)) && parts.at(5) == QStringLiteral("apps");
}

// The icon files to look for, best first
QStringList iconPaths(QString icon)
{
    if (icon.isEmpty()) return {};
    if (icon.startsWith(u'/')) return {normalized(icon)};
    for (const char *ext : {".png", ".svg", ".xpm"})
        if (icon.endsWith(QLatin1String(ext))) icon.chop(4);
    if (icon.contains(u'/')) return {};
    QStringList out;
    out << QStringLiteral("usr/share/icons/hicolor/scalable/apps/%1.svg").arg(icon);
    for (const char *size : {"256x256", "128x128", "96x96", "64x64", "48x48"}) {
        out << QStringLiteral("usr/share/icons/hicolor/%1/apps/%2.png").arg(QLatin1String(size), icon);
        out << QStringLiteral("usr/share/icons/hicolor/%1/apps/%2.svg").arg(QLatin1String(size), icon);
    }
    out << QStringLiteral("usr/share/pixmaps/%1.png").arg(icon) << QStringLiteral("usr/share/pixmaps/%1.svg").arg(icon);
    return out;
}

QMap<QString, QString> controlFields(const QByteArray &out)
{
    QMap<QString, QString> fields;
    QString last;
    for (const QByteArray &raw : out.split('\n')) {
        const QString line = QString::fromUtf8(raw);
        if (line.isEmpty()) continue;
        if (line.startsWith(u' ') || line.startsWith(u'\t')) {
            if (!last.isEmpty()) fields[last] += u' ' + line.trimmed();
            continue;
        }
        const int colon = line.indexOf(u':');
        if (colon <= 0) continue;
        last = line.left(colon).trimmed();
        fields.insert(last, line.mid(colon + 1).trimmed());
    }
    return fields;
}

void readDeb(PackageInfo &info, QByteArray &iconBytes, QString &iconExt)
{
    const Ran f = run(QStringLiteral("dpkg-deb"),
                      {QStringLiteral("-f"), info.path, QStringLiteral("Package"), QStringLiteral("Version"),
                       QStringLiteral("Architecture"), QStringLiteral("Installed-Size"), QStringLiteral("Depends"),
                       QStringLiteral("Pre-Depends"), QStringLiteral("Essential"), QStringLiteral("Protected"),
                       QStringLiteral("Conflicts"), QStringLiteral("Breaks"), QStringLiteral("Replaces"), QStringLiteral("Provides")});
    if (f.status != 0) return;
    const QMap<QString, QString> c = controlFields(f.out);
    info.package = c.value(QStringLiteral("Package"));
    if (info.package.isEmpty()) return;
    info.version = c.value(QStringLiteral("Version"));
    info.arch = c.value(QStringLiteral("Architecture"));
    info.installedBytes = c.value(QStringLiteral("Installed-Size")).toLongLong() * 1024;
    info.depends = c.value(QStringLiteral("Depends"));
    info.preDepends = c.value(QStringLiteral("Pre-Depends"));
    info.conflicts = c.value(QStringLiteral("Conflicts"));
    info.breaks = c.value(QStringLiteral("Breaks"));
    info.replaces = c.value(QStringLiteral("Replaces"));
    info.provides = c.value(QStringLiteral("Provides"));
    info.essential = c.value(QStringLiteral("Essential")) == QStringLiteral("yes");
    info.protectedPackage = c.value(QStringLiteral("Protected")) == QStringLiteral("yes");
    info.name = info.package;
    info.complete = true;

    // One pass through the files: app entries and the icons they may use.
    // Only regular files are read, into memory; nothing is written out but
    // the chosen icon.
    QProcess p;
    p.setProcessChannelMode(QProcess::SeparateChannels);
    p.setReadChannel(QProcess::StandardOutput);
    p.start(QStringLiteral("dpkg-deb"), {QStringLiteral("--fsys-tarfile"), info.path});
    if (!p.waitForStarted(5000)) return;
    PipeReader in(p);
    QMap<QString, QByteArray> desktops, icons;
    qint64 collected = 0;
    QString longName;
    QString wantedIcon;   // once an app entry names an absolute icon path
    while (true) {
        const QByteArray h = in.read(512);
        if (h.size() < 512) break;
        if (h.count('\0') == 512) break;   // the end
        const char *d = h.constData();
        const qint64 size = tarNumber(d + 124, 12);
        if (size < 0) break;
        const qint64 padded = (size + 511) & ~qint64(511);
        const char type = d[156];
        QString name = tarString(d, 100);
        if (memcmp(d + 257, "ustar\0", 6) == 0) {
            const QString prefix = tarString(d + 345, 155);
            if (!prefix.isEmpty()) name = prefix + u'/' + name;
        }
        if (type == 'L' || type == 'x') {   // GNU long name, or a pax header
            if (size > 64 * 1024) { if (!in.skip(padded)) break; continue; }
            const QByteArray data = in.read(padded).left(size);
            if (type == 'L') {
                longName = QString::fromUtf8(data.constData(), qstrnlen(data.constData(), data.size()));
            } else {
                int pos = 0;
                while (pos < data.size()) {
                    const int space = data.indexOf(' ', pos);
                    if (space < 0) break;
                    const int len = data.mid(pos, space - pos).toInt();
                    if (len <= 0) break;
                    const QByteArray record = data.mid(space + 1, len - (space - pos) - 2);
                    if (record.startsWith("path=")) longName = QString::fromUtf8(record.mid(5));
                    pos += len;
                }
            }
            continue;
        }
        if (!longName.isEmpty()) { name = longName; longName.clear(); }
        name = normalized(name);
        const bool regular = type == '0' || type == '\0' || type == '7';
        bool keep = false;
        if (regular && isDesktopPath(name) && size <= kMaxDesktopBytes && desktops.size() < 64) keep = true;
        if (regular && (isIconCandidate(name) || name == wantedIcon) && size <= kMaxIconBytes && collected + size <= kMaxCollected) keep = true;
        if (!keep) {
            if (!in.skip(padded)) break;
            continue;
        }
        const QByteArray data = in.read(padded).left(size);
        if (data.size() != size) break;
        if (isDesktopPath(name)) {
            desktops.insert(name, data);
            if (wantedIcon.isEmpty()) {
                const QString icon = desktopEntry(data).value(QStringLiteral("Icon"));
                if (icon.startsWith(u'/')) wantedIcon = normalized(icon);
            }
        } else {
            icons.insert(name, data);
            collected += size;
        }
    }
    p.kill();
    p.waitForFinished(2000);

    // The first app entry people would see
    for (auto it = desktops.cbegin(); it != desktops.cend(); ++it) {
        const QHash<QString, QString> kv = desktopEntry(it.value());
        if (kv.value(QStringLiteral("Type"), QStringLiteral("Application")) != QStringLiteral("Application")) continue;
        if (kv.value(QStringLiteral("NoDisplay")) == QStringLiteral("true") || kv.value(QStringLiteral("Hidden")) == QStringLiteral("true")) continue;
        const QString name = localized(kv, QStringLiteral("Name"));
        if (name.isEmpty()) continue;
        info.name = name;
        info.hasApp = true;
        QString id = it.key().mid(QStringLiteral("usr/share/applications/").size());
        id.chop(8);   // ".desktop"
        info.appId = id.replace(u'/', u'-');
        for (const QString &candidate : iconPaths(kv.value(QStringLiteral("Icon")))) {
            if (!icons.contains(candidate)) continue;
            iconBytes = icons.value(candidate);
            iconExt = candidate.endsWith(QStringLiteral(".svg")) ? QStringLiteral("svg") : QStringLiteral("png");
            break;
        }
        break;
    }
}

void readOther(PackageInfo &info)
{
    const QFileInfo fi(info.path);
    QString version;
    info.name = guessAppName(fi.fileName(), &version);
    info.version = version;
    if (info.kind == QStringLiteral("flatpak")) {
        // A reference file says its app's title
        QFile f(info.path);
        if (fi.size() < 64 * 1024 && f.open(QIODevice::ReadOnly)) {
            const QByteArray text = f.readAll();
            if (text.contains("[Flatpak Ref]")) {
                for (const QByteArray &raw : text.split('\n')) {
                    const QString line = QString::fromUtf8(raw).trimmed();
                    if (line.startsWith(QStringLiteral("Title="))) info.name = line.mid(6).trimmed();
                }
            }
        }
    }
    info.appId = QStringLiteral("ferrix-app-") + appIdPart(info.name);
    info.complete = info.kind == QStringLiteral("appimage");
    info.hasApp = info.kind == QStringLiteral("appimage");
}

// ---- checks ----------------------------------------------------------------------------
QSet<QString> basePackages()
{
    QSet<QString> out;
    QString path = qEnvironmentVariable("FERRIX_BASE_PACKAGES");   // for tests
    if (path.isEmpty()) path = QStringLiteral("/usr/share/ferrix/base-packages");
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return out;
    for (const QString &line : QString::fromUtf8(f.readAll()).split(u'\n'))
        if (!line.trimmed().isEmpty()) out << line.trimmed().section(u':', 0, 0);
    return out;
}

struct Installed
{
    std::map<std::string, std::string> version;                                   // package -> version
    std::map<std::string, std::vector<std::pair<std::string, std::string>>> provided; // name -> (package, version)
};

Installed installedPackages()
{
    Installed out;
    const Ran r = run(QStringLiteral("dpkg-query"),
                      {QStringLiteral("-W"), QStringLiteral("-f"), QStringLiteral("${db:Status-Abbrev}\t${Package}\t${Version}\t${Provides}\n")});
    for (const QByteArray &raw : r.out.split('\n')) {
        const QList<QByteArray> f = raw.split('\t');
        if (f.size() < 4 || !f.at(0).startsWith("ii")) continue;
        const std::string name = f.at(1).toStdString(), version = f.at(2).toStdString();
        out.version[name] = version;
        out.provided[name].push_back({name, version});
        for (const auto &clause : deb::parseRelations(f.at(3).toStdString()))
            for (const deb::Relation &rel : clause) out.provided[rel.name].push_back({name, rel.version});
    }
    return out;
}

bool met(const deb::Relation &rel, const Installed &sys)
{
    const auto it = sys.provided.find(rel.name);
    if (it == sys.provided.end()) return false;
    for (const auto &[pkg, version] : it->second) {
        if (rel.op.empty()) return true;
        if (!version.empty() && deb::satisfies(version, rel.op, rel.version)) return true;
    }
    return false;
}

QString hostArch()
{
    static const QString arch = [] {
        const Ran r = run(QStringLiteral("dpkg"), {QStringLiteral("--print-architecture")});
        return QString::fromUtf8(r.out).trimmed();
    }();
    return arch;
}

QStringList foreignArches()
{
    const Ran r = run(QStringLiteral("dpkg"), {QStringLiteral("--print-foreign-architectures")});
    return QString::fromUtf8(r.out).split(u'\n', Qt::SkipEmptyParts);
}

QString computerKind(const QString &arch)
{
    if (arch == QStringLiteral("amd64") || arch == QStringLiteral("x86_64")) return tr("Intel and AMD computers");
    if (arch == QStringLiteral("arm64") || arch == QStringLiteral("aarch64")) return tr("ARM computers");
    if (arch == QStringLiteral("i386")) return tr("older 32-bit PCs");
    if (arch == QStringLiteral("armhf") || arch == QStringLiteral("arm")) return tr("32-bit ARM boards");
    return tr("another kind of computer");
}

// The CPU an ELF program is built for, in dpkg's words
QString elfArch(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray h = f.read(20);
    if (h.size() < 20) return {};
    const bool little = h.at(5) == 1;
    const quint16 machine = little ? quint16(quint8(h.at(18)) | (quint8(h.at(19)) << 8)) : quint16((quint8(h.at(18)) << 8) | quint8(h.at(19)));
    switch (machine) {
    case 0x3E: return QStringLiteral("amd64");
    case 0xB7: return QStringLiteral("arm64");
    case 0x03: return QStringLiteral("i386");
    case 0x28: return QStringLiteral("armhf");
    default: return QStringLiteral("unknown");
    }
}

QString hostElfArch()
{
    const QString cpu = QSysInfo::currentCpuArchitecture();
    if (cpu == QStringLiteral("x86_64")) return QStringLiteral("amd64");
    if (cpu == QStringLiteral("arm64")) return QStringLiteral("arm64");
    if (cpu == QStringLiteral("i386")) return QStringLiteral("i386");
    if (cpu == QStringLiteral("arm")) return QStringLiteral("armhf");
    return cpu;
}

void checkDeb(PackageInfo &info)
{
    info.forEveryone = true;
    if (!info.complete) {
        info.reason = tr("This software package is damaged, so it can’t be installed.");
        return;
    }
    const QString name = info.name;
    const QString host = hostArch();
    if (info.arch != QStringLiteral("all") && !host.isEmpty() && info.arch != host && !foreignArches().contains(info.arch)) {
        info.reason = tr("%1 is made for %2, so it can’t run on this computer.").arg(name, computerKind(info.arch));
        info.details = tr("made for %1; this computer is %2").arg(info.arch, host);
        return;
    }
    const QSet<QString> base = basePackages();
    if (base.isEmpty()) {
        info.reason = tr("Ferrix’s list of its own software is missing, so nothing can be installed for everyone.");
        return;
    }
    if (base.contains(info.package)) {
        info.reason = tr("%1 is part of Ferrix already, so a package can’t replace it.").arg(name);
        return;
    }
    if (info.essential || info.protectedPackage) {
        info.reason = tr("%1 would change Ferrix itself, so it can’t be installed.").arg(name);
        return;
    }
    const Installed sys = installedPackages();
    QStringList touched;
    for (const QString &field : {info.conflicts, info.breaks, info.replaces})
        for (const auto &clause : deb::parseRelations(field.toStdString()))
            for (const deb::Relation &rel : clause) {
                const QString n = QString::fromStdString(rel.name);
                if (base.contains(n) && sys.version.count(rel.name)) touched << n;
            }
    touched.removeDuplicates();
    if (!touched.isEmpty()) {
        info.reason = tr("%1 would replace part of Ferrix, so it can’t be installed.").arg(name);
        info.details = tr("it replaces %1").arg(touched.join(QStringLiteral(", ")));
        return;
    }
    for (const QString &field : {info.preDepends, info.depends})
        for (const auto &clause : deb::parseRelations(field.toStdString())) {
            bool ok = false;
            for (const deb::Relation &rel : clause) ok = ok || met(rel, sys);
            if (ok) continue;
            QStringList alts;
            for (const deb::Relation &rel : clause) alts << QString::fromStdString(rel.text());
            info.missingDeps << alts.join(QStringLiteral(" or "));
        }
    if (!info.missingDeps.isEmpty()) {
        info.reason = tr("%1 needs other software that Ferrix can’t fetch yet, so it can’t be installed.").arg(name);
        info.details = tr("needs %1").arg(info.missingDeps.join(QStringLiteral(", ")));
        return;
    }
    const auto installed = sys.version.find(info.package.toStdString());
    if (installed != sys.version.end()) {
        info.installedVersion = QString::fromStdString(installed->second);
        const QString shown = info.installedVersion.section(u':', -1).section(u'-', 0, 0);
        const int c = deb::compareVersions(info.installedVersion.toStdString(),
                                           info.version.toStdString());
        if (c == 0) info.note = tr("This version is already installed; installing it again repairs it.");
        else if (c < 0) info.note = tr("%1 %2 is installed; this updates it.").arg(name, shown);
        else info.note = tr("A newer %1 (%2) is installed; this replaces it with an older one.").arg(name, shown);
    }
    info.canInstall = true;
}

void checkAppImage(PackageInfo &info)
{
    info.forMe = true;
    const QString made = elfArch(info.path), host = hostElfArch();
    if (made != host) {
        info.reason = tr("%1 is made for %2, so it can’t run on this computer.").arg(info.name, computerKind(made));
        info.details = tr("made for %1; this computer is %2").arg(made, host);
        return;
    }
    if (QFileInfo::exists(userAppsFolder() + u'/' + info.name + QStringLiteral(".AppImage")))
        info.note = tr("%1 is already in Applications; installing it again replaces it.").arg(info.name);
    info.canInstall = true;
}
}   // namespace

// ---- public ---------------------------------------------------------------------------
QString packageSizeText(qint64 bytes)
{
    const bool decimal = (bytes >= 1'000'000 && bytes < 10'000'000) || (bytes >= 1'000'000'000 && bytes < 10'000'000'000);
    return QLocale().formattedDataSize(bytes, decimal ? 1 : 0, QLocale::DataSizeSIFormat);
}

QString userAppsFolder() { return QDir::homePath() + QStringLiteral("/Applications"); }

QString userEntriesFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/applications");
}

QString appIdPart(const QString &name)
{
    QString id;
    for (const QChar c : name.toLower()) {
        if ((c >= u'a' && c <= u'z') || (c >= u'0' && c <= u'9')) id += c;
        else if (!id.endsWith(u'-') && !id.isEmpty()) id += u'-';
    }
    while (id.endsWith(u'-')) id.chop(1);
    return id.isEmpty() ? QStringLiteral("app") : id;
}

QVariantMap PackageInfo::toMap() const
{
    return {{QStringLiteral("path"), path}, {QStringLiteral("kind"), kind}, {QStringLiteral("name"), name},
            {QStringLiteral("version"), version.section(u':', -1).section(u'-', 0, 0)},
            {QStringLiteral("package"), package}, {QStringLiteral("appId"), appId},
            {QStringLiteral("icon"), iconPath.isEmpty() ? QString() : QStringLiteral("file://") + iconPath},
            {QStringLiteral("size"), sizeBytes}, {QStringLiteral("sizeText"), packageSizeText(sizeBytes)},
            {QStringLiteral("complete"), complete}, {QStringLiteral("hasApp"), hasApp},
            {QStringLiteral("canInstall"), canInstall}, {QStringLiteral("forMe"), forMe},
            {QStringLiteral("forEveryone"), forEveryone}, {QStringLiteral("reason"), reason},
            {QStringLiteral("details"), details}, {QStringLiteral("note"), note},
            {QStringLiteral("installedVersion"), installedVersion}, {QStringLiteral("missingDeps"), missingDeps}};
}

QJsonObject PackageInfo::toJson() const
{
    return {{QStringLiteral("path"), path}, {QStringLiteral("kind"), kind}, {QStringLiteral("name"), name},
            {QStringLiteral("version"), version}, {QStringLiteral("package"), package}, {QStringLiteral("arch"), arch},
            {QStringLiteral("appId"), appId}, {QStringLiteral("icon"), iconPath},
            {QStringLiteral("sizeBytes"), double(sizeBytes)}, {QStringLiteral("installedBytes"), double(installedBytes)},
            {QStringLiteral("complete"), complete}, {QStringLiteral("hasApp"), hasApp},
            {QStringLiteral("depends"), depends}, {QStringLiteral("preDepends"), preDepends},
            {QStringLiteral("conflicts"), conflicts}, {QStringLiteral("breaks"), breaks},
            {QStringLiteral("replaces"), replaces}, {QStringLiteral("provides"), provides},
            {QStringLiteral("essential"), essential}, {QStringLiteral("protected"), protectedPackage},
            {QStringLiteral("checked"), checked}, {QStringLiteral("canInstall"), canInstall},
            {QStringLiteral("forMe"), forMe}, {QStringLiteral("forEveryone"), forEveryone},
            {QStringLiteral("reason"), reason}, {QStringLiteral("details"), details}, {QStringLiteral("note"), note},
            {QStringLiteral("installedVersion"), installedVersion},
            {QStringLiteral("missingDeps"), QJsonArray::fromStringList(missingDeps)}, {QStringLiteral("sha256"), sha256}};
}

PackageInfo PackageInfo::fromJson(const QJsonObject &o)
{
    PackageInfo i;
    i.kind = o.value(QStringLiteral("kind")).toString();
    i.name = o.value(QStringLiteral("name")).toString();
    i.version = o.value(QStringLiteral("version")).toString();
    i.package = o.value(QStringLiteral("package")).toString();
    i.arch = o.value(QStringLiteral("arch")).toString();
    i.appId = o.value(QStringLiteral("appId")).toString();
    i.iconPath = o.value(QStringLiteral("icon")).toString();
    i.installedBytes = qint64(o.value(QStringLiteral("installedBytes")).toDouble());
    i.complete = o.value(QStringLiteral("complete")).toBool();
    i.hasApp = o.value(QStringLiteral("hasApp")).toBool();
    i.depends = o.value(QStringLiteral("depends")).toString();
    i.preDepends = o.value(QStringLiteral("preDepends")).toString();
    i.conflicts = o.value(QStringLiteral("conflicts")).toString();
    i.breaks = o.value(QStringLiteral("breaks")).toString();
    i.replaces = o.value(QStringLiteral("replaces")).toString();
    i.provides = o.value(QStringLiteral("provides")).toString();
    i.essential = o.value(QStringLiteral("essential")).toBool();
    i.protectedPackage = o.value(QStringLiteral("protected")).toBool();
    return i;
}

namespace
{
// From memory or ~/.cache; false when this file (as it is now) hasn't been read
bool lookUp(const QFileInfo &fi, const QString &key, PackageInfo &out)
{
    {
        QMutexLocker lock(&s_lock);
        if (s_memory.contains(key)) {
            out = s_memory.value(key);
            return true;
        }
    }
    PackageInfo disk = fromDisk(key);
    if (disk.kind.isEmpty()) return false;
    disk.path = fi.absoluteFilePath();
    disk.sizeBytes = fi.size();
    QMutexLocker lock(&s_lock);
    s_memory.insert(key, disk);
    out = disk;
    return true;
}
}   // namespace

PackageInfo cachedPackageInfo(const QString &path)
{
    const QFileInfo fi(path);
    PackageInfo info;
    if (lookUp(fi, cacheKey(fi), info)) return info;
    info.path = fi.absoluteFilePath();
    info.sizeBytes = fi.size();
    info.kind = packageKind(path);
    QString version;
    info.name = guessAppName(fi.fileName(), &version);
    info.version = version;
    return info;
}

PackageInfo readPackageInfo(const QString &path)
{
    const QFileInfo fi(path);
    const QString key = cacheKey(fi);
    PackageInfo info;
    if (lookUp(fi, key, info)) return info;

    info.path = fi.absoluteFilePath();
    info.sizeBytes = fi.size();
    info.kind = packageKind(path);
    QByteArray icon;
    QString iconExt;
    if (info.kind == QStringLiteral("deb")) {
        readDeb(info, icon, iconExt);
        if (!info.complete) {   // unreadable: fall back to the file's name
            QString version;
            info.name = guessAppName(fi.fileName(), &version);
            info.version = version;
        }
    } else if (!info.kind.isEmpty()) {
        readOther(info);
    } else {
        info.name = fi.completeBaseName();
        return info;
    }
    // Only finished reads are kept, so a package still downloading is read again later
    if (info.kind != QStringLiteral("deb") || info.complete) {
        toDisk(key, info, icon, iconExt);
        QMutexLocker lock(&s_lock);
        s_memory.insert(key, info);
    }
    return info;
}

PackageInfo checkPackage(const QString &path)
{
    PackageInfo info = readPackageInfo(path);
    info.checked = true;
    if (info.kind == QStringLiteral("deb")) {
        checkDeb(info);
    } else if (info.kind == QStringLiteral("appimage")) {
        checkAppImage(info);
    } else if (info.kind == QStringLiteral("flatpak") && !QStandardPaths::findExecutable(QStringLiteral("flatpak")).isEmpty()) {
        info.forMe = true;
        info.canInstall = true;
    } else if (!info.kind.isEmpty()) {
        info.reason = tr("Ferrix can’t install this kind of software package yet.");
    } else {
        info.reason = tr("This file isn’t a software package.");
    }
    if (info.kind == QStringLiteral("deb") && info.canInstall) {
        QFile f(path);
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (f.open(QIODevice::ReadOnly) && hash.addData(&f)) info.sha256 = QString::fromLatin1(hash.result().toHex());
    }
    return info;
}
}   // namespace ferrix
