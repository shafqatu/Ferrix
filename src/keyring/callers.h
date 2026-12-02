#pragma once
// Who is asking: the program behind a D-Bus connection, for the prompts
// ("Firefox wants to fill your password for github.com") and for the
// per-program rules (app access, the five-minute grace).
//
// The limits, honestly: every program of the same user is equally trusted
// by the kernel. A program is identified by its executable (/proc/PID/exe),
// which another program of the user can't fake, but it can start that
// executable with its own environment (LD_PRELOAD) or arguments, or ask
// through an interpreter that an allowed script also uses (python3). So
// these rules stop programs from reading each other's secrets by accident
// and make a quiet grab visible as a prompt naming the program; they are not
// a wall against a determined program already running as the user.
// Sandboxed apps (Flatpak) should use the Secret portal instead; their
// executable path is inside their own sandbox and is not trusted here.
#include <QDBusConnection>
#include <QHash>
#include <QString>

namespace keyring
{
struct Caller
{
    QString busName;
    uint pid = 0;
    QString exe;     // canonical path; "" when it couldn't be told
    QString app;     // the name to show: the app's .desktop name, else the program's file name
    QString via;     // the program that asked, when the name is its parent's (Firefox's bridge)
    /** What per-program rules are keyed by. */
    QString key() const { return exe.isEmpty() ? QStringLiteral("bus:") + busName : exe; }
    bool known() const { return !exe.isEmpty(); }
};

class CallerResolver
{
  public:
    explicit CallerResolver(const QDBusConnection &bus) : m_bus(bus) {}
    Caller resolve(const QString &busName);
    /** The .desktop name of an executable, "" if none. */
    QString appName(const QString &exe);

    /** /proc/PID/exe without " (deleted)", "" if unreadable. */
    static QString exeOf(uint pid);
    static uint parentOf(uint pid);

  private:
    void scan();
    QDBusConnection m_bus;
    QHash<QString, QString> m_names;   // canonical exe → name
    qint64 m_scanned = 0;
};
}
