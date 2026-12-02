#pragma once
// Opening a document with its default app, the Ferrix way, for Files and the
// desktop. The app comes from the freedesktop.org mimeapps.list files
// (~/.config/mimeapps.list over /usr/share/applications/mimeapps.list) and
// the MimeType= lines of installed apps, with the file's type from Qt's MIME
// database. No xdg-open: without extra tools it guesses types badly and falls
// back to the web browser.
#include <QString>
#include <QStringList>

namespace ferrix
{
/** Why this file must not be opened by a double-click (programs), or "". Software packages
 *  open in the installer (ferrix-installer), which never runs them. */
QString refusalFor(const QString &path);

/** The desktop file id (e.g. "org.ferrix.Notes") that opens this file by default, or "". */
QString defaultAppFor(const QString &path);

/** The default app for a MIME type, or for the first of several that has one. */
QString defaultAppForType(const QString &mime);
QString defaultAppForTypes(const QStringList &types);

/** Installed apps that say they open this MIME type, by name. */
QStringList appsForType(const QString &mime);

/** An installed app's name ("Firefox ESR"), or the id when unknown. */
QString appName(const QString &id);

/** An installed app's icon name (its desktop file's Icon=), or "". */
QString appIcon(const QString &id);

/** Make an app the default for a MIME type (~/.config/mimeapps.list). */
bool setDefaultApp(const QString &mime, const QString &id);

/** The installed app whose command is this program (a path or a name), or "". */
QString appForProgram(const QString &program);

/** Start an installed app by its desktop id, with extra arguments. */
bool launchApp(const QString &id, const QStringList &args = {});

/** Start argv as a transient user service (systemd-run --user, app.slice), or directly. */
bool launchDetached(const QStringList &argv, const QString &unitHint);

/** Open a document in its default app. Returns "" or a message for the person. */
QString openDocument(const QString &path);
}
