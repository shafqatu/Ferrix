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
/** Why this file must not be opened by a double-click (programs, packages), or "". */
QString refusalFor(const QString &path);

/** The desktop file id (e.g. "org.ferrix.Notes") that opens this file by default, or "". */
QString defaultAppFor(const QString &path);

/** Start argv as a transient user service (systemd-run --user, app.slice), or directly. */
bool launchDetached(const QStringList &argv, const QString &unitHint);

/** Open a document in its default app. Returns "" or a message for the person. */
QString openDocument(const QString &path);
}
