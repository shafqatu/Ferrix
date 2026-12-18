// SPDX-License-Identifier: GPL-3.0-or-later
#include "vpn.h"
#include "tools.h"

#include <optional>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDir>
#include <QHostAddress>
#include <QNetworkInterface>
#include <QRegularExpression>
#include <QTimer>
#include <QUuid>

#include <grp.h>
#include <sys/socket.h>
#include <unistd.h>

namespace {
const QString kState = QStringLiteral("/var/lib/ferrix-security/vpn.json");
const QString kFiles = QStringLiteral("/var/lib/ferrix-security/vpn");      // OpenVPN files, as cleaned
const QString kKeys = QStringLiteral("/etc/ferrix/vpn");                     // WireGuard keys (systemd-network reads them)
const QString kNetdev = QStringLiteral("/run/systemd/network/60-ferrix-vpn.netdev");
const QString kNetwork = QStringLiteral("/run/systemd/network/60-ferrix-vpn.network");
const QString kRun = QStringLiteral("/run/ferrix-security");
const QString kWgIf = QStringLiteral("wgfx0");
const QString kTunIf = QStringLiteral("tunfx");
constexpr int kMark = 0x5846;      // "FX": the tunnel's own packets
constexpr int kTable = 51820;
constexpr int kStale = 180;        // seconds without a WireGuard handshake: the server stopped answering

bool isKey(const QString &k) { return k.size() == 44 && k.endsWith(u'=') && !QByteArray::fromBase64(k.toLatin1()).isEmpty(); }

QStringList splitList(const QString &v)
{
    QStringList out;
    for (const QString &s : v.split(QRegularExpression(QStringLiteral("[,\\s]+")), Qt::SkipEmptyParts)) out << s.trimmed();
    return out;
}

bool isAddress(const QString &s) { return !QHostAddress(s.section(u'/', 0, 0)).isNull(); }

// host:port, [v6]:port
QPair<QString, int> hostPort(const QString &s)
{
    if (s.startsWith(u'[')) {
        const int close = s.indexOf(u']');
        return {s.mid(1, close - 1), s.mid(close + 2).toInt()};
    }
    const int colon = s.lastIndexOf(u':');
    if (colon < 0 || s.count(u':') > 1) return {s, 0};
    return {s.left(colon), s.mid(colon + 1).toInt()};
}

QString endpoint(const QString &host, int port)
{
    return host.contains(u':') ? QStringLiteral("[%1]:%2").arg(host).arg(port) : QStringLiteral("%1:%2").arg(host).arg(port);
}

// A name or answer for one line of a settings file or of OpenVPN's management
// interface: no line breaks or other control characters
QString oneLine(const QString &s)
{
    QString out;
    for (const QChar c : s)
        if (c.category() != QChar::Other_Control && c.category() != QChar::Separator_Line && c.category() != QChar::Separator_Paragraph) out += c;
    return out.trimmed();
}

// What OpenVPN's management interface wants quoted
QByteArray quoted(const QString &s)
{
    QByteArray b = s.toUtf8();
    b.replace("\\", "\\\\").replace("\"", "\\\"");
    return "\"" + b + "\"";
}

gid_t networkGroup()
{
    const group *g = getgrnam("systemd-network");
    return g ? g->gr_gid : 0;
}

// A file the network service (systemd-networkd) may read: root's, group systemd-network, 0640
bool writeForNetworkd(const QString &path, const QByteArray &data)
{
    if (!tools::writeFile(path, data, 0640)) return false;
    return ::chown(QFile::encodeName(path).constData(), 0, networkGroup()) == 0;
}

void networkdReload()
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.network1"), QStringLiteral("/org/freedesktop/network1"),
                                                    QStringLiteral("org.freedesktop.network1.Manager"), QStringLiteral("Reload"));
    QDBusConnection::systemBus().call(m, QDBus::Block, 15000);
}

QString systemdUnit(const QString &method, const QString &unit)
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.systemd1"), QStringLiteral("/org/freedesktop/systemd1"),
                                                    QStringLiteral("org.freedesktop.systemd1.Manager"), method);
    m << unit << QStringLiteral("replace");
    const QDBusMessage r = QDBusConnection::systemBus().call(m, QDBus::Block, 15000);
    return r.type() == QDBusMessage::ErrorMessage ? r.errorMessage() : QString();
}

// The lines of an OpenVPN file that are kept: settings for a client's tunnel,
// none of which names a program, a library or a file on this computer.
// Everything else is left out. The file runs as root (ferrix-vpn@.service),
// with the hooks Ferrix adds itself (script-security 2), so this is a list of
// what may stay, not of what may not: a line OpenVPN reads in a way Ferrix
// didn't foresee must not get through.
const QStringList kOvpnKeep = {
    QStringLiteral("client"), QStringLiteral("tls-client"), QStringLiteral("pull"), QStringLiteral("nobind"), QStringLiteral("persist-key"),
    QStringLiteral("resolv-retry"), QStringLiteral("remote-random"), QStringLiteral("remote-random-hostname"), QStringLiteral("connect-retry"),
    QStringLiteral("connect-retry-max"), QStringLiteral("connect-timeout"), QStringLiteral("server-poll-timeout"), QStringLiteral("float"),
    QStringLiteral("ping"), QStringLiteral("ping-restart"), QStringLiteral("ping-exit"), QStringLiteral("ping-timer-rem"), QStringLiteral("keepalive"),
    QStringLiteral("inactive"), QStringLiteral("explicit-exit-notify"), QStringLiteral("remote-cert-tls"), QStringLiteral("remote-cert-ku"),
    QStringLiteral("remote-cert-eku"), QStringLiteral("verify-x509-name"), QStringLiteral("ns-cert-type"), QStringLiteral("verify-hash"),
    QStringLiteral("peer-fingerprint"), QStringLiteral("tls-version-min"), QStringLiteral("tls-version-max"), QStringLiteral("tls-cipher"),
    QStringLiteral("tls-ciphersuites"), QStringLiteral("tls-groups"), QStringLiteral("ecdh-curve"), QStringLiteral("tls-timeout"),
    QStringLiteral("tls-cert-profile"), QStringLiteral("tls-exit"), QStringLiteral("reneg-sec"), QStringLiteral("reneg-bytes"),
    QStringLiteral("reneg-pkts"), QStringLiteral("hand-window"), QStringLiteral("tran-window"), QStringLiteral("auth"), QStringLiteral("cipher"),
    QStringLiteral("data-ciphers"), QStringLiteral("data-ciphers-fallback"), QStringLiteral("ncp-ciphers"), QStringLiteral("ncp-disable"),
    QStringLiteral("comp-lzo"), QStringLiteral("compress"), QStringLiteral("allow-compression"), QStringLiteral("key-direction"),
    QStringLiteral("key-method"), QStringLiteral("auth-nocache"), QStringLiteral("mute-replay-warnings"), QStringLiteral("replay-window"),
    QStringLiteral("mssfix"), QStringLiteral("fragment"), QStringLiteral("tun-mtu"), QStringLiteral("tun-mtu-extra"), QStringLiteral("link-mtu"),
    QStringLiteral("mtu-disc"), QStringLiteral("sndbuf"), QStringLiteral("rcvbuf"), QStringLiteral("txqueuelen"), QStringLiteral("fast-io"),
    QStringLiteral("route"), QStringLiteral("route-ipv6"), QStringLiteral("route-metric"), QStringLiteral("route-delay"),
    QStringLiteral("route-gateway"), QStringLiteral("route-nopull"), QStringLiteral("redirect-gateway"), QStringLiteral("redirect-private"),
    QStringLiteral("dhcp-option"), QStringLiteral("dns"), QStringLiteral("block-ipv6"), QStringLiteral("pull-filter"),
    QStringLiteral("push-peer-info"), QStringLiteral("topology"), QStringLiteral("ifconfig"), QStringLiteral("ifconfig-ipv6"),
    QStringLiteral("ifconfig-nowarn"), QStringLiteral("tun-ipv6"), QStringLiteral("single-session"), QStringLiteral("opt-verify"),
    QStringLiteral("ignore-unknown-option"), QStringLiteral("verb"), QStringLiteral("mute"), QStringLiteral("mlock"),
    // only as "ca [inline]" and so on (kOvpnFiles); a file's name is missing
    QStringLiteral("ca"), QStringLiteral("cert"), QStringLiteral("key"), QStringLiteral("tls-auth"), QStringLiteral("tls-crypt"),
    QStringLiteral("tls-crypt-v2"), QStringLiteral("pkcs12"), QStringLiteral("dh"), QStringLiteral("extra-certs"), QStringLiteral("secret"),
    QStringLiteral("crl-verify"),
    // a proxy by address only (a third word would be a file of passwords)
    QStringLiteral("http-proxy"), QStringLiteral("socks-proxy"), QStringLiteral("http-proxy-option")};
// Left out and named in the profile's "Left out": lines that run a program or load one
const QStringList kOvpnNoted = {
    QStringLiteral("up"), QStringLiteral("down"), QStringLiteral("down-pre"), QStringLiteral("route-up"), QStringLiteral("route-pre-down"),
    QStringLiteral("ipchange"), QStringLiteral("tls-verify"), QStringLiteral("learn-address"), QStringLiteral("auth-user-pass-verify"),
    QStringLiteral("client-connect"), QStringLiteral("client-disconnect"), QStringLiteral("script-security"), QStringLiteral("plugin"),
    QStringLiteral("providers"), QStringLiteral("engine"), QStringLiteral("pkcs11-providers"), QStringLiteral("tls-crypt-v2-verify")};
// Blocks of a certificate or key written into the file (<ca>…</ca>)
const QStringList kOvpnBlocks = {QStringLiteral("ca"), QStringLiteral("cert"), QStringLiteral("key"), QStringLiteral("tls-auth"),
                                 QStringLiteral("tls-crypt"), QStringLiteral("tls-crypt-v2"), QStringLiteral("pkcs12"), QStringLiteral("dh"),
                                 QStringLiteral("extra-certs"), QStringLiteral("secret"), QStringLiteral("crl-verify"),
                                 QStringLiteral("peer-fingerprint")};
// Lines naming a file next to the .ovpn; Control Panel puts the file inside
// before sending (as <ca>…</ca> and so on), so one left here is missing
const QStringList kOvpnFiles = {QStringLiteral("ca"), QStringLiteral("cert"), QStringLiteral("key"), QStringLiteral("tls-auth"),
                                QStringLiteral("tls-crypt"), QStringLiteral("tls-crypt-v2"), QStringLiteral("pkcs12"),
                                QStringLiteral("dh"), QStringLiteral("extra-certs"), QStringLiteral("secret"), QStringLiteral("crl-verify")};
}   // namespace

// ---- Profiles -----------------------------------------------------------------

bool Vpns::Profile::all() const
{
    for (const QString &a : allowedIps)
        if (a == QLatin1String("0.0.0.0/0") || a == QLatin1String("::/0") || a == QLatin1String("0.0.0.0/1") || a == QLatin1String("128.0.0.0/1"))
            return true;
    return false;
}

QJsonObject Vpns::Profile::toJson() const
{
    return QJsonObject{{"id", id}, {"name", name}, {"kind", kind}, {"server", server}, {"endpointIp", endpointIp}, {"proto", proto},
                       {"port", port}, {"serverKey", serverKey}, {"publicKey", ownKey}, {"psk", psk}, {"addresses", QJsonArray::fromStringList(addresses)},
                       {"dns", QJsonArray::fromStringList(dns)}, {"domains", QJsonArray::fromStringList(domains)},
                       {"allowedIps", QJsonArray::fromStringList(allowedIps)}, {"keepalive", keepalive}, {"mtu", mtu},
                       {"killSwitch", killSwitch}, {"startWith", startWith}, {"names", names}, {"local", local}, {"signIn", signIn},
                       {"challenge", challenge}, {"lastOn", lastOn}, {"warnings", QJsonArray::fromStringList(warnings)}, {"added", added},
                       {"pqOn", pq}, {"pqMode", pqMode}, {"pqServer", pqServer}, {"pqIp", pqIp}, {"pqPort", pqPort}};
}

Vpns::Profile Vpns::Profile::fromJson(const QJsonObject &o)
{
    auto list = [&o](const char *k) { QStringList l; for (const QJsonValue &v : o.value(QLatin1String(k)).toArray()) l << v.toString(); return l; };
    Profile p;
    p.id = o.value(QLatin1String("id")).toString();
    p.name = o.value(QLatin1String("name")).toString();
    p.kind = o.value(QLatin1String("kind")).toString();
    p.server = o.value(QLatin1String("server")).toString();
    p.endpointIp = o.value(QLatin1String("endpointIp")).toString();
    p.proto = o.value(QLatin1String("proto")).toString();
    p.port = o.value(QLatin1String("port")).toInt();
    p.serverKey = o.value(QLatin1String("serverKey")).toString();
    p.ownKey = o.value(QLatin1String("publicKey")).toString();
    p.psk = o.value(QLatin1String("psk")).toBool();
    p.addresses = list("addresses");
    p.dns = list("dns");
    p.domains = list("domains");
    p.allowedIps = list("allowedIps");
    p.keepalive = o.value(QLatin1String("keepalive")).toInt();
    p.mtu = o.value(QLatin1String("mtu")).toInt();
    p.killSwitch = o.value(QLatin1String("killSwitch")).toString(QStringLiteral("drop"));
    p.startWith = o.value(QLatin1String("startWith")).toString();
    p.names = o.value(QLatin1String("names")).toBool(true);
    p.local = o.value(QLatin1String("local")).toBool(true);
    p.signIn = o.value(QLatin1String("signIn")).toBool();
    p.challenge = o.value(QLatin1String("challenge")).toString();
    p.lastOn = o.value(QLatin1String("lastOn")).toBool();
    p.warnings = list("warnings");
    p.added = o.value(QLatin1String("added")).toInteger();
    p.pq = o.value(QLatin1String("pqOn")).toBool();
    p.pqMode = o.value(QLatin1String("pqMode")).toString() == QLatin1String("wait") ? QStringLiteral("wait") : QStringLiteral("plain");
    p.pqServer = o.value(QLatin1String("pqServer")).toString();
    p.pqIp = o.value(QLatin1String("pqIp")).toString();
    p.pqPort = o.value(QLatin1String("pqPort")).toInt(9999);
    return p;
}

Vpns::Vpns(QObject *parent) : QObject(parent)
{
    connect(&m_pq, &Rosenpass::changed, this, &Vpns::changed);
    connect(&m_pq, &Rosenpass::note, this, &Vpns::note);
    connect(&m_pq, &Rosenpass::logged, this, &Vpns::logged);
    connect(&m_mgmt, &QLocalSocket::readyRead, this, [this] {
        m_mgmtBuf += m_mgmt.readAll();
        int nl;
        while ((nl = m_mgmtBuf.indexOf('\n')) >= 0) {
            const QByteArray line = m_mgmtBuf.left(nl).trimmed();
            m_mgmtBuf.remove(0, nl + 1);
            managementLine(line);
        }
    });
}

void Vpns::load()
{
    const QJsonObject s = tools::readJson(kState);
    m_list.clear();
    for (const QJsonValue &v : s.value(QLatin1String("list")).toArray()) m_list << Profile::fromJson(v.toObject());
    // This computer's public key, for VPNs added before it was kept
    bool missing = false;
    for (Profile &p : m_list) {
        if (p.kind != QLatin1String("wireguard") || !p.ownKey.isEmpty()) continue;
        const QByteArray priv = tools::readFile(kKeys + u'/' + p.id + QStringLiteral(".key"), 256).trimmed();
        const tools::Ran pub = priv.isEmpty() ? tools::Ran() : tools::run(QStringLiteral("/usr/bin/wg"), {QStringLiteral("pubkey")}, priv);
        if (pub.ok) { p.ownKey = QString::fromLatin1(pub.out.trimmed()); missing = true; }
    }
    if (missing) save();
    m_offOn = s.value(QLatin1String("offOn")).toString();
    m_lastUsed = s.value(QLatin1String("lastUsed")).toString();
}

void Vpns::save()
{
    QJsonArray list;
    for (const Profile &p : m_list) list << p.toJson();
    tools::writeFile(kState, QJsonDocument(QJsonObject{{"list", list}, {"offOn", m_offOn}, {"lastUsed", m_lastUsed}}).toJson(QJsonDocument::Compact));
}

void Vpns::start()
{
    QDir().mkpath(kFiles);
    QDir().mkpath(kKeys);
    ::chown(QFile::encodeName(kKeys).constData(), 0, networkGroup());
    QFile::setPermissions(kKeys, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner | QFileDevice::ReadGroup | QFileDevice::ExeGroup);
    // A VPN that was on when the computer stopped comes back on; the kill
    // switch is set before it, so nothing slips out while it connects
    for (Profile &p : m_list)
        if (p.lastOn) { connectTo(p.id); return; }
    // Nothing on: the tunnel files of a VPN from before (securityd restarted) go
    if (QFile::exists(kNetdev)) bringDown();
    applyKillSwitch();
}

void Vpns::stop()
{
    m_mgmt.abort();
}

Vpns::Profile *Vpns::find(const QString &id)
{
    for (Profile &p : m_list)
        if (p.id == id) return &p;
    return nullptr;
}

QString Vpns::tunnelIface() const
{
    if (m_active.isEmpty()) return {};
    for (const Profile &p : m_list)
        if (p.id == m_active) return p.kind == QLatin1String("openvpn") ? kTunIf : kWgIf;
    return {};
}

// ---- Reading files --------------------------------------------------------------

Vpns::Parsed Vpns::parse(const QString &text, const QString &fileName) const
{
    if (text.size() > 512 * 1024) { Parsed r; r.error = tr("That file is too big to be a VPN’s settings."); return r; }
    const bool ovpn = fileName.endsWith(QLatin1String(".ovpn"), Qt::CaseInsensitive) || text.contains(QLatin1String("\nclient"))
                      || text.startsWith(QLatin1String("client")) || text.contains(QLatin1String("<ca>"));
    const bool wg = text.contains(QLatin1String("[Interface]"), Qt::CaseInsensitive);
    Parsed r = wg ? parseWireGuard(text) : ovpn ? parseOpenVpn(text) : Parsed{};
    if (!wg && !ovpn) r.error = tr("This isn’t a WireGuard or OpenVPN file.");
    if (r.p.name.isEmpty()) {
        QString base = oneLine(QFileInfo(fileName).completeBaseName()).left(64);
        base.replace(u'_', u' ').replace(u'-', u' ');
        r.p.name = base.isEmpty() || fileName == QLatin1String("qr") ? r.p.server : base;
    }
    return r;
}

Vpns::Parsed Vpns::parseWireGuard(const QString &text) const
{
    Parsed r;
    Profile &p = r.p;
    p.kind = QStringLiteral("wireguard");
    p.proto = QStringLiteral("udp");
    QString section;
    int peers = 0;
    for (QString line : text.split(u'\n')) {
        line = line.section(u'#', 0, 0).trimmed();
        if (line.isEmpty()) continue;
        if (line.startsWith(u'[')) { section = line.toLower(); if (section == QLatin1String("[peer]")) ++peers; continue; }
        const int eq = line.indexOf(u'=');
        if (eq < 0) continue;
        const QString key = line.left(eq).trimmed().toLower(), value = line.mid(eq + 1).trimmed();
        if (section == QLatin1String("[interface]")) {
            if (key == QLatin1String("privatekey")) r.privateKey = value.toLatin1();
            else if (key == QLatin1String("address")) p.addresses = splitList(value);
            else if (key == QLatin1String("dns")) {
                for (const QString &d : splitList(value)) (isAddress(d) ? p.dns : p.domains) << d;
            } else if (key == QLatin1String("mtu")) p.mtu = value.toInt();
            else if (key == QLatin1String("preup") || key == QLatin1String("postup") || key == QLatin1String("predown") || key == QLatin1String("postdown")) {
                const QString w = line.left(eq).trimmed();
                if (!p.warnings.contains(w)) p.warnings << w;
            }
        } else if (section == QLatin1String("[peer]") && peers == 1) {
            if (key == QLatin1String("publickey")) p.serverKey = value;
            else if (key == QLatin1String("presharedkey")) { r.presharedKey = value.toLatin1(); p.psk = true; }
            else if (key == QLatin1String("allowedips")) p.allowedIps = splitList(value);
            else if (key == QLatin1String("endpoint")) { const auto hp = hostPort(value); p.server = hp.first; p.port = hp.second; }
            else if (key == QLatin1String("persistentkeepalive")) p.keepalive = value.toInt();
        }
    }
    if (peers > 1) p.warnings << QStringLiteral("peers");
    if (!isKey(QString::fromLatin1(r.privateKey))) r.error = tr("The file has no private key for this computer (PrivateKey).");
    else if (!isKey(p.serverKey)) r.error = tr("The file doesn’t name the server’s key (PublicKey).");
    else if (p.server.isEmpty() || p.port <= 0) r.error = tr("The file doesn’t say where the server is (Endpoint).");
    else if (p.addresses.isEmpty()) r.error = tr("The file doesn’t give this computer an address (Address).");
    else if (p.allowedIps.isEmpty()) r.error = tr("The file doesn’t say what goes through the VPN (AllowedIPs).");
    else if (p.psk && !isKey(QString::fromLatin1(r.presharedKey))) r.error = tr("The file’s extra key (PresharedKey) isn’t one.");
    for (const QString &a : p.addresses + p.allowedIps)
        if (!isAddress(a)) { r.error = tr("“%1” isn’t an address.").arg(a); break; }
    // Names through the tunnel: every name for a VPN that carries everything,
    // only its own domains for one that carries some
    p.names = !p.dns.isEmpty();
    p.killSwitch = p.all() ? QStringLiteral("drop") : QStringLiteral("never");
    return r;
}

Vpns::Parsed Vpns::parseOpenVpn(const QString &text) const
{
    Parsed r;
    Profile &p = r.p;
    p.kind = QStringLiteral("openvpn");
    p.proto = QStringLiteral("udp");
    p.port = 1194;
    QStringList kept, missing;
    QString inBlock;
    bool redirect = false, sawClient = false;
    // A certificate's or key's lines: PEM, hex and comments. No "<", so OpenVPN
    // can't see a block end where Ferrix doesn't (it ends one on any line
    // starting "</ca>"), and no line in a block is ever read as a setting.
    static const QRegularExpression blockLine(QStringLiteral("^[A-Za-z0-9+/=:,.#_ \\t-]*$"));
    static const QRegularExpression optionName(QStringLiteral("^[a-z0-9][a-z0-9-]*$"));
    bool skipBlock = false;
    for (const QString &raw : text.split(u'\n')) {
        const QString line = raw.trimmed();
        if (!inBlock.isEmpty()) {
            if (line == QStringLiteral("</%1>").arg(inBlock)) {
                inBlock.clear();
                if (!skipBlock) kept << line;
            } else if (!blockLine.match(line).hasMatch()) {
                r.error = tr("Something inside <%1> isn’t a certificate or key.").arg(inBlock);
                return r;
            } else if (!skipBlock) {
                kept << line;
            }
            continue;
        }
        if (line.startsWith(u'<') && line.endsWith(u'>') && !line.startsWith(QLatin1String("</"))) {
            inBlock = line.mid(1, line.size() - 2);
            // Other blocks (<connection>, <http-proxy-user-pass>…) are left out whole
            skipBlock = !kOvpnBlocks.contains(inBlock);
            if (!skipBlock) kept << line;
            else {
                const QString named = optionName.match(inBlock).hasMatch() ? inBlock : QStringLiteral("?");
                if (!p.warnings.contains(named)) p.warnings << named;
            }
            continue;
        }
        if (line.isEmpty() || line.startsWith(u'#') || line.startsWith(u';')) continue;
        const QStringList w = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        // The setting's name as OpenVPN reads it, with nothing that OpenVPN would
        // read differently (quotes, backslashes): one that isn't plain is left out
        QString key = w.value(0).toLower();
        if (key.startsWith(QLatin1String("--"))) key = key.mid(2);
        if (!optionName.match(key).hasMatch()) {
            QString plain = key;
            plain.remove(u'"').remove(u'\'').remove(u'\\');
            if (!optionName.match(plain).hasMatch()) plain = QStringLiteral("?");
            if (!p.warnings.contains(plain)) p.warnings << plain;
            continue;
        }
        if (key == QLatin1String("client") || key == QLatin1String("tls-client")) sawClient = true;
        if (key == QLatin1String("remote") && p.server.isEmpty()) {
            p.server = w.value(1);
            if (w.size() > 2) p.port = w.value(2).toInt();
            if (w.size() > 3) p.proto = w.value(3).startsWith(QLatin1String("tcp")) ? QStringLiteral("tcp") : QStringLiteral("udp");
        } else if (key == QLatin1String("proto")) {
            p.proto = w.value(1).startsWith(QLatin1String("tcp")) ? QStringLiteral("tcp") : QStringLiteral("udp");
        } else if (key == QLatin1String("port") || key == QLatin1String("rport")) {
            p.port = w.value(1).toInt();
        } else if (key == QLatin1String("auth-user-pass")) {
            p.signIn = true;
        } else if (key == QLatin1String("static-challenge")) {
            QString c = line.section(u' ', 1);
            if (c.startsWith(u'"')) c = c.mid(1, c.indexOf(u'"', 1) - 1);
            p.challenge = c.isEmpty() ? QStringLiteral("Code") : c;
        } else if (key == QLatin1String("redirect-gateway")) {
            redirect = true;
        } else if (key == QLatin1String("route") && w.size() > 2) {
            const int bits = QHostAddress::parseSubnet(w[1] + u'/' + w[2]).second;
            p.allowedIps << (bits >= 0 ? w[1] + u'/' + QString::number(bits) : w[1]);
        } else if (key == QLatin1String("route-ipv6") && w.size() > 1) {
            p.allowedIps << w[1];
        } else if (key == QLatin1String("dhcp-option") && w.value(1) == QLatin1String("DNS")) {
            p.dns << w.value(2);
        } else if (key == QLatin1String("dhcp-option") && (w.value(1) == QLatin1String("DOMAIN") || w.value(1) == QLatin1String("DOMAIN-SEARCH"))) {
            p.domains << w.value(2);
        }
        if (kOvpnFiles.contains(key) && w.size() > 1 && w[1] != QLatin1String("[inline]")) {
            missing << w[1];
            continue;
        }
        const bool proxy = key == QLatin1String("http-proxy") || key == QLatin1String("socks-proxy");
        if (!kOvpnKeep.contains(key) || (proxy && w.size() > 3)) {
            // Named in the list of what was left out (a proxy too, so a VPN
            // that then can't reach its server says why)
            if ((kOvpnNoted.contains(key) || proxy) && !p.warnings.contains(key)) p.warnings << key;
            continue;
        }
        kept << line;
    }
    // Without redirect-gateway or routes, the server decides when it connects
    // (it may push either): learnt then (managementLine), not guessed now
    if (redirect) p.allowedIps = {QStringLiteral("0.0.0.0/0"), QStringLiteral("::/0")};
    if (!inBlock.isEmpty()) r.error = tr("The file’s <%1> has no end.").arg(inBlock);
    else if (!sawClient) r.error = tr("This OpenVPN file isn’t for connecting to a server (it has no “client” line).");
    else if (p.server.isEmpty()) r.error = tr("The file doesn’t say where the server is (remote).");
    else if (!missing.isEmpty()) r.error = tr("The file needs %1 from the same folder, and it isn’t there.").arg(missing.join(QStringLiteral(", ")));
    r.ovpn = kept.join(u'\n').toUtf8() + '\n';
    p.names = true;   // the server says which names server, when it connects
    p.killSwitch = p.all() ? QStringLiteral("drop") : QStringLiteral("never");
    return r;
}

QJsonObject Vpns::describe(const Profile &p) const
{
    QJsonObject o = p.toJson();
    o.remove(QStringLiteral("endpointIp"));
    for (const char *k : {"pqOn", "pqMode", "pqServer", "pqIp", "pqPort"}) o.remove(QLatin1String(k));
    if (p.kind == QLatin1String("wireguard")) o.insert(QStringLiteral("pq"), m_pq.describe(p.id, pqChoice(p), p.server));
    o.insert(QStringLiteral("sends"), p.all() ? QStringLiteral("all") : QStringLiteral("some"));
    o.insert(QStringLiteral("state"), p.id == m_active ? m_state : QStringLiteral("off"));
    return o;
}

QJsonObject Vpns::read(const QString &text, const QString &fileName) const
{
    const Parsed r = parse(text, fileName);
    QJsonObject o = describe(r.p);
    o.insert(QStringLiteral("error"), r.error);
    o.insert(QStringLiteral("ok"), r.error.isEmpty());
    return o;
}

QString Vpns::add(const QString &text, const QString &fileName, const QString &name, QString *id)
{
    Parsed r = parse(text, fileName);
    if (!r.error.isEmpty()) return r.error;
    if (m_list.size() >= 50) return tr("That’s a lot of VPNs: remove one first.");
    r.p.id = QUuid::createUuid().toString(QUuid::Id128).left(10);
    if (!oneLine(name).isEmpty()) r.p.name = oneLine(name).left(64);
    r.p.name = oneLine(r.p.name);
    r.p.added = tools::now();
    if (r.p.kind == QLatin1String("wireguard")) {
        if (!writeForNetworkd(kKeys + u'/' + r.p.id + QStringLiteral(".key"), r.privateKey + '\n')) return tr("Couldn’t keep the VPN’s key.");
        const tools::Ran pub = tools::run(QStringLiteral("/usr/bin/wg"), {QStringLiteral("pubkey")}, r.privateKey.trimmed());
        if (pub.ok) r.p.ownKey = QString::fromLatin1(pub.out.trimmed());
        if (r.p.psk) writeForNetworkd(kKeys + u'/' + r.p.id + QStringLiteral(".psk"), r.presharedKey + '\n');
    } else if (!tools::writeFile(kFiles + u'/' + r.p.id + QStringLiteral(".ovpn"), r.ovpn, 0600)) {
        return tr("Couldn’t keep the VPN’s file.");
    }
    // Remember the server's address now, while it can still be looked up
    r.p.endpointIp = lookUp(r.p.server);
    m_list << r.p;
    *id = r.p.id;
    save();
    emit logged(QStringLiteral("vpn"), tr("VPN added: %1").arg(r.p.name));
    emit changed();
    return {};
}

QJsonObject Vpns::newKey()
{
    // Old ones (an hour) go; a person typing a VPN in uses one
    for (auto it = m_keys.begin(); it != m_keys.end();) it = tools::now() - it->second > 3600 ? m_keys.erase(it) : std::next(it);
    const tools::Ran priv = tools::run(QStringLiteral("/usr/bin/wg"), {QStringLiteral("genkey")});
    if (!priv.ok) return QJsonObject{{"error", tr("Couldn’t make a key (wireguard-tools).")}};
    const tools::Ran pub = tools::run(QStringLiteral("/usr/bin/wg"), {QStringLiteral("pubkey")}, priv.out);
    if (!pub.ok) return QJsonObject{{"error", tr("Couldn’t make a key (wireguard-tools).")}};
    const QString token = QUuid::createUuid().toString(QUuid::Id128);
    m_keys.insert(token, {priv.out.trimmed(), tools::now()});
    return QJsonObject{{"token", token}, {"public", QString::fromLatin1(pub.out.trimmed())}};
}

QString Vpns::create(const QJsonObject &o, QString *id)
{
    const QString token = o.value(QLatin1String("token")).toString();
    if (!m_keys.contains(token)) return tr("This computer’s key has expired: start again.");
    const QString routes = o.value(QLatin1String("routes")).toString().trimmed();
    // Written as a WireGuard file, so typing in and opening a file check the same things
    QString text = QStringLiteral("[Interface]\nPrivateKey = %1\nAddress = %2\n").arg(QString::fromLatin1(m_keys.value(token).first),
                                                                                       o.value(QLatin1String("address")).toString());
    QStringList dns = splitList(o.value(QLatin1String("dns")).toString()) + splitList(o.value(QLatin1String("domains")).toString());
    if (!dns.isEmpty()) text += QStringLiteral("DNS = %1\n").arg(dns.join(QStringLiteral(", ")));
    text += QStringLiteral("[Peer]\nPublicKey = %1\nAllowedIPs = %2\nEndpoint = %3\n")
                .arg(o.value(QLatin1String("serverKey")).toString().trimmed(),
                     routes.isEmpty() || routes == QLatin1String("all") ? QStringLiteral("0.0.0.0/0, ::/0") : routes,
                     o.value(QLatin1String("server")).toString().trimmed());
    if (o.value(QLatin1String("keepalive")).toInt() > 0) text += QStringLiteral("PersistentKeepalive = %1\n").arg(o.value(QLatin1String("keepalive")).toInt());
    if (!o.value(QLatin1String("psk")).toString().trimmed().isEmpty()) text += QStringLiteral("PresharedKey = %1\n").arg(o.value(QLatin1String("psk")).toString().trimmed());
    const QString why = add(text, QStringLiteral("typed"), o.value(QLatin1String("name")).toString(), id);
    if (why.isEmpty()) m_keys.remove(token);
    return why;
}

QString Vpns::remove(const QString &id)
{
    Profile *p = find(id);
    if (!p) return tr("There’s no such VPN.");
    if (m_active == id) disconnect();
    const QString name = p->name;
    m_pq.forget(id);
    QFile::remove(kKeys + u'/' + id + QStringLiteral(".key"));
    QFile::remove(kKeys + u'/' + id + QStringLiteral(".psk"));
    QFile::remove(kFiles + u'/' + id + QStringLiteral(".ovpn"));
    m_list.removeIf([&id](const Profile &q) { return q.id == id; });
    save();
    applyKillSwitch();
    emit logged(QStringLiteral("vpn"), tr("VPN removed: %1").arg(name));
    emit changed();
    return {};
}

QString Vpns::set(const QString &id, const QJsonObject &o)
{
    Profile *p = find(id);
    if (!p) return tr("There’s no such VPN.");
    if (o.contains(QLatin1String("name")) && !oneLine(o.value(QLatin1String("name")).toString()).isEmpty())
        p->name = oneLine(o.value(QLatin1String("name")).toString()).left(64);
    if (o.contains(QLatin1String("killSwitch"))) {
        const QString k = o.value(QLatin1String("killSwitch")).toString();
        if (k == QLatin1String("never") || k == QLatin1String("drop") || k == QLatin1String("always")) p->killSwitch = p->all() ? k : QStringLiteral("never");
    }
    if (o.contains(QLatin1String("names"))) p->names = o.value(QLatin1String("names")).toBool();
    if (o.contains(QLatin1String("local"))) p->local = o.value(QLatin1String("local")).toBool();
    if (o.contains(QLatin1String("startWith"))) p->startWith = o.value(QLatin1String("startWith")).toString();
    // Post-quantum (WireGuard only): the keys must be there to turn it on
    bool pqChanged = false;
    if (p->kind == QLatin1String("wireguard")) {
        if (o.contains(QLatin1String("pqMode"))) {
            p->pqMode = o.value(QLatin1String("pqMode")).toString() == QLatin1String("wait") ? QStringLiteral("wait") : QStringLiteral("plain");
            pqChanged = true;
        }
        if (o.contains(QLatin1String("pqServer"))) {
            QString host = o.value(QLatin1String("pqServer")).toString().trimmed();
            if (host == p->server) host.clear();
            if (!host.isEmpty() && !isAddress(host) && !QRegularExpression(QStringLiteral("^[A-Za-z0-9.-]{1,253}$")).match(host).hasMatch())
                return tr("That isn’t a server name or address.");
            p->pqServer = host;
            p->pqIp = host.isEmpty() ? QString() : lookUp(host);
            pqChanged = true;
        }
        if (o.contains(QLatin1String("pqPort"))) {
            const int port = o.value(QLatin1String("pqPort")).toInt();
            if (port < 1 || port > 65535) return tr("A port is a number from 1 to 65535.");
            p->pqPort = port;
            pqChanged = true;
        }
        if (o.contains(QLatin1String("pqOn"))) {
            const bool on = o.value(QLatin1String("pqOn")).toBool();
            if (on && !Rosenpass::installed()) return tr("Rosenpass isn’t on this computer.");
            if (on && !m_pq.ready(id)) return tr("Post-quantum needs this computer’s key and the server’s first.");
            if (on != p->pq) emit logged(QStringLiteral("vpn"), on ? tr("Post-quantum on for %1").arg(p->name) : tr("Post-quantum off for %1").arg(p->name));
            p->pq = on;
            pqChanged = true;
        }
    }
    save();
    // A change of names or the local network applies when it next connects;
    // the kill switch at once; post-quantum at once (the tunnel is made again)
    if (m_active == id && (o.contains(QLatin1String("names")) || o.contains(QLatin1String("local")) || pqChanged)) bringUp(*p);
    m_killPaused = false;
    applyKillSwitch();
    emit changed();
    return {};
}

// ---- Looking up the server -------------------------------------------------------

QString Vpns::lookUp(const QString &host) const
{
    if (isAddress(host)) return host;
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.resolve1"), QStringLiteral("/org/freedesktop/resolve1"),
                                                    QStringLiteral("org.freedesktop.resolve1.Manager"), QStringLiteral("ResolveHostname"));
    m << 0 << host << 0 /* AF_UNSPEC */ << quint64(0);
    const QDBusMessage r = QDBusConnection::systemBus().call(m, QDBus::Block, 6000);
    if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty()) return {};
    const QDBusArgument arg = r.arguments().first().value<QDBusArgument>();
    QString v4, v6;
    arg.beginArray();
    while (!arg.atEnd()) {
        int ifindex = 0, family = 0;
        QByteArray bytes;
        arg.beginStructure();
        arg >> ifindex >> family >> bytes;
        arg.endStructure();
        if (family == AF_INET && bytes.size() == 4 && v4.isEmpty())
            v4 = QHostAddress(quint32((uchar(bytes[0]) << 24) | (uchar(bytes[1]) << 16) | (uchar(bytes[2]) << 8) | uchar(bytes[3]))).toString();
        else if (family == AF_INET6 && bytes.size() == 16 && v6.isEmpty())
            v6 = QHostAddress(reinterpret_cast<const quint8 *>(bytes.constData())).toString();
    }
    arg.endArray();
    return v4.isEmpty() ? v6 : v4;
}

// ---- On and off ------------------------------------------------------------------

QString Vpns::connectTo(const QString &id)
{
    Profile *p = find(id);
    if (!p) return tr("There’s no such VPN.");
    if (!m_active.isEmpty() && m_active != id) disconnect(false);
    m_active = id;
    m_lastUsed = id;
    m_killPaused = false;
    m_lastHandshake = 0;
    m_since = tools::now();
    m_rxHist = m_txHist = QJsonArray();
    m_liveDns.clear();
    m_liveDomains.clear();
    m_histAt = 0;
    m_histRx = m_histTx = -1;
    m_error.clear();
    setState(QStringLiteral("connecting"));
    // The kill switch first: nothing slips out while it connects
    applyKillSwitch();
    // A fresh look at the server's address, if it can still be looked up
    const QString ip = lookUp(p->server);
    if (!ip.isEmpty()) p->endpointIp = ip;
    if (p->endpointIp.isEmpty()) {
        setState(QStringLiteral("failed"), tr("Couldn’t find %1. Is this computer online?").arg(p->server));
        return {};
    }
    p->lastOn = true;
    save();
    // An exit node gives way to a VPN that carries everything (and the other way round)
    if (p->all()) emit fullTunnelStarting(p->name);
    const QString why = bringUp(*p);
    if (!why.isEmpty()) setState(QStringLiteral("failed"), why);
    emit logged(QStringLiteral("vpn"), tr("VPN on: %1").arg(p->name));
    return {};
}

QString Vpns::bringUp(Profile &p)
{
    if (p.kind == QLatin1String("wireguard")) {
        const bool all = p.all();
        // Post-quantum: the tunnel starts with the key Rosenpass's choice says
        // (WireGuard's own, or a random one to wait) in a file of its own
        const bool pq = p.pq && Rosenpass::installed() && m_pq.ready(p.id);
        if (pq) m_pq.prepare(p.id, pqChoice(p), p.psk ? tools::readFile(kKeys + u'/' + p.id + QStringLiteral(".psk"), 256).trimmed() : QByteArray());
        else m_pq.stop();
        QByteArray netdev = "# Ferrix VPN (ferrix-securityd): " + oneLine(p.name).toUtf8() + "\n[NetDev]\nName=" + kWgIf.toLatin1()
                            + "\nKind=wireguard\n";
        if (p.mtu > 0) netdev += "MTUBytes=" + QByteArray::number(p.mtu) + "\n";
        netdev += "\n[WireGuard]\nPrivateKeyFile=" + (kKeys + u'/' + p.id + QStringLiteral(".key")).toUtf8()
                  + "\nFirewallMark=" + QByteArray::number(kMark) + "\nRouteTable=" + (all ? QByteArray::number(kTable) : QByteArray("main")) + "\n";
        netdev += "\n[WireGuardPeer]\nPublicKey=" + p.serverKey.toLatin1() + "\nAllowedIPs=" + p.allowedIps.join(u',').toLatin1()
                  + "\nEndpoint=" + endpoint(p.endpointIp, p.port).toLatin1() + "\n";
        if (pq) netdev += "PresharedKeyFile=" + m_pq.pskFile(p.id).toUtf8() + "\n";
        else if (p.psk) netdev += "PresharedKeyFile=" + (kKeys + u'/' + p.id + QStringLiteral(".psk")).toUtf8() + "\n";
        netdev += "PersistentKeepalive=" + QByteArray::number(p.keepalive > 0 ? p.keepalive : 25) + "\n";
        QByteArray network = "# Ferrix VPN (ferrix-securityd): " + oneLine(p.name).toUtf8() + "\n[Match]\nName=" + kWgIf.toLatin1()
                             + "\n\n[Link]\nRequiredForOnline=no\n\n[Network]\n";
        for (const QString &a : p.addresses) network += "Address=" + a.toLatin1() + "\n";
        if (p.names && !p.dns.isEmpty()) {
            for (const QString &d : p.dns) network += "DNS=" + d.toLatin1() + "\n";
            if (all) network += "Domains=~." + (p.domains.isEmpty() ? QByteArray() : " " + p.domains.join(u' ').toUtf8()) + "\nDNSDefaultRoute=yes\n";
            else if (!p.domains.isEmpty()) {
                QStringList routing;
                for (const QString &d : p.domains) routing << u'~' + d;
                network += "Domains=" + routing.join(u' ').toUtf8() + "\nDNSDefaultRoute=no\n";
            } else {
                network += "DNSDefaultRoute=no\n";
            }
        }
        network += "IPv6AcceptRA=no\nLinkLocalAddressing=no\n";
        if (all) {
            // Everything but the tunnel's own packets uses table 51820 (the
            // tunnel); the main table still answers for the local network
            network += "\n[RoutingPolicyRule]\nTable=" + QByteArray::number(kTable) + "\nFirewallMark=" + QByteArray::number(kMark)
                       + "\nInvertRule=yes\nFamily=both\nPriority=32000\n";
            network += "\n[RoutingPolicyRule]\nTable=main\nSuppressPrefixLength=0\nFamily=both\nPriority=31999\n";
        }
        if (!writeForNetworkd(kNetdev, netdev) || !writeForNetworkd(kNetwork, network)) return tr("Couldn’t write the VPN’s settings.");
        // A tunnel from before (other settings) goes first, so networkd makes it anew
        tools::run(QStringLiteral("/usr/sbin/ip"), {QStringLiteral("link"), QStringLiteral("delete"), kWgIf});
        networkdReload();
        tools::run(QStringLiteral("/usr/bin/networkctl"), {QStringLiteral("up"), kWgIf});
        if (pq) startPq(p);
        return {};
    }
    // OpenVPN: the file as kept, then Ferrix's own lines
    QByteArray conf = tools::readFile(kFiles + u'/' + p.id + QStringLiteral(".ovpn"));
    if (conf.isEmpty()) return tr("The VPN’s file is missing: add it again.");
    const QString mgmt = kRun + QStringLiteral("/vpn-%1.mgmt").arg(p.id);
    conf = "# Ferrix VPN (ferrix-securityd): " + oneLine(p.name).toUtf8() + "\n" + conf;
    conf += "\n# Added by Ferrix\nremote " + p.endpointIp.toLatin1() + ' ' + QByteArray::number(p.port) + "\nproto "
            + (p.proto == QLatin1String("tcp") ? "tcp-client" : "udp") + "\nnobind\ndev " + kTunIf.toLatin1() + "\ndev-type tun\n"
            + "mark " + QByteArray::number(kMark) + "\nmanagement " + mgmt.toUtf8() + " unix\nmanagement-hold\nmanagement-query-passwords\n"
            + "auth-retry interact\nscript-security 2\nup /usr/libexec/ferrix/ferrix-vpn-names\ndown /usr/libexec/ferrix/ferrix-vpn-names\n"
            + "down-pre\nsetenv FERRIX_NAMES " + (!p.names ? "off" : p.all() ? "all" : "some") + "\nsuppress-timestamps\nverb 3\n";
    if (p.signIn) conf += "auth-user-pass\n";
    if (!p.challenge.isEmpty()) conf += "static-challenge " + quoted(oneLine(p.challenge)) + " 1\n";
    if (!tools::writeFile(kRun + QStringLiteral("/vpn-%1.ovpn").arg(p.id), conf, 0600)) return tr("Couldn’t write the VPN’s settings.");
    QFile::remove(mgmt);
    systemdUnit(QStringLiteral("StopUnit"), QStringLiteral("ferrix-vpn@%1.service").arg(p.id));
    const QString why = systemdUnit(QStringLiteral("StartUnit"), QStringLiteral("ferrix-vpn@%1.service").arg(p.id));
    if (!why.isEmpty()) return tr("OpenVPN didn’t start: %1").arg(why);
    m_mgmt.abort();
    m_mgmtBuf.clear();
    QTimer::singleShot(400, this, [this] { openManagement(); });
    return {};
}

void Vpns::disconnect(bool byHand)
{
    if (m_active.isEmpty()) return;
    if (Profile *p = find(m_active)) {
        if (byHand) { p->lastOn = false; m_offOn = m_network; }
        emit logged(QStringLiteral("vpn"), tr("VPN off: %1").arg(p->name));
    }
    if (!m_askId.isEmpty()) { emit askDone(m_askId); m_askId.clear(); }
    bringDown();
    m_active.clear();
    m_error.clear();
    setState(QStringLiteral("off"));
    save();
    applyKillSwitch();
}

void Vpns::bringDown()
{
    m_pq.stop();
    m_mgmt.abort();
    if (!m_active.isEmpty()) systemdUnit(QStringLiteral("StopUnit"), QStringLiteral("ferrix-vpn@%1.service").arg(m_active));
    for (const Profile &p : m_list) QFile::remove(kRun + QStringLiteral("/vpn-%1.ovpn").arg(p.id));
    const bool hadWg = QFile::exists(kNetdev);
    QFile::remove(kNetdev);
    QFile::remove(kNetwork);
    if (hadWg) {
        networkdReload();
        tools::run(QStringLiteral("/usr/sbin/ip"), {QStringLiteral("link"), QStringLiteral("delete"), kWgIf});
        // The routing rules go with the tunnel; these are only in case
        for (const char *fam : {"-4", "-6"}) {
            for (int i = 0; i < 4; ++i) {
                if (!tools::run(QStringLiteral("/usr/sbin/ip"), {QString::fromLatin1(fam), QStringLiteral("rule"), QStringLiteral("delete"), QStringLiteral("table"),
                                                                  QString::number(kTable)}).ok) break;
            }
            tools::run(QStringLiteral("/usr/sbin/ip"), {QString::fromLatin1(fam), QStringLiteral("rule"), QStringLiteral("delete"), QStringLiteral("table"),
                                                        QStringLiteral("main"), QStringLiteral("suppress_prefixlength"), QStringLiteral("0")});
        }
    }
}

void Vpns::setState(const QString &state, const QString &error)
{
    if (state == m_state && error == m_error) return;
    const QString was = m_state;
    m_state = state;
    m_error = error;
    if (state == QLatin1String("on") && was != QLatin1String("on")) m_since = tools::now();
    if (!error.isEmpty()) emit logged(QStringLiteral("vpn"), error);
    emit changed();
}

// ---- The kill switch -----------------------------------------------------------------

void Vpns::applyKillSwitch()
{
    // Which VPN's choices hold: the one on, or (none on) one set to Always
    const Profile *rule = nullptr;
    for (const Profile &p : m_list) {
        if (!m_active.isEmpty() && p.id == m_active) { rule = &p; break; }
        if (m_active.isEmpty() && p.killSwitch == QLatin1String("always") && p.all()) rule = &p;
    }
    // Travelling, on Wi-Fi without a password: as if the VPN were set to Always, nothing local either
    const bool first = m_openFirst && m_openWifi;
    if (first && !rule) rule = wholeOne();
    bool on = rule && rule->all() && !m_killPaused
              && (first || rule->killSwitch == QLatin1String("always") || (rule->killSwitch == QLatin1String("drop") && !m_active.isEmpty()));
    bool names = on && (first || rule->names);
    bool local = on && !first && rule->local;
    // Tailscale's exit node, no VPN on: held the same way when it drops
    // (its tunnel and its own packets still get out, below)
    if (!on && m_active.isEmpty() && m_exitOn && m_exitKill) {
        on = true;
        names = true;
        local = m_exitLocal;
    }
    const QString shape = on ? QStringLiteral("on/%1/%2/%3/%4").arg(names).arg(local).arg(m_tailscale).arg(m_exitOn) : QStringLiteral("off");
    if (shape == m_killShape) return;
    QByteArray script = "add table inet ferrix_vpn\ndelete table inet ferrix_vpn\n";
    if (on) {
        // Before OpenSnitch's look (priority mangle, -150): a connection
        // that may not leave is refused before any question about it. After
        // connection tracking (-200), or a refusal never reaches the app
        // and it waits for a timeout instead of failing at once.
        const QByteArray tunnels = "{ \"" + kWgIf.toLatin1() + "\", \"" + kTunIf.toLatin1() + "\" }";
        QByteArray out = "    oifname \"lo\" accept\n    oifname " + tunnels + " accept\n    meta mark " + QByteArray::number(kMark) + " accept\n"
                         "    udp sport 68 udp dport 67 accept\n    udp sport 546 udp dport 547 accept\n"
                         "    icmpv6 type { nd-router-solicit, nd-neighbor-solicit, nd-neighbor-advert, mld-listener-report, mld2-listener-report } accept\n";
        // Other programs' tunnels count as tunnels (a tailnet, a ZeroTier
        // network); Tailscale's own packets to its peers carry its mark
        out += "    oifname \"tailscale*\" accept\n    oifname \"zt*\" accept\n";
        if (m_tailscale) out += "    meta mark & 0xff0000 == 0x80000 accept\n";
        if (names) out += "    udp dport { 53, 853, 5353 } reject\n    tcp dport { 53, 853 } reject with tcp reset\n";
        if (local)
            out += "    ip daddr { 10.0.0.0/8, 172.16.0.0/12, 192.168.0.0/16, 169.254.0.0/16, 224.0.0.0/4, 255.255.255.255 } accept\n"
                   "    ip6 daddr { fe80::/10, fc00::/7, ff00::/8 } accept\n";
        out += "    counter name \"held\"\n    meta l4proto tcp reject with tcp reset\n    reject with icmpx admin-prohibited\n";
        // What a hotspot passes on goes through the tunnel too
        QByteArray fwd = "    ct state established,related accept\n    oifname " + tunnels + " accept\n    iifname " + tunnels + " accept\n"
                         "    reject with icmpx admin-prohibited\n";
        script += "table inet ferrix_vpn {\n  counter held { }\n  chain out {\n    type filter hook output priority -160; policy accept;\n" + out
                  + "  }\n  chain pass {\n    type filter hook forward priority -160; policy accept;\n" + fwd + "  }\n}\n";
    }
    QProcess p;
    p.start(QStringLiteral("/usr/sbin/nft"), {QStringLiteral("-f"), QStringLiteral("-")});
    if (p.waitForStarted(3000)) {
        p.write(script);
        p.closeWriteChannel();
        p.waitForFinished(10000);
        if (p.exitCode() != 0) { qWarning("ferrix-securityd: kill switch: %s", p.readAllStandardError().constData()); return; }
    }
    m_killShape = shape;
    m_killOn = on;
    emit logged(QStringLiteral("vpn"), on ? tr("Kill switch on: only the VPN’s tunnel reaches the internet") : tr("Kill switch off"));
    emit changed();
}

// ---- Watching it ---------------------------------------------------------------------

void Vpns::readWireGuard()
{
    const tools::Ran r = tools::run(QStringLiteral("/usr/bin/wg"), {QStringLiteral("show"), kWgIf, QStringLiteral("dump")}, {}, 3000);
    if (!r.ok) {
        if (m_state == QLatin1String("on")) setState(QStringLiteral("trying"));
        return;
    }
    const QList<QByteArray> lines = r.out.split('\n');
    if (lines.size() < 2) return;
    const QList<QByteArray> peer = lines[1].split('\t');
    if (peer.size() < 8) return;
    m_lastHandshake = peer[4].toLongLong();
    m_rx = peer[5].toLongLong();
    m_tx = peer[6].toLongLong();
    const qint64 ago = m_lastHandshake > 0 ? tools::now() - m_lastHandshake : -1;
    if (ago >= 0 && ago < kStale) setState(QStringLiteral("on"));
    else if (m_state == QLatin1String("on")) setState(QStringLiteral("trying"));
    else if (m_state == QLatin1String("connecting") && tools::now() - m_since > 30)
        setState(QStringLiteral("trying"), tr("The VPN’s server isn’t answering."));
}

void Vpns::readOthers()
{
    QJsonArray out;
    bool tailscale = false;
    const QDir sys(QStringLiteral("/sys/class/net"));
    // Where the internet goes now (rules and all). Asked only once there's a
    // tunnel to compare it with: this look comes every few seconds, and starting
    // a program each time cost an idle laptop for nothing (18 Dec 2026)
    std::optional<QString> way;
    const auto via = [&way] {
        if (!way) {
            const tools::Ran route = tools::run(QStringLiteral("/usr/sbin/ip"), {QStringLiteral("-j"), QStringLiteral("route"), QStringLiteral("get"), QStringLiteral("1.1.1.1")}, {}, 2000);
            way = route.ok ? QJsonDocument::fromJson(route.out).array().first().toObject().value(QLatin1String("dev")).toString() : QString();
        }
        return *way;
    };
    for (const QString &n : sys.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System)) {
        if (n == QLatin1String("lo") || n == kWgIf || n == kTunIf) continue;
        const bool tun = QFileInfo::exists(sys.filePath(n + QStringLiteral("/tun_flags")));
        const bool none = tools::readLine(sys.filePath(n + QStringLiteral("/type"))) == QLatin1String("65534");
        if (!tun && !none) continue;
        QString program = tr("A VPN app");
        if (n.startsWith(QLatin1String("tailscale"))) { program = QStringLiteral("Tailscale"); tailscale = true; }
        else if (n.startsWith(QLatin1String("zt"))) program = QStringLiteral("ZeroTier");
        else if (n.startsWith(QLatin1String("wt"))) program = QStringLiteral("NetBird");
        else if (n.startsWith(QLatin1String("nebula"))) program = QStringLiteral("Nebula");
        else if (n.startsWith(QLatin1String("wg"))) program = tr("WireGuard, set up by another program");
        else if (n.startsWith(QLatin1String("tun"))) program = tr("A VPN app (OpenVPN or similar)");
        const QString state = tools::readLine(sys.filePath(n + QStringLiteral("/operstate")));
        QJsonArray addresses;
        for (const QNetworkAddressEntry &e : QNetworkInterface::interfaceFromName(n).addressEntries())
            if (!e.ip().isLinkLocal()) addresses << e.ip().toString();
        const auto bytes = tools::ifaceBytes(n);
        out << QJsonObject{{"iface", n}, {"program", program}, {"up", state == QLatin1String("up") || state == QLatin1String("unknown")},
                           {"all", n == via()}, {"addresses", addresses}, {"rx", bytes.first}, {"tx", bytes.second}};
    }
    if (out != m_others) { m_others = out; emit changed(); }
    if (tailscale != m_tailscale) { m_tailscale = tailscale; if (m_killOn) { m_killShape.clear(); applyKillSwitch(); } }
}

void Vpns::openManagement()
{
    if (m_active.isEmpty()) return;
    const QString path = kRun + QStringLiteral("/vpn-%1.mgmt").arg(m_active);
    if (!QFile::exists(path)) {
        // OpenVPN makes it as it starts
        QTimer::singleShot(500, this, [this] { openManagement(); });
        return;
    }
    m_mgmt.connectToServer(path);
    if (!m_mgmt.waitForConnected(2000)) {
        QTimer::singleShot(1000, this, [this] { openManagement(); });
        return;
    }
    sendManagement("state on");
    sendManagement("bytecount 5");
    sendManagement("hold release");
}

void Vpns::sendManagement(const QByteArray &cmd)
{
    if (m_mgmt.state() == QLocalSocket::ConnectedState) m_mgmt.write(cmd + '\n');
}

void Vpns::managementLine(const QByteArray &line)
{
    const Profile *p = find(m_active);
    if (!p) return;
    if (line.startsWith(">HOLD:")) {
        sendManagement("hold release");
    } else if (line.startsWith(">PASSWORD:Need 'Auth'")) {
        // Ask the person at the computer (the shell draws it)
        m_askId = QUuid::createUuid().toString(QUuid::Id128);
        m_askKind = QStringLiteral("auth");
        QString code = p->challenge;
        const int sc = line.indexOf("SC:");
        if (sc >= 0) code = QString::fromUtf8(line.mid(sc + 3)).section(u',', 1);
        setState(QStringLiteral("signin"));
        emit ask(m_askId, QJsonObject{{"kind", "vpn-signin"}, {"vpn", p->id}, {"name", p->name}, {"server", p->server},
                                      {"code", code}, {"again", m_wrong}});
        emit changed();
    } else if (line.startsWith(">PASSWORD:Verification Failed")) {
        m_wrong = true;
        emit logged(QStringLiteral("vpn"), tr("%1 didn’t accept the sign-in").arg(p->name));
    } else if (line.startsWith(">STATE:")) {
        const QList<QByteArray> f = line.mid(7).split(',');
        const QByteArray what = f.value(1);
        if (what == "CONNECTED") {
            m_error.clear();
            m_wrong = false;
            // What the server pushed: everything through the tunnel, or some addresses
            Profile *pp = find(m_active);
            if (pp && pp->allowedIps.isEmpty()) {
                const tools::Ran route = tools::run(QStringLiteral("/usr/sbin/ip"), {QStringLiteral("-j"), QStringLiteral("route"), QStringLiteral("get"), QStringLiteral("1.1.1.1")}, {}, 2000);
                const bool all = QJsonDocument::fromJson(route.out).array().first().toObject().value(QLatin1String("dev")).toString() == kTunIf;
                pp->allowedIps = all ? QStringList{QStringLiteral("0.0.0.0/0"), QStringLiteral("::/0")} : QStringList{QStringLiteral("pushed")};
                if (all && pp->killSwitch == QLatin1String("never")) pp->killSwitch = QStringLiteral("drop");
                save();
                applyKillSwitch();
            }
            setState(QStringLiteral("on"));
        }
        else if (what == "RECONNECTING") setState(m_state == QLatin1String("on") ? QStringLiteral("trying") : QStringLiteral("connecting"));
        else if (what == "EXITING") setState(QStringLiteral("failed"), tr("OpenVPN stopped: %1").arg(QString::fromUtf8(f.value(2))));
    } else if (line.startsWith(">BYTECOUNT:")) {
        const QList<QByteArray> f = line.mid(11).split(',');
        m_rx = f.value(0).toLongLong();
        m_tx = f.value(1).toLongLong();
    } else if (line.startsWith(">FATAL:")) {
        setState(QStringLiteral("failed"), QString::fromUtf8(line.mid(7)));
    }
}

void Vpns::answer(const QString &askId, const QJsonObject &o)
{
    if (askId != m_askId || m_askId.isEmpty()) return;
    emit askDone(m_askId);
    m_askId.clear();
    if (o.value(QLatin1String("cancel")).toBool()) {
        disconnect();
        return;
    }
    const Profile *p = find(m_active);
    // One line each: a line break would be another command to OpenVPN
    const QString user = oneLine(o.value(QLatin1String("user")).toString()), pass = oneLine(o.value(QLatin1String("password")).toString());
    sendManagement("username \"Auth\" " + quoted(user));
    if (p && !p->challenge.isEmpty())
        sendManagement("password \"Auth\" " + quoted(QStringLiteral("SCRV1:%1:%2").arg(QString::fromLatin1(pass.toUtf8().toBase64()),
                                                                                     QString::fromLatin1(oneLine(o.value(QLatin1String("code")).toString()).toUtf8().toBase64()))));
    else
        sendManagement("password \"Auth\" " + quoted(pass));
    m_error.clear();
    m_wrong = false;
    setState(QStringLiteral("connecting"));
}

const Vpns::Profile *Vpns::wholeOne() const
{
    const Profile *one = nullptr;
    for (const Profile &p : m_list)
        if (p.all() && (!one || p.id == m_lastUsed)) one = &p;
    return one;
}

int Vpns::wholeOnes() const
{
    return int(std::count_if(m_list.begin(), m_list.end(), [](const Profile &p) { return p.all(); }));
}

void Vpns::setOpenFirst(bool on, bool openWifi)
{
    if (on == m_openFirst && openWifi == m_openWifi) return;
    m_openFirst = on;
    m_openWifi = openWifi;
    applyKillSwitch();
    // It goes on by itself there; turned off by hand on this network, it stays off (and so does everything else)
    if (on && openWifi && m_active.isEmpty() && m_offOn.isEmpty())
        if (const Profile *p = wholeOne()) connectTo(p->id);
}

void Vpns::tick(const QString &network)
{
    ++m_ticks;
    // A VPN set to start with this network (or any), when the network changes
    if (m_ticks % 5 == 1) readOthers();
    if (network != m_network) {
        m_network = network;
        if (network != m_offOn) m_offOn.clear();
        if (m_active.isEmpty() && network != QLatin1String("none") && m_offOn.isEmpty()) {
            for (const Profile &p : m_list)
                if (p.startWith == QLatin1String("any") || (!p.startWith.isEmpty() && p.startWith == network)) { connectTo(p.id); break; }
        }
    }
    if (m_active.isEmpty()) return;
    const Profile *p = find(m_active);
    if (!p) return;
    if (p->kind == QLatin1String("wireguard") && m_ticks % 2 == 0) readWireGuard();
    if (p->kind == QLatin1String("wireguard") && p->pq) m_pq.tick();
    // Ten minutes of what went through, in 30-second steps
    const QString iface = tunnelIface();
    const auto bytes = tools::ifaceBytes(iface);
    if (tools::now() - m_histAt >= 30) {
        if (m_histRx >= 0) {
            m_rxHist.append(qMax<qint64>(0, bytes.first - m_histRx));
            m_txHist.append(qMax<qint64>(0, bytes.second - m_histTx));
            while (m_rxHist.size() > 20) m_rxHist.removeFirst();
            while (m_txHist.size() > 20) m_txHist.removeFirst();
            emit changed();
        }
        m_histRx = bytes.first;
        m_histTx = bytes.second;
        m_histAt = tools::now();
    }
    if (p->kind == QLatin1String("wireguard")) { m_rx = bytes.first; m_tx = bytes.second; }
    // The names servers and domains the tunnel has now (systemd-resolved)
    if (m_state == QLatin1String("on") && m_ticks % 5 == 3) {
        auto words = [&iface](const QString &what) {
            const tools::Ran r = tools::run(QStringLiteral("/usr/bin/resolvectl"), {what, iface}, {}, 2000);
            const QString out = QString::fromUtf8(r.out).trimmed();   // "Link 11 (tunfx): 10.30.0.1 fd00::1"
            const int at = out.indexOf(QLatin1String("): "));
            return at < 0 ? QStringList() : out.mid(at + 3).split(u' ', Qt::SkipEmptyParts);
        };
        const QStringList dns = words(QStringLiteral("dns")), domains = words(QStringLiteral("domain"));
        if (dns != m_liveDns || domains != m_liveDomains) { m_liveDns = dns; m_liveDomains = domains; emit changed(); }
    }
}

QJsonObject Vpns::status() const
{
    QJsonArray list;
    for (const Profile &p : m_list) list << describe(p);
    const qint64 ago = m_lastHandshake > 0 ? tools::now() - m_lastHandshake : -1;
    const bool blocked = m_killOn && m_state != QLatin1String("on");
    // The post-quantum keys of the VPN on now, and whether WireGuard itself still answers
    QJsonObject pqLive{{"state", "off"}};
    for (const Profile &p : m_list)
        if (p.id == m_active && p.kind == QLatin1String("wireguard") && p.pq) {
            pqLive = m_pq.live();
            pqLive.insert(QStringLiteral("wgAnswers"), ago >= 0 && ago < kStale);
        }
    return QJsonObject{{"state", m_active.isEmpty() ? (m_killOn ? QStringLiteral("blocked") : QStringLiteral("off")) : m_state},
                       {"active", m_active}, {"error", m_wrong ? tr("The user name or password wasn’t accepted.") : m_error},
                       {"since", m_since}, {"handshakeAgo", ago}, {"rx", m_rx}, {"tx", m_tx}, {"rxHist", m_rxHist}, {"txHist", m_txHist},
                       {"killSwitch", m_killOn}, {"blocked", blocked}, {"iface", tunnelIface()}, {"asking", m_askId}, {"lastUsed", m_lastUsed}, {"list", list},
                       {"liveDns", QJsonArray::fromStringList(m_liveDns)}, {"liveDomains", QJsonArray::fromStringList(m_liveDomains)},
                       {"others", m_others}, {"pqLive", pqLive}};
}

// ---- Post-quantum keys (Rosenpass) ------------------------------------------------------

Rosenpass::Choice Vpns::pqChoice(const Profile &p) const
{
    Rosenpass::Choice c;
    c.on = p.pq;
    c.mode = p.pqMode;
    c.server = p.pqServer;
    c.port = p.pqPort;
    return c;
}

void Vpns::startPq(Profile &p)
{
    // Its server, by address (names may already be held by the kill switch)
    QString ip = p.endpointIp;
    if (!p.pqServer.isEmpty()) {
        const QString fresh = lookUp(p.pqServer);
        if (!fresh.isEmpty()) p.pqIp = fresh;
        ip = p.pqIp;
    }
    const QString why = m_pq.start(p.id, p.name, pqChoice(p), ip, p.serverKey);
    if (!why.isEmpty()) emit logged(QStringLiteral("vpn"), why);
}

QString Vpns::pqKeys(const QString &id, bool again)
{
    const Profile *p = find(id);
    if (!p || p->kind != QLatin1String("wireguard")) return tr("Post-quantum keys are for WireGuard VPNs.");
    return m_pq.makeKeys(id, again);
}

QByteArray Vpns::pqPublic(const QString &id) const { return m_pq.publicKey(id); }

QString Vpns::pqPeer(const QString &id, const QByteArray &key)
{
    Profile *p = find(id);
    if (!p || p->kind != QLatin1String("wireguard")) return tr("Post-quantum keys are for WireGuard VPNs.");
    return m_pq.setPeer(id, key);
}

void Vpns::pqRetry() { m_pq.retry(); }

bool Vpns::fullTunnelOn() const
{
    for (const Profile &p : m_list)
        if (p.id == m_active) return p.all();
    return false;
}

QString Vpns::activeName() const
{
    for (const Profile &p : m_list)
        if (p.id == m_active) return p.name;
    return {};
}

void Vpns::setExitNode(bool on, bool local, bool kill)
{
    if (on == m_exitOn && local == m_exitLocal && kill == m_exitKill) return;
    m_exitOn = on;
    m_exitLocal = local;
    m_exitKill = kill;
    applyKillSwitch();
}
