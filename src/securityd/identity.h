// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QSet>
#include <QString>

// Who made a connection, in the words people see: the app, a program with no
// window (and the app it was started from), or one of the system's services.
struct Identity {
    QString key;        // app:<desktop id> | appimage:<file> | exe:<path> | system
                        // | container:<name> | project:<name> | containers:shared | flatpak:<app id>
                        // | vm:<name> (a virtual machine in Lockers: kind "container")
    QString name;       // "Firefox", "sync-photos", "Ferrix", "web"
    QString icon;       // theme icon name, or ""
    QString kind;       // app | program | appimage | system | container | site | flatpak
    QString exe;        // the program's file, as OpenSnitch reports it
    QString file;       // the file a decision is tied to: the AppImage, or the program
    QString from;       // programs: the app they were started from ("Terminal"), or ""
    QString origin;     // "Came with Ferrix", "Installed by you, a single-file app", …
    uint uid = 0;
    bool builtin = false;   // came with Ferrix (/usr/share/ferrix/base-programs)
    // Podman's network helper (pasta, rootlessport), not matched to a container:
    // it carries containers' traffic, so it's never let through as a whole
    bool helper = false;
    // A Linux box in Lockers (the Debian apps box, the Fedora box, or one the
    // person made), and the Linux in it ("Debian 13"): containers only
    bool box = false;
    QString system;
    bool valid() const { return !key.isEmpty(); }
};

// Containers (Lockers: rootless Podman) run as the person, and their traffic
// leaves through Podman's helpers: pasta, one per container, started with
// --netns <the container's network namespace file>, or one shared by the
// containers on compose and other bridge networks (--netns .../rootless-netns);
// published ports on those networks are held by rootlessport, which runs in
// the container's network namespace. Each container has a conmon process
// (-c <id> -n <name> -b <bundle>) whose child runs in it, and the bundle's
// config.json names the namespace file. This maps a helper (or a process of a
// container on the host's network) back to the container, or the project.
class Containers
{
public:
    static bool isHelper(const QString &exe);
    // The container a helper serves, or the container a process runs in
    // (cgroup libpod-<id>.scope); an invalid identity if neither
    Identity identify(uint pid, uint uid, const QString &exe);

private:
    struct Ctr {
        QString id, name, netns, project, system;
        QStringList networks;   // the shared networks it's on (Podman's DNS lists)
        quint64 ns = 0;         // its network namespace (net:[inode])
        bool hostNet = false;   // on the host's network
        bool online = false;    // has a network besides loopback
        bool box = false;       // a Linux box (Lockers' org.ferrix.box annotation)
    };
    struct Scan {
        qint64 at = 0;
        QList<Ctr> ctrs;
        QSet<QString> ownPasta;   // namespace files with a pasta of their own
        bool dnsLists = false;    // Podman's DNS lists of shared networks were there
    };
    const Scan &scan(uint uid, bool fresh);   // fresh: looked at in the last moment
    Identity named(const QList<Ctr> &ctrs, uint uid, const QString &exe) const;
    QHash<uint, Scan> m_scans;                       // uid → what runs
    QHash<QString, QPair<qint64, Identity>> m_byPid; // "pid/start time" → identity
};

class Identities
{
public:
    // pid and uid from the connection; exe is OpenSnitch's process path, env
    // the process's environment (APPIMAGE marks a single-file app).
    Identity identify(uint pid, uint uid, const QString &exe, const QHash<QString, QString> &env);
    // The same, for a process found another way (a listening socket)
    Identity identifyPid(uint pid);
    bool isBuiltin(const QString &exe);
    static QString homeOf(uint uid);

private:
    struct Entry {
        QString name, icon, program, file;
        bool found = false;
    };
    Entry desktopEntry(const QString &id, uint uid);
    Entry appImageEntry(const QString &file, uint uid);
    Containers m_containers;
    QSet<QString> m_base;
    bool m_baseLoaded = false;
    QHash<QString, Entry> m_entries;   // "<uid>/<desktop id>" → entry
};
