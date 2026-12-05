#pragma once
// How Ferrix's confined apps (Ferrix Reader, Mail) start other apps: never
// themselves, always by asking ferrix-open (src/open), which checks the
// request as if a stranger made it and starts the app outside their AppArmor
// profile. Their profiles let them run that and nothing else. Header only,
// so an app needs no build change to use it.
//
//   askOpener({"url", url})               a web or email link
//   askOpener({"file", path})             a document, in its default app
//   askOpener({"folder", folder, item})   Files at a folder, the item selected
//   askOpener({"share", path})            a file, to Nearby Share (Ferrix Recorder)
//   askOpener({"edit", path})             a text file, in Notes
//   askOpener({"with", appId, path})      a document, in an app the person picked (Open with)
//
// FERRIX_OPEN names another ferrix-open, for builds that aren't installed.
// (Installed and confined, the apps can only run /usr/libexec/ferrix-open.)
#include "launchtoken.h"

#include <QCoreApplication>
#include <QProcess>
#include <QString>
#include <QStringList>

namespace ferrix
{
inline QString openerProgram()
{
    const QString dev = qEnvironmentVariable("FERRIX_OPEN");
    return dev.isEmpty() ? QStringLiteral("/usr/libexec/ferrix-open") : dev;
}

/** Ask ferrix-open, and wait for its answer (it's quick: a check, then a call to
 *  systemd). Returns "" when the app was started, otherwise why not, in words
 *  for the person. */
inline QString askOpener(const QStringList &request)
{
    auto tr = [](const char *s) { return QCoreApplication::translate("ferrix::Opener", s); };
    QProcess p;
    p.setProgram(openerProgram());
    p.setArguments(request);
    p.setStandardInputFile(QProcess::nullDevice());
    // The person's click (launchtoken.h): ferrix-open hands it to the app it starts
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.remove(QStringLiteral("XDG_ACTIVATION_TOKEN"));
    if (const QString token = launchToken(); !token.isEmpty()) env.insert(QStringLiteral("XDG_ACTIVATION_TOKEN"), token);
    p.setProcessEnvironment(env);
    p.start();
    if (!p.waitForStarted(5000)) return tr("Ferrix's opener couldn't start (%1).").arg(p.errorString());
    if (!p.waitForFinished(20000)) {
        p.kill();
        p.waitForFinished(2000);
        return tr("Ferrix's opener didn't answer in time.");
    }
    if (p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) return {};
    // Its reason is one line on stderr
    const QString why = QString::fromUtf8(p.readAllStandardError()).trimmed().section(u'\n', 0, 0).simplified().left(300);
    return why.isEmpty() ? tr("That couldn't be opened.") : why;
}
}
