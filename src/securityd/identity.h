// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QSet>
#include <QString>

// Who made a connection, in the words people see: the app, a program with no
// window (and the app it was started from), or one of the system's services.
struct Identity {
    QString key;        // app:<desktop id> | appimage:<file> | exe:<path> | system
    QString name;       // "Firefox", "sync-photos", "Ferrix"
    QString icon;       // theme icon name, or ""
    QString kind;       // app | program | appimage | system
    QString exe;        // the program's file, as OpenSnitch reports it
    QString file;       // the file a decision is tied to: the AppImage, or the program
    QString from;       // programs: the app they were started from ("Terminal"), or ""
    QString origin;     // "Came with Ferrix", "Installed by you, a single-file app", …
    uint uid = 0;
    bool builtin = false;   // came with Ferrix (/usr/share/ferrix/base-programs)
    bool valid() const { return !key.isEmpty(); }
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
    QSet<QString> m_base;
    bool m_baseLoaded = false;
    QHash<QString, Entry> m_entries;   // "<uid>/<desktop id>" → entry
};
