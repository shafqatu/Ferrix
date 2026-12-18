// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QHash>
#include <QObject>
#include <QString>

// Remote access, as Control Panel > Sharing shows it (the canvas board
// "Remote access"): remote login with OpenSSH, and remote desktop with
// wayvnc, which the shell runs in the session of the person who turned it on
// (behind its own question for each connection).
//
// Both are off until someone turns them on with the administrator password,
// can't be on at the Strict level, turn themselves off at the time chosen
// (after 1 or 4 hours, or never), and can be reached only on the networks
// chosen: the firewall opens port 22 (remote login) and 5900 (remote desktop)
// there and nowhere else. Turning off, and disconnecting someone, need no
// password: anyone at the computer can do that.
class RemoteAccess : public QObject
{
    Q_OBJECT

public:
    explicit RemoteAccess(QObject *parent = nullptr);

    void load(const QJsonObject &saved);
    QJsonObject saved() const;
    // At start: remote login running only if it's on (and not past its time)
    void applyAtStart(bool strict);

    // For Control Panel, the shell and Security Center. networkId and
    // networkName are the network the computer is on now.
    QJsonObject status(const QString &networkId, const QString &networkName) const;

    // On or off; "" or why not. choices: {who: me|admins, keys: bool (keys
    // only), where: trusted|any, hours: 1|4|0 (never)} for remote login;
    // {ask: bool, can: use|see, where, hours} for remote desktop.
    QString setLogin(bool on, const QJsonObject &choices, uint uid, const QString &networkId, const QString &networkName, bool strict);
    QString setDesktop(bool on, const QJsonObject &choices, uint uid, const QString &networkId, const QString &networkName, bool strict);
    // "Keep on longer": as long again as first chosen
    void keepOn(const QString &which);
    // Strict, or anything else that ends all remote access at once
    void allOff(const QString &why);
    // Travel mode: all of it off, and back as it was when the trip is over (what
    // would have ended by itself meanwhile stays off)
    void hold(bool on, bool strict);
    bool held() const { return !m_held.isEmpty(); }
    // Ends one remote login (a logind session id); false if it isn't one
    bool disconnect(const QString &session);

    // The ports to open on this network
    QList<quint16> ports(const QString &networkId) const;
    // The same, on a network counted as trusted (a tailnet the person let in)
    QList<quint16> portsTrusted() const;
    // A listening socket that belongs to remote desktop (the shell's door, port
    // 5900 of the person who set it up), so it isn't asked about like an app
    // accepting connections
    bool ownsListener(const QString &proto, quint16 port, uint uid) const;
    // Every 2 seconds: turns off at the time chosen, notices logins
    void tick();

    // Networks you trust (Control Panel > Network > a network's details, or
    // turning remote access on "only on networks you trust"): remote access
    // can be reached there. {id: name}
    bool trusted(const QString &networkId) const { return m_trusted.contains(networkId); }
    void setTrusted(const QString &networkId, const QString &name, bool on);

signals:
    void changed();
    void logged(const QString &kind, const QString &text);

private:
    struct Part {
        bool on = false;
        uint owner = 0;           // who turned it on
        qint64 until = 0;         // 0: never
        int hours = 4;
        QString where = QStringLiteral("trusted");
        QJsonArray networks;      // the networks it may be reached on (where = trusted)
        QJsonObject choices;
    };
    struct Session { QString id, user, from; qint64 since = 0; };

    bool reachable(const Part &p, const QString &networkId) const;
    void stopLogin(const QString &why);
    void writeSshChoices();
    void refreshSessions();
    QString fingerprint() const;
    static Part partFrom(const QJsonObject &choices, uint uid, const QString &networkId);
    static QString describe(const Part &p, const QString &networkName);

    Part m_login, m_desktop;
    QJsonObject m_held;           // {login, desktop}: what was on when travelling began
    QJsonObject m_trusted;        // network id → its name
    QList<Session> m_sessions;    // remote logins now (logind sessions of sshd)
    QHash<QString, qint64> m_since;
    mutable QString m_fingerprint;
};
