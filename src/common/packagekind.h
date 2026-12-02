#pragma once
// Is this file a software package, and of which kind? Read from the file's
// first bytes (never by running it), so a renamed file is still known. Header
// only: the opener (src/common/opener.cpp) uses it in every Ferrix program,
// and PackageInfo (packageinfo.h) builds on it.
//
// Kinds (for Ferrix's own code; people only ever see "Software package"):
//   "deb"       a Debian package
//   "appimage"  a single-file app (AppImage type 2)
//   "rpm"       an RPM package
//   "flatpak"   a Flatpak bundle or a Flatpak reference file
//   "other"     a package Ferrix can't read (an old type-1 AppImage)
//   ""          not a software package
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

namespace ferrix
{
inline QString packageKind(const QString &path)
{
    const QFileInfo info(path);
    if (!info.isFile() || info.size() < 16) return {};
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray head = f.read(512);
    // An ar archive whose first member is "debian-binary"
    if (head.startsWith("!<arch>\n") && head.mid(8, 6) == "debian") return QStringLiteral("deb");
    if (head.startsWith("\xed\xab\xee\xdb")) return QStringLiteral("rpm");
    if (head.startsWith(QByteArray("flatpak\0\1\0\x89\xe5", 12)) || head.startsWith(QByteArray("xdg-app\0\1\0\x89\xe5", 12)))
        return QStringLiteral("flatpak");
    if (head.left(256).contains("[Flatpak Ref]")) return QStringLiteral("flatpak");
    // ELF with "AI" and the type at byte 8
    if (head.startsWith("\x7f" "ELF") && head.mid(8, 2) == "AI") {
        if (head.at(10) == 2) return QStringLiteral("appimage");
        if (head.at(10) == 1) return QStringLiteral("other");
    }
    return {};
}

/**
 * An app's name from a package's file name, when nothing better is known:
 * "Weather-3.0-x86_64.AppImage" -> "Weather", "tunes_2.4_amd64.deb" ->
 * "Tunes", "sketch-pad-1.9-1.fc40.aarch64.rpm" -> "Sketch Pad". The version,
 * if one shows, goes to @version.
 */
inline QString guessAppName(const QString &fileName, QString *version = nullptr)
{
    QString base = fileName;
    const bool debian = fileName.endsWith(QLatin1String(".deb"), Qt::CaseInsensitive)
                     || fileName.endsWith(QLatin1String(".udeb"), Qt::CaseInsensitive);
    static const QRegularExpression ext(QStringLiteral("\\.(deb|udeb|rpm|appimage|flatpak|flatpakref|xdgapp)$"),
                                        QRegularExpression::CaseInsensitiveOption);
    base.remove(ext);
    // Debian names: package_version_arch
    const QStringList debParts = base.split(u'_');
    if (debian && debParts.size() == 3) {
        if (version) *version = debParts.at(1).section(u':', -1).section(u'-', 0, 0);
        base = debParts.at(0);
    }
    static const QRegularExpression arch(
        QStringLiteral("(^|[-_. ])(x86[-_]64|amd64|aarch64|arm64|armhf|armv7l|i[3-6]86|x64|noarch|universal)(?=$|[-_. ])"),
        QRegularExpression::CaseInsensitiveOption);
    base.replace(arch, QStringLiteral("\\1"));
    QStringList words;
    static const QRegularExpression versionLike(QStringLiteral("^v?\\d"), QRegularExpression::CaseInsensitiveOption);
    for (const QString &token : base.split(QRegularExpression(QStringLiteral("[-_ ]+")), Qt::SkipEmptyParts)) {
        if (versionLike.match(token).hasMatch()) {
            if (version && version->isEmpty()) {
                QString v = token.startsWith(u'v', Qt::CaseInsensitive) ? token.mid(1) : token;
                while (v.endsWith(u'.')) v.chop(1);
                *version = v;
            }
            break;   // everything after the version is build detail
        }
        words << token;
    }
    if (words.isEmpty()) words << base;
    // all-lowercase names get capitals; names with their own capitals stay
    QString name = words.join(u' ').trimmed();
    if (name == name.toLower()) {
        QStringList titled;
        for (QString w : name.split(u' ', Qt::SkipEmptyParts)) {
            w[0] = w.at(0).toUpper();
            titled << w;
        }
        name = titled.join(u' ');
    }
    return name;
}
}   // namespace ferrix
