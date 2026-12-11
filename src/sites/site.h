#pragma once
// Web apps: a site shown as an app of its own. Each one is Firefox ESR in a
// profile of its own (~/.local/share/ferrix/sites/<id>/profile), started as
// "firefox-esr --name org.ferrix.Site.<id>" so the shell knows it by its own
// app id, in a systemd unit named after it (the firewall names it by that) and
// under the AppArmor profile ferrix.site.<id> (ferrix.site.own for sites people
// made themselves). The catalog's apps are described by
// /usr/share/ferrix/sites/<id>.json; sites made with Make App in Firefox by
// ~/.local/share/ferrix/sites/own/<id>/site.json. See docs/design.md, "Web apps".
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace ferrix::sites
{
struct Site
{
    QString id, name, category, start, caption;
    QStringList stays, signIn, needs;
    int order = 1000;
    bool own = false;
    QString file;   // the JSON it was read from
    QUrl iconHint;  // where the site keeps its icon besides its page (catalog "icon"; icon.h)

    bool valid() const { return !id.isEmpty() && !name.isEmpty() && start.startsWith(QLatin1String("https://")); }
    bool needsProtectedVideo() const { return needs.contains(QLatin1String("protectedVideo")); }
    QString appId() const { return QStringLiteral("org.ferrix.Site.") + id; }
};

bool validId(const QString &id);

QString catalogDir();          // /usr/share/ferrix/sites (FERRIX_SITES_CATALOG in tests)
QString dataDir();             // ~/.local/share/ferrix/sites
QString appDir(const Site &s); // its folder: profile/, icon.png (and site.json for own sites)
QString profileDir(const Site &s);
QString iconPath(const Site &s);
/** A Ferrix letter tile (letter.svg) for a site without an icon of its own: the shell tones it per theme. */
QString letterPath(const Site &s);
bool writeLetterTile(const Site &s);
QString desktopPath(const QString &id);

/** The catalog's apps, then the user's own, ordered for showing. */
QList<Site> all();
/** One app by id, catalog or own; invalid if there is none. */
Site find(const QString &id);
Site fromJson(const QJsonObject &o, bool own, const QString &file);

bool isOn(const Site &s);
/** The .desktop file the shell, the launcher and Files › Applications read. */
bool writeDesktop(const Site &s, QString *error);
/** Firefox's preferences for the app's profile, rewritten at every start. */
bool writeUserJs(const Site &s, const QString &widevineDir, QString *error);

/** An own site for an address people made into an app; its id is new. */
Site makeOwn(const QString &url, const QString &name, QString *error);

/** The AppArmor profile an app runs under. */
QString apparmorProfile(const Site &s);
}
