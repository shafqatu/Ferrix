// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// VPNs (Control Panel › Network › VPN, the canvas board "VPN"): WireGuard
// set up by systemd-networkd, OpenVPN files run as ferrix-vpn@ID.service,
// one VPN on at a time, a kill switch and names (DNS) through the tunnel.
//
// - WireGuard: the tunnel is the kernel's (wireguard.ko); this writes
//   /run/systemd/network/60-ferrix-vpn.{netdev,network} and has networkd
//   reload. A VPN that carries everything routes through table 51820 with the
//   tunnel's own packets marked (FirewallMark), as wg-quick does. The private
//   key is /etc/ferrix/vpn/ID.key, readable by root and systemd-network only.
// - OpenVPN: the file is kept as given, less anything that would run a
//   program (up/down scripts, plugins…) or choose files; Ferrix adds its
//   own: the device name, the mark, the names script, and the management
//   socket through which the shell is asked for the sign-in.
// - Commands inside VPN files (WireGuard's PostUp and the like) never run.
// - Kill switch: the nftables table inet ferrix_vpn, checked before
//   OpenSnitch asks about an app. Outside the tunnel only the tunnel's own
//   packets (the mark), getting an address, and (if allowed) the local
//   network get out; names (DNS) outside the tunnel are refused.
// - Server names are looked up when there's still a way to (through
//   systemd-resolved) and remembered, so a VPN can start with the kill
//   switch already on.
// - Post-quantum keys for a WireGuard VPN (Rosenpass, rosenpass.h): per VPN,
//   off until turned on; its keys become the tunnel's pre-shared key.
// - An exit node (Tailscale, tailscale.h) carries everything too: only one of
//   them at a time (the service turns the other off), and the kill switch
//   covers an exit node as it does a VPN (setExitNode).
#include "rosenpass.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>
#include <QStringList>

class Vpns : public QObject
{
    Q_OBJECT
public:
    explicit Vpns(QObject *parent = nullptr);
    void load();
    void start();
    void stop();   // securityd stopping: the tunnel stays as it is

    // Everything for Control Panel and the shell
    QJsonObject status() const;
    // What a file (or a QR code's text) would add, in plain words, without adding it
    QJsonObject read(const QString &text, const QString &fileName) const;
    // Adds it; "" or why not. id gets the new VPN's id.
    QString add(const QString &text, const QString &fileName, const QString &name, QString *id);
    // A key pair made here, for a VPN typed in: {token, public}
    QJsonObject newKey();
    // A WireGuard VPN typed in: {token, name, server, serverKey, address, dns, domains, routes: "all" | "a/b, c/d", keepalive, psk}
    QString create(const QJsonObject &o, QString *id);
    QString connectTo(const QString &id);
    void disconnect(bool byHand = true);
    QString remove(const QString &id);
    // name, killSwitch (never|drop|always), names, local, startWith ("" | "any" | a network id)
    QString set(const QString &id, const QJsonObject &o);
    // The sign-in the shell was asked for: {user, password, code} or {cancel: true}
    void answer(const QString &askId, const QJsonObject &o);
    QString askId() const { return m_askId; }
    // Every couple of seconds; network = the network this computer is on (id)
    // Travel mode's "VPN first": on Wi-Fi without a password, nothing but a VPN's
    // tunnel goes out, whatever the VPN's own kill switch says, and it goes on by itself
    void setOpenFirst(bool on, bool openWifi);
    int wholeOnes() const;             // how many carry everything (0.0.0.0/0): the lock needs one
    void tick(const QString &network);
    bool blocking() const { return m_killOn; }
    QString tunnelIface() const;
    // The VPN on now carries everything (and its name)
    bool fullTunnelOn() const;
    QString activeName() const;

    // Post-quantum keys (Rosenpass) for a WireGuard VPN
    QString pqKeys(const QString &id, bool again);
    QByteArray pqPublic(const QString &id) const;
    QString pqPeer(const QString &id, const QByteArray &key);
    void pqRetry();

    // Tailscale's exit node: on, the local network still reachable, and
    // whether the kill switch holds traffic when it drops
    void setExitNode(bool on, bool local, bool kill);

signals:
    void changed();
    void saveMe();
    void logged(const QString &kind, const QString &text);
    void ask(const QString &id, const QJsonObject &question);
    void askDone(const QString &id);
    // For the shell's notes: vpn-pq-stopped, vpn-pq-back
    void note(const QString &kind, const QJsonObject &what);
    // A VPN that carries everything is about to connect (an exit node gives way)
    void fullTunnelStarting(const QString &name);

private:
    struct Profile {
        QString id, name, kind;            // wireguard | openvpn
        QString server, endpointIp, proto; // host as written; its address last looked up; udp | tcp
        int port = 0;
        QString serverKey;                 // WireGuard: the server's public key
        QString ownKey;                    // WireGuard: this computer's public key (for the server's settings)
        bool psk = false;
        QStringList addresses, dns, domains, allowedIps;
        int keepalive = 0, mtu = 0;
        QString killSwitch = QStringLiteral("drop"), startWith;
        bool names = true, local = true, signIn = false, lastOn = false;
        QString challenge;                 // OpenVPN's static challenge, if it asks for a code
        // Post-quantum (Rosenpass, WireGuard only): on, plain | wait, where
        // the server's Rosenpass answers ("" = the VPN's server) and its address
        bool pq = false;
        QString pqMode = QStringLiteral("plain"), pqServer, pqIp;
        int pqPort = 9999;
        QStringList warnings;
        qint64 added = 0;
        bool all() const;                  // carries everything (0.0.0.0/0)
        QJsonObject toJson() const;
        static Profile fromJson(const QJsonObject &o);
    };
    struct Parsed {
        Profile p;
        QByteArray privateKey, presharedKey, ovpn;   // ovpn: the file, cleaned
        QString error;
    };
    Parsed parse(const QString &text, const QString &fileName) const;
    Parsed parseWireGuard(const QString &text) const;
    Parsed parseOpenVpn(const QString &text) const;
    QJsonObject describe(const Profile &p) const;
    Profile *find(const QString &id);
    const Profile *wholeOne() const;   // one that carries everything: the last used
    QString lookUp(const QString &host) const;   // the first address, through systemd-resolved
    QString bringUp(Profile &p);
    void bringDown();
    void applyKillSwitch();
    void readWireGuard();
    // Tunnels Ferrix didn't make (Tailscale, ZeroTier, NetBird, Nebula, other
    // WireGuard or OpenVPN): shown, never changed; the kill switch lets
    // them through
    void readOthers();
    void openManagement();
    void managementLine(const QByteArray &line);
    void sendManagement(const QByteArray &cmd);
    void setState(const QString &state, const QString &error = QString());
    Rosenpass::Choice pqChoice(const Profile &p) const;
    void startPq(Profile &p);
    void save();

    QList<Profile> m_list;
    QHash<QString, QPair<QByteArray, qint64>> m_keys;   // token → private key, made when
    QString m_active, m_state = QStringLiteral("off"), m_error;
    qint64 m_since = 0, m_lastHandshake = 0;
    qint64 m_rx = 0, m_tx = 0;
    QJsonArray m_rxHist, m_txHist;       // 20 samples, 30 seconds apart
    QJsonArray m_others;                 // other programs' tunnels: {iface, program, up, all, addresses, rx, tx}
    QStringList m_liveDns, m_liveDomains;  // the names servers the tunnel got (OpenVPN's are pushed when it connects)
    bool m_tailscale = false;
    qint64 m_histAt = 0, m_histRx = -1, m_histTx = -1;
    bool m_killOn = false, m_killPaused = false;
    QString m_killShape;                 // what the table holds now
    QString m_network, m_offOn;          // the network now; the one it was turned off on by hand
    QString m_lastUsed;                  // the VPN last turned on (Quick settings' tile)
    QLocalSocket m_mgmt;
    QByteArray m_mgmtBuf;
    QString m_askId, m_askKind;          // the sign-in being asked
    bool m_wrong = false;                // the last sign-in wasn't accepted
    int m_ticks = 0;
    bool m_openFirst = false, m_openWifi = false;   // travelling, "VPN first"; on Wi-Fi without a password now
    Rosenpass m_pq;
    bool m_exitOn = false, m_exitLocal = true, m_exitKill = true;   // Tailscale's exit node
};
