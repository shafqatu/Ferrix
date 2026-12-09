#pragma once
// Who is asking: the program behind a D-Bus connection, or at the other end
// of the control socket (Mail, which isn't on the session bus), for the
// prompts ("Firefox wants to fill your password for github.com") and for the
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
//
// Ferrix Store (Flatpak) apps are walled, and each is told by its app id
// ("flatpak:<id>"), never by a path: the program inside chooses its own
// paths, and on the bus every Store app asks through its own copy of the same
// D-Bus proxy. The shell and the lock screen can't be read in /proc (they're
// setgid, so not dumpable) and are recognised by the group the kernel gave
// them (src/capture/trust.hpp).
#include <QDBusConnection>
#include <QHash>
#include <QString>

namespace keyring
{
struct Caller
{
    QString busName;   // or "control:<n>" for a control-socket connection: who prompts and "Allow Once" belong to
    uint pid = 0;
    QString exe;     // who it is: the canonical path, or "flatpak:<app id>" for a Store app; "" when it couldn't be told
    QString app;     // the name to show: the app's .desktop name, else the program's file name
    QString via;     // the program that asked, when the name is its parent's (Firefox's bridge)
    /** What per-program rules are keyed by. */
    QString key() const { return exe.isEmpty() ? QStringLiteral("bus:") + busName : exe; }
    bool known() const { return !exe.isEmpty(); }
    /** A Ferrix Store app's id, "" for anything else. */
    QString storeApp() const { return exe.startsWith(QLatin1String("flatpak:")) ? exe.mid(8) : QString(); }
};

class CallerResolver
{
  public:
    explicit CallerResolver(const QDBusConnection &bus) : m_bus(bus) {}
    Caller resolve(const QString &busName);
    /**
     * The program at the other end of a connected Unix socket, by the
     * kernel's word: SO_PEERCRED's PID, pinned by SO_PEERPIDFD where the
     * kernel has it (6.5 and later) so a PID reused after the program
     * exited can't be mistaken for it; then /proc/PID/exe, as for D-Bus.
     * `owner` becomes the caller's busName.
     */
    Caller resolvePeer(int socketFd, const QString &owner);
    /** The .desktop name of an executable (or of a Store app, "flatpak:<id>"), "" if none. */
    QString appName(const QString &exe);
    /** What prompts call the program behind an identity (an item's "creator"): its app's name, else a Store app's id or the file's name. */
    QString nameOf(const QString &identity);

    /** /proc/PID/exe without " (deleted)", "" if unreadable. */
    static QString exeOf(uint pid);
    static uint parentOf(uint pid);

    // Ferrix Store (Flatpak) apps
    enum class Sandbox { None, App, Unknown };
    /**
     * Whether `pid` runs in a Flatpak sandbox and, if so, which app's (into
     * `app`): None (no /.flatpak-info there), App, or Unknown (a sandbox
     * this can't name, or /proc/PID/root unreadable).
     */
    static Sandbox flatpakAppOf(uint pid, QString *app);
    /** The app id in a .flatpak-info's [Application] name=, "" if none or not an app id. */
    static QString flatpakInfoApp(const QByteArray &info);
    /** The app id of a flatpak scope (app-flatpak-<id>-<n>.scope) in /proc/PID/cgroup's text, "" if none. */
    static QString flatpakScopeApp(const QByteArray &cgroup);

  private:
    void scan();
    /** exe, app and via for c.pid; pidfd (or -1) must still be the same process afterwards. */
    void describe(Caller &c, int pidfd);
    QDBusConnection m_bus;
    QHash<QString, QString> m_names;   // canonical exe → name
    qint64 m_scanned = 0;
};
}
