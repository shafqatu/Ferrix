#pragma once
// What a software package holds, for Files and the installer
// (src/installer): the app's own name, version, size and icon, read from
// inside the package without running anything in it, and whether Ferrix can
// install it here.
//
//   Debian packages   dpkg-deb -f for the fields; the data archive is read
//                     in one pass for the app's .desktop entry and its icon
//   single-file apps  ELF + "AI\x02"; the name comes from the file name
//                     (it would have to run to tell more)
//   others            the name from the file name (or a Flatpak reference's Title)
//
// Results are cached by path, modification time and size: in memory, and
// under ~/.cache/ferrix/packages/<SHA-256 of those>/ (info.json and the
// icon), so Files shows the app at once the next time.
#include "packagekind.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace ferrix
{
struct PackageInfo
{
    QString path;
    QString kind;              // see packagekind.h; "" = not a package
    QString name;              // the app's name ("Tunes"), never the file's
    QString version;           // "2.4", or ""
    QString package;           // Debian package name ("tunes")
    QString arch;              // the package's architecture ("arm64", "all")
    QString appId;             // desktop file id inside it ("tunes"), or what the installer will use
    QString iconPath;          // the extracted icon (cache), or ""
    qint64 sizeBytes = 0;      // the file's size
    qint64 installedBytes = 0; // after installing, when known
    bool complete = false;     // read from inside the package (not just guessed)
    bool hasApp = false;       // it has an app entry (shows in Applications)

    // Debian fields, for the installer's checks
    QString depends, preDepends, conflicts, breaks, replaces, provides;
    bool essential = false, protectedPackage = false;

    // From check(): can it be installed here, for whom, and if not, why
    bool checked = false;
    bool canInstall = false;
    bool forMe = false;        // "Only me" is possible
    bool forEveryone = false;  // "Everyone on this computer" is possible
    QString reason;            // why not, in plain words
    QString details;           // a "Details" line (package names), when one helps
    QString note;              // "Tunes 2.3 is installed; this updates it."
    QString installedVersion;
    QStringList missingDeps;
    QString sha256;            // of the file, when asked for (the installer passes it to the helper)

    QVariantMap toMap() const;
    QJsonObject toJson() const;
    static PackageInfo fromJson(const QJsonObject &o);
};

/** What's known without reading the package: cache, or a guess from the file name. Fast. */
PackageInfo cachedPackageInfo(const QString &path);

/** Read the package (slow for big ones: run it off the main thread) and cache what it holds. */
PackageInfo readPackageInfo(const QString &path);

/** readPackageInfo() plus whether and how it can be installed here, and its SHA-256. */
PackageInfo checkPackage(const QString &path);

/** "38 MB", "4.2 MB", "500 kB" */
QString packageSizeText(qint64 bytes);

/** Where single-file apps go (~/Applications) and their entries (~/.local/share/applications). */
QString userAppsFolder();
QString userEntriesFolder();

/** "Weather" -> "weather": the id part of ferrix-app-ID.desktop and similar. */
QString appIdPart(const QString &name);
}
