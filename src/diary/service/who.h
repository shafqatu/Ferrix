#pragma once
// Whose a process is: an app in a locker (its key in the diary), or nothing
// the diary writes about. Asked for every file opening, so the answer for a
// process is kept for a few seconds; the question itself is src/securityd's
// (identity.h), which the app firewall asks too, so both call an app the same.
#include "../../securityd/identity.h"

#include <QHash>
#include <QString>

namespace diary
{
struct Who
{
    QString key, name, icon;
    uint uid = 0;
    bool portal = false;   // Flatpak's document portal: it opens files for store apps
    bool here() const { return !key.isEmpty(); }
};

class WhoIs
{
  public:
    Who of(int pid);
    /** Which of a box's apps a program of it is: "box:<box>:<desktop id>", or "box:<box>". Fills the name and icon in. */
    void boxApp(int pid, const QString &box, Who *who);
    /** A box by this name is this person's (Lockers), not just a container. */
    bool isBox(uint uid, const QString &name);
    /** An entry of the person's (~/.local/share/applications), small and theirs. */
    static QHash<QString, QString> entry(const QString &path, uint uid);

  private:
    struct Seen { qint64 until = 0; QString born; Who who; };
    struct App { QString id, name, icon, program; };
    struct Apps { qint64 until = 0; QHash<QString, QList<App>> byBox; };
    const Apps &apps(uint uid);

    Identities m_identities;
    QHash<int, Seen> m_seen;
    QHash<uint, Apps> m_apps;
};
}
