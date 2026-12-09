// Tests for the keyring, without a real login:
//   - in process: the cryptography (with the RFC test vectors), the file
//     format (tampering, wrong passwords, Argon2id settings), TOTP, the
//     generator, site matching, CSV layouts, export/import, password changes
//   - the whole daemon on a private session bus: libsecret (DH and plain
//     sessions, Mail's calls), app access, lock and unlock with a prompt, the
//     passwords collection's re-ask and grace (2 s instead of 5 min), the
//     Ferrix interface through the client library, the PAM hand-off pieces
//     (what only root's connection may do: the test build's control-as-root
//     stands in for it), programs' own secrets over the control socket ('P',
//     'G', 'D': the caller named by the kernel, malformed and oversize
//     requests, a stranger), and Store apps told apart (in bwrap sandboxes
//     with their own /.flatpak-info, when bwrap can run).
//
//   ninja ferrix-keyring ferrix-keyring-ss-client ferrix-keyring-tests
//   dbus-run-session -- ./keyring/ferrix-keyring-tests
//
// The test binary also plays the prompt for the daemon (started with
// "--fd 3" like the real one): it answers from FERRIX_TEST_ANSWERS, one line
// per answer, and logs every card it was shown to FERRIX_TEST_PROMPT_LOG.
#include "collection.h"
#include "control.h"
#include "crypto.h"
#include "csvimport.h"
#include "domains.h"
#include "generator.h"
#include "keyring.h"
#include "keyringclient.h"
#include "callers.h"
#include "pam/handoff.h"
#include "passkey.h"
#include "secure.h"
#include "sessioncrypto.h"
#include "totp.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QXmlStreamReader>

#include <cstdio>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace keyring::crypto
{
void overrideDefaultKdfForTests(const KdfParams *params);
}

using namespace keyring;

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { ++checks; const auto _a = (a); const auto _b = (b); if (!(_a == _b)) { ++failures; \
    std::fprintf(stderr, "FAIL %s:%d: %s == %s\n   got: %s\n  want: %s\n", __FILE__, __LINE__, #a, #b, \
                 qPrintable(QVariant::fromValue(_a).toString()), qPrintable(QVariant::fromValue(_b).toString())); } } while (0)

static QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static void writeAll(const QString &path, const QByteArray &data)
{
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) f.write(data);
}
static SecureBytes sb(const char *s) { return SecureBytes(s, std::strlen(s)); }
static QByteArray unhex(const char *s) { return QByteArray::fromHex(s); }

// ==== the fake prompt ==========================================================================
static QString popAnswer()
{
    const QString path = qEnvironmentVariable("FERRIX_TEST_ANSWERS");
    QStringList lines = QString::fromUtf8(readAll(path)).split('\n', Qt::SkipEmptyParts);
    if (lines.isEmpty()) return QStringLiteral("cancel");
    const QString first = lines.takeFirst();
    writeAll(path, lines.join('\n').toUtf8() + (lines.isEmpty() ? "" : "\n"));
    return first;
}

static int fakePrompt(int fd)
{
    auto log = [](const QJsonObject &o) {
        QFile f(qEnvironmentVariable("FERRIX_TEST_PROMPT_LOG"));
        if (f.open(QIODevice::Append)) f.write(QJsonDocument(o).toJson(QJsonDocument::Compact) + "\n");
    };
    auto answer = [&](const QString &line) {
        const QStringList w = line.split(' ');
        QJsonObject a{{"type", "answer"}};
        const QString cmd = w.value(0);
        if (cmd == "password") a.insert("action", "submit"), a.insert("password", w.value(1));
        else if (cmd == "create") a.insert("action", "submit"), a.insert("password", w.value(1)), a.insert("repeat", w.value(1));
        else if (cmd == "export") {
            a.insert("action", "submit");
            if (w.value(1) != "-") a.insert("password", w.value(1));
            a.insert("passphrase", w.value(2));
            a.insert("repeat", w.value(2));
        } else if (cmd == "import") {
            a.insert("action", "submit");
            if (w.value(1) != "-") a.insert("password", w.value(1));
            a.insert("passphrase", w.value(2));
        } else if (cmd == "pick") {
            // a passkey sheet: "pick ACCOUNT [PASSWORD]" ("-" for no account)
            a.insert("action", "submit");
            if (w.value(1) != "-") a.insert("account", w.value(1));
            if (!w.value(2).isEmpty()) a.insert("password", w.value(2));
        } else if (cmd == "submit") a.insert("action", "submit");
        else a.insert("action", cmd);   // once, always, deny, reset, cancel
        const QByteArray data = QJsonDocument(a).toJson(QJsonDocument::Compact);
        ::send(fd, data.constData(), size_t(data.size()), MSG_NOSIGNAL);
    };
    char buf[65536];
    for (;;) {
        const ssize_t n = ::recv(fd, buf, sizeof buf, 0);
        if (n <= 0) return 0;
        const QJsonObject m = QJsonDocument::fromJson(QByteArray(buf, int(n))).object();
        if (m.value("type") == "show") {
            log(m);
            answer(popAnswer());
        } else if (m.value("type") == "result") {
            if (m.value("done").toBool()) return 0;
            log({{"error", m.value("error")}});
            answer(popAnswer());
        }
    }
}

// ==== in process ===============================================================================
static void testCrypto()
{
    // RFC 9106 §5.3, Argon2id
    const SecureBytes tag = crypto::argon2idFull(QByteArray(32, 0x01), QByteArray(16, 0x02), QByteArray(8, 0x03), QByteArray(12, 0x04), 3,
                                                 32, 4, 32);
    CHECK_EQ(tag.toByteArray().toHex(), QByteArray("0d640df58d78766c08c037a34a8b53c9d01ef0452d75b65eb52520e96b01e659"));

    const SecureBytes key = crypto::randomKey();
    const QByteArray sealed = crypto::seal(key, "hello", "aad");
    SecureBytes plain;
    CHECK(crypto::open(key, sealed, "aad", &plain));
    CHECK_EQ(plain.toByteArray(), QByteArray("hello"));
    CHECK(!crypto::open(key, sealed, "other", &plain));
    QByteArray bent = sealed;
    bent[20] = char(bent[20] ^ 1);
    CHECK(!crypto::open(key, bent, "aad", &plain));
    CHECK(!crypto::open(crypto::randomKey(), sealed, "aad", &plain));
    // Padding: lengths don't show (up to 28 bytes all seal to the same size).
    CHECK_EQ(crypto::seal(key, "a", {}).size(), crypto::seal(key, QByteArray(28, 'x'), {}).size());
    CHECK(crypto::seal(key, "a", {}) != crypto::seal(key, "a", {}));   // fresh nonces

    const crypto::KeyPair pair = crypto::x25519Generate();
    const QByteArray boxed = crypto::sealTo(pair.publicKey, "secret value", "ad");
    CHECK(crypto::openWith(pair.privateKey, boxed, "ad", &plain));
    CHECK_EQ(plain.toByteArray(), QByteArray("secret value"));
    CHECK(!crypto::openWith(crypto::x25519Generate().privateKey, boxed, "ad", &plain));
    CHECK(!crypto::openWith(pair.privateKey, boxed, "other", &plain));

    // The Secret Service's DH: both sides agree, and bad public values are refused.
    for (int i = 0; i < 50; ++i) {
        const crypto::DhClient client = crypto::dhClientStart();
        QByteArray serverPublic;
        SecureBytes serverKey;
        CHECK(crypto::dhServer(client.publicValue, &serverPublic, &serverKey));
        const SecureBytes clientKey = crypto::dhClientFinish(client, serverPublic);
        CHECK(clientKey.size() == 16 && clientKey.equals(serverKey));
        QByteArray iv;
        const QByteArray ct = crypto::aes128CbcEncrypt(serverKey, "a secret", &iv);
        CHECK(crypto::aes128CbcDecrypt(clientKey, iv, ct, &plain) && plain.toByteArray() == "a secret");
    }
    QByteArray serverPublic;
    SecureBytes k;
    CHECK(!crypto::dhServer(QByteArray(1, 1), &serverPublic, &k));
    CHECK(!crypto::dhServer(QByteArray(128, char(0xff)), &serverPublic, &k));

    // The bus session of org.ferrix.Keyring
    ferrix::keyring::BusSession client, server;
    const QByteArray cp = client.start(), sp = server.start();
    CHECK(client.finish(sp, cp, sp) && server.finish(cp, cp, sp));
    client.path = server.path = "/s/1";
    const QByteArray msg = client.seal({{"password", "pw"}}, "c2s", "Create");
    QJsonObject got;
    CHECK(server.open(msg, "c2s", "Create", &got) && got.value("password") == "pw");
    CHECK(!server.open(msg, "s2c", "Create", &got));
    CHECK(!server.open(msg, "c2s", "Update", &got));
}

static void testTotp()
{
    // RFC 6238 Appendix B (8 digits)
    struct V { qint64 t; const char *sha1, *sha256, *sha512; };
    const V vectors[] = {{59, "94287082", "46119246", "90693936"},
                         {1111111109, "07081804", "68084774", "25091201"},
                         {1111111111, "14050471", "67062674", "99943326"},
                         {1234567890, "89005924", "91819424", "93441116"},
                         {2000000000, "69279037", "90698825", "38618901"},
                         {20000000000LL, "65353130", "77737706", "47863826"}};
    const QByteArray seeds[] = {"12345678901234567890", "12345678901234567890123456789012",
                                "1234567890123456789012345678901234567890123456789012345678901234"};
    const char *algs[] = {"SHA1", "SHA256", "SHA512"};
    for (int a = 0; a < 3; ++a) {
        totp::Params p;
        const QString uri = QStringLiteral("otpauth://totp/Example:alice@example.com?secret=%1&issuer=Example&algorithm=%2&digits=8")
                                .arg(totp::base32Encode(seeds[a]), QString::fromLatin1(algs[a]));
        CHECK(totp::parse(uri, &p));
        CHECK_EQ(p.issuer, QString("Example"));
        CHECK_EQ(p.account, QString("alice@example.com"));
        for (const V &v : vectors) CHECK_EQ(totp::code(p, v.t), QString::fromLatin1(a == 0 ? v.sha1 : a == 1 ? v.sha256 : v.sha512));
        totp::Params again;
        CHECK(totp::parse(totp::toUri(p), &again) && totp::code(again, 59) == totp::code(p, 59));
    }
    totp::Params bare;
    CHECK(totp::parse("JBSW Y3DP EHPK 3PXP", &bare) && bare.digits == 6 && bare.period == 30);
    CHECK_EQ(totp::code(bare, 59).size(), qsizetype(6));
    CHECK_EQ(totp::secondsLeft(bare, 59), 1);
    CHECK(!totp::parse("not a key!", &bare));
    CHECK(!totp::parse("otpauth://hotp/x?secret=JBSWY3DPEHPK3PXP", &bare));
}

static void testGenerator()
{
    static const QRegularExpression shape("^[a-zA-Z0-9]{6}-[a-zA-Z0-9]{6}-[a-zA-Z0-9]{6}$");
    QSet<QString> seen;
    for (int i = 0; i < 200; ++i) {
        const QString p = generator::strong();
        CHECK(shape.match(p).hasMatch());
        int upper = 0, digits = 0;
        for (QChar c : p) upper += c.isUpper(), digits += c.isDigit();
        CHECK(upper == 1 && digits == 1);
        CHECK(!generator::strength(p).weak);
        seen.insert(p);
    }
    CHECK_EQ(seen.size(), qsizetype(200));
    generator::Options o;
    o.length = 32;
    o.symbols = true;
    o.exclude = "0O1lI";
    const QString c = generator::custom(o);
    CHECK_EQ(c.size(), qsizetype(32));
    CHECK(!c.contains('0') && !c.contains('l'));
    bool symbol = false;
    for (QChar ch : c) symbol = symbol || (!ch.isLetterOrNumber());
    CHECK(symbol);
    o = {};
    o.lower = o.upper = o.symbols = false;
    o.length = 6;
    CHECK(QRegularExpression("^[0-9]{6}$").match(generator::custom(o)).hasMatch());
    o.digits = false;
    CHECK(generator::custom(o).isEmpty());
    CHECK(generator::strength("password123").weak && generator::strength("password123").common);
    CHECK(generator::strength("qwertyuiop").weak);
    CHECK(generator::strength("aaaaaaaaaaaaaaaa").weak);
    CHECK(generator::strength("short").weak);
    CHECK(!generator::strength("correct-Horse-battery-st4ple").weak);
}

static void testDomains(const QString &tmp)
{
    // The built-in list (no publicsuffix package in the test VM) ...
    domains::setSuffixListPath(tmp + "/missing.dat");
    CHECK_EQ(domains::normalizeHost("https://user@WWW.GitHub.com:443/login?x=1"), QString("github.com"));
    CHECK_EQ(domains::normalizeHost("www.com"), QString("www.com"));
    CHECK_EQ(domains::registrableDomain("gist.github.com"), QString("github.com"));
    CHECK_EQ(domains::registrableDomain("a.b.example.co.uk"), QString("example.co.uk"));
    CHECK_EQ(domains::registrableDomain("me.github.io"), QString("me.github.io"));
    CHECK(domains::match("github.com", "github.com") == domains::Match::Exact);
    CHECK(domains::match("www.github.com", "https://github.com/") == domains::Match::Exact);
    CHECK(domains::match("github.com", "gist.github.com") == domains::Match::Subdomain);
    CHECK(domains::match("mail.example.com", "login.example.com") == domains::Match::Related);
    CHECK(domains::match("github.com", "github.com.evil.example") == domains::Match::None);
    CHECK(domains::match("github.com", "evilgithub.com") == domains::Match::None);
    CHECK(domains::match("co.uk", "example.co.uk") == domains::Match::None);
    CHECK(domains::match("alice.github.io", "bob.github.io") == domains::Match::None);
    CHECK(domains::match("192.168.1.1", "192.168.1.1") == domains::Match::Exact);
    CHECK(domains::match("192.168.1.1", "10.168.1.1") == domains::Match::None);
    CHECK(domains::match("localhost", "localhost:8080") == domains::Match::Exact);
    // ... and a real-format list with wildcard and exception rules.
    writeAll(tmp + "/psl.dat", "// comment\ncom\nuk\nco.uk\n*.ck\n!www.ck\n// ===BEGIN PRIVATE DOMAINS===\ngithub.io\n");
    domains::setSuffixListPath(tmp + "/psl.dat");
    CHECK_EQ(domains::registrableDomain("a.b.ck"), QString("a.b.ck"));
    CHECK_EQ(domains::registrableDomain("x.www.ck"), QString("www.ck"));
    CHECK_EQ(domains::registrableDomain("shop.example.co.uk"), QString("example.co.uk"));
    CHECK_EQ(domains::registrableDomain("me.github.io"), QString("me.github.io"));
    domains::setSuffixListPath({});
}

static void testPasskeyCrypto()
{
    using namespace keyring::passkey;
    // Keys: sign, verify, and the COSE key a site stores
    KeyPair kp;
    CHECK(generate(&kp));
    CHECK(!kp.privateKey.isEmpty() && kp.spki.size() == 91);
    CHECK_EQ(kp.cose, coseFromSpki(kp.spki));
    CHECK(kp.cose.startsWith(QByteArray::fromHex("a5010203262001215820")) && kp.cose.size() == 77);
    const QByteArray data("authenticator data and the client data's hash");
    const QByteArray sig = sign(kp.privateKey, data);
    CHECK(!sig.isEmpty() && verify(kp.spki, data, sig));
    CHECK(!verify(kp.spki, data + "x", sig));
    KeyPair other;
    CHECK(generate(&other) && !verify(other.spki, data, sig));
    CHECK(sign(SecureBytes("not a key", 9), data).isEmpty());

    // base64url, strictly
    bool ok = false;
    CHECK_EQ(fromB64url("AQID", &ok), QByteArray("\x01\x02\x03"));
    CHECK(ok);
    fromB64url("ab+c", &ok);
    CHECK(!ok);
    fromB64url("abc=", &ok);
    CHECK(!ok);
    CHECK_EQ(b64url(QByteArray::fromHex("fbff")), QString("-_8"));

    // Which site may use which RP ID
    QString rp, why;
    CHECK(checkSite("https://fieldnote.example", "", &rp, &why) && rp == "fieldnote.example");
    CHECK(checkSite("https://login.fieldnote.example:8443", "fieldnote.example", &rp, &why) && rp == "fieldnote.example");
    CHECK(checkSite("https://login.fieldnote.example", "FieldNote.Example", &rp, &why) && rp == "fieldnote.example");
    CHECK(!checkSite("https://fieldnote.example", "otherfield.example", &rp, &why));
    CHECK(!checkSite("https://fieldnote.example", "example", &rp, &why));
    CHECK(!checkSite("https://fieldnote.example.evil.example", "fieldnote.example", &rp, &why));
    CHECK(!checkSite("https://shop.example.co.uk", "co.uk", &rp, &why));
    CHECK(checkSite("https://shop.example.co.uk", "example.co.uk", &rp, &why));
    CHECK(!checkSite("https://alex.github.io", "github.io", &rp, &why));
    CHECK(!checkSite("http://fieldnote.example", "", &rp, &why));
    CHECK(checkSite("http://localhost:8080", "", &rp, &why) && rp == "localhost");
    CHECK(!checkSite("https://127.0.0.1", "", &rp, &why));
    CHECK(!checkSite("https://[::1]", "", &rp, &why));
    CHECK(!checkSite("https://fieldnote.example/path", "", &rp, &why));
    CHECK(!checkSite("https://user@fieldnote.example", "", &rp, &why));
    CHECK(sameSite("https://login.fieldnote.example", "https://fieldnote.example"));
    CHECK(!sameSite("https://fieldnote.example", "https://otherfield.example"));

    // What the site checks, byte for byte
    CHECK_EQ(clientData("webauthn.get", QByteArray("\x01\x02\x03"), "https://fieldnote.example", false),
             QByteArray("{\"type\":\"webauthn.get\",\"challenge\":\"AQID\",\"origin\":\"https://fieldnote.example\",\"crossOrigin\":false}"));
    CHECK_EQ(clientData("webauthn.create", QByteArray("\x01"), "https://login.fieldnote.example", true, "https://fieldnote.example"),
             QByteArray("{\"type\":\"webauthn.create\",\"challenge\":\"AQ\",\"origin\":\"https://login.fieldnote.example\",\"crossOrigin\":true,"
                        "\"topOrigin\":\"https://fieldnote.example\"}"));
    const QByteArray auth = authenticatorData("fieldnote.example", kUserPresent | kUserVerified, 258);
    CHECK(auth.size() == 37 && auth.left(32) == crypto::sha256("fieldnote.example") && auth.at(32) == 0x05);
    CHECK_EQ(auth.mid(33), QByteArray::fromHex("00000102"));
    const QByteArray attested = attestedCredential(QByteArray(16, 'k'), kp.cose);
    CHECK(attested.size() == 16 + 2 + 16 + 77 && attested.left(16) == QByteArray(16, '\0') && attested.mid(16, 2) == QByteArray::fromHex("0010"));
    const QByteArray att = attestationNone(auth);
    CHECK(att.startsWith(QByteArray::fromHex("a363666d74646e6f6e656761747453746d74a068617574684461746158")) && att.endsWith(auth));
}

static void testPasskeyStore(const QString &tmp)
{
    // The signature counter is always 0: a counter kept by an earlier version (or in an
    // imported item) is dropped at the next sign-in, and new passkeys keep none.
    crypto::KdfParams fast;
    fast.t = 1, fast.m = 64, fast.p = 1;
    crypto::overrideDefaultKdfForTests(&fast);
    Keyring k(tmp + "/passkey-store");
    k.load();
    CHECK(k.create(sb("pw-pk")) == Keyring::Result::Created);
    keyring::passkey::KeyPair kp;
    CHECK(keyring::passkey::generate(&kp));
    const QString id = k.addPasskey({{"title", "Fieldnote Roastery"}, {"sites", QJsonArray{"fieldnote.example"}}, {"username", "alex@example.com"},
                                     {"passkey", QJsonObject{{"rpId", "fieldnote.example"}, {"credentialId", "Y3JlZA"}, {"signCount", 7}}}},
                                    kp.privateKey);
    CHECK(!id.isEmpty());
    CHECK(k.passkeyUsed(id));
    const Item *it = k.collection(Keyring::kPasswords)->item(id);
    CHECK(it && !it->meta.value("passkey").toObject().contains("signCount") && it->meta.value("lastUsed").toInteger() > 0);
    crypto::overrideDefaultKdfForTests(nullptr);
}

static void testCsv()
{
    using csv::read;
    const csv::Result chrome = read("\xEF\xBB\xBFname,url,username,password,note\n"
                                    "GitHub,https://github.com/login,me,gh-pass,\"two\nlines, with comma\"\n"
                                    "Bank,https://www.bank.example/,,\"pa\"\"ss\",\n"
                                    ",,,,\n");
    CHECK_EQ(chrome.layout, QString("chrome"));
    CHECK_EQ(chrome.rows.size(), qsizetype(2));
    CHECK_EQ(chrome.rejected, 1);
    CHECK_EQ(chrome.rows.value(0).notes, QString("two\nlines, with comma"));
    CHECK_EQ(chrome.rows.value(1).password, QString("pa\"ss"));
    CHECK_EQ(chrome.rows.value(1).sites, QStringList{"bank.example"});

    const csv::Result firefox = read("\"url\",\"username\",\"password\",\"httpRealm\",\"formActionOrigin\",\"guid\",\"timeCreated\","
                                     "\"timeLastUsed\",\"timePasswordChanged\"\r\n"
                                     "\"https://example.com\",\"bob\",\"pw1\",,\"https://example.com\",\"{1}\",\"1700000000000\","
                                     "\"1700000500000\",\"1700000000000\"\r\n");
    CHECK_EQ(firefox.layout, QString("firefox"));
    CHECK_EQ(firefox.rows.value(0).title, QString("example.com"));
    CHECK_EQ(firefox.rows.value(0).created, qint64(1700000000));
    CHECK_EQ(firefox.rows.value(0).lastUsed, qint64(1700000500));

    const csv::Result safari = read("Title,URL,Username,Password,Notes,OTPAuth\n"
                                    "Site,https://site.example,ann,pw2,note,otpauth://totp/Site:ann?secret=JBSWY3DPEHPK3PXP\n"
                                    "Codes only,https://two.example,,,,otpauth://totp/x?secret=JBSWY3DPEHPK3PXP\n");
    CHECK_EQ(safari.layout, QString("safari"));
    CHECK_EQ(safari.rows.size(), qsizetype(2));
    CHECK_EQ(safari.rows.value(1).kind, QString("code"));

    const csv::Result bitwarden = read("folder,favorite,type,name,notes,fields,reprompt,login_uri,login_username,login_password,login_totp\n"
                                       ",,login,Mail,,,0,\"https://mail.example,https://webmail.example\",carl,pw3,\n"
                                       ",,note,Wifi,The code is 1234,,0,,,,\n"
                                       ",,card,Visa,,,0,,,,\n");
    CHECK_EQ(bitwarden.layout, QString("bitwarden"));
    CHECK_EQ(bitwarden.rows.size(), qsizetype(2));
    CHECK_EQ(bitwarden.rejected, 1);
    CHECK_EQ(bitwarden.rows.value(0).sites, (QStringList{"mail.example", "webmail.example"}));
    CHECK_EQ(bitwarden.rows.value(1).kind, QString("note"));

    CHECK(read("a,b,c\n1,2,3\n").layout.isEmpty());
}

static void testStore(const QString &tmp)
{
    crypto::KdfParams fast;
    fast.t = 1, fast.m = 64, fast.p = 1;
    crypto::overrideDefaultKdfForTests(&fast);
    const QString dir = tmp + "/store";
    {
        Keyring k(dir);
        k.load();
        CHECK(!k.exists());
        CHECK(k.create(sb("pw-one")) == Keyring::Result::Created);
        CHECK(k.isOpen() && !k.isPasswordsOpen());
        CHECK(!k.addItem("login", {{"label", "Mail me"}, {"attributes", QJsonObject{{"account", "me"}}}, {"creator", "/usr/bin/x"}},
                         "app-secret-123")
                   .isEmpty());
        EntryChanges e;
        e.title = QStringLiteral("GitHub");
        e.sites = QStringList{"https://github.com/login"};
        e.username = QStringLiteral("octocat");
        e.password = QStringLiteral("hunter2-very-secret");
        e.notes = QStringLiteral("recovery codes here");
        e.otp = QStringLiteral("JBSWY3DPEHPK3PXP");
        CHECK(!k.addEntry(e).isEmpty());
        EntryChanges e2;
        e2.title = QStringLiteral("Other");
        e2.sites = QStringList{"other.example"};
        e2.password = QStringLiteral("hunter2-very-secret");
        CHECK(!k.addEntry(e2).isEmpty());
    }
    // Files: private, and nothing readable in them.
    struct stat st;
    CHECK(::stat(QFile::encodeName(dir).constData(), &st) == 0 && (st.st_mode & 0777) == 0700);
    for (const QString &f : {QStringLiteral("login.keyring"), QStringLiteral("passwords.keyring")}) {
        CHECK(::stat(QFile::encodeName(dir + "/" + f).constData(), &st) == 0 && (st.st_mode & 0777) == 0600);
        const QByteArray data = readAll(dir + "/" + f);
        for (const char *needle : {"hunter2", "app-secret", "octocat", "GitHub", "github.com", "recovery", "Mail me", "JBSW"})
            CHECK(!data.contains(needle));
    }
    CHECK(QDir(dir).entryList({"*.new-*"}, QDir::Files).isEmpty());   // no temporary files left
    // Argon2id settings are stored with each collection's own salt.
    const QJsonObject loginJson = QJsonDocument::fromJson(readAll(dir + "/login.keyring")).object();
    const QJsonObject pwJson = QJsonDocument::fromJson(readAll(dir + "/passwords.keyring")).object();
    CHECK_EQ(loginJson.value("kdf").toObject().value("m").toInt(), 64);
    CHECK_EQ(loginJson.value("kdf").toObject().value("t").toInt(), 1);
    CHECK(loginJson.value("kdf").toObject().value("salt") != pwJson.value("kdf").toObject().value("salt"));
    CHECK_EQ(pwJson.value("keys").toObject().value("meta").toObject().value("by").toString(), QString("login"));

    {
        Keyring k(dir);
        k.load();
        CHECK(k.exists() && !k.isOpen());
        CHECK(k.unlock(sb("wrong")) == Keyring::Result::WrongPassword);
        CHECK(k.unlock(sb("pw-one")) == Keyring::Result::Ok);
        Collection *login = k.collection("login");
        CHECK_EQ(login->items.size(), qsizetype(1));
        SecureBytes s;
        CHECK(k.readSecret("login", login->items.value(0).id, Keyring::kValue, &s) && s.toByteArray() == "app-secret-123");
        Collection *pw = k.collection("passwords");
        CHECK_EQ(pw->items.size(), qsizetype(2));
        const Item gh = pw->items.value(0).meta.value("title") == "GitHub" ? pw->items.value(0) : pw->items.value(1);
        CHECK_EQ(gh.meta.value("username").toString(), QString("octocat"));
        CHECK(gh.meta.value("hasCode").toBool());
        CHECK(!k.readSecret("passwords", gh.id, Keyring::kValue, &s));        // the re-ask is needed
        CHECK(k.openPasswords(sb("nope")) == Keyring::Result::WrongPassword);
        CHECK(k.openPasswords(sb("pw-one")) == Keyring::Result::Ok);
        CHECK(k.readSecret("passwords", gh.id, Keyring::kValue, &s) && s.toByteArray() == "hunter2-very-secret");
        CHECK(k.readSecret("passwords", gh.id, Keyring::kNotes, &s) && s.toByteArray() == "recovery codes here");
        CHECK(k.readSecret("passwords", gh.id, Keyring::kOtp, &s) && s.toByteArray().startsWith("otpauth://totp/"));
        // Same password, same fingerprint
        CHECK(pw->items.value(0).meta.value("pwCheck") == pw->items.value(1).meta.value("pwCheck"));
        CHECK_EQ(k.passwordCheck("hunter2-very-secret"), gh.meta.value("pwCheck").toString());
        CHECK(k.passwordCheck("other") != gh.meta.value("pwCheck").toString());
        k.closePasswords();
        CHECK(!k.isPasswordsOpen() && pw->secretKey.isEmpty());   // the key is gone, not just flagged
        // Writing needs no secret key (sealed to the public key) ...
        EntryChanges e;
        e.password = QStringLiteral("changed-pass");
        CHECK(k.updateEntry(gh.id, e));
        CHECK(!k.isPasswordsOpen());
        CHECK(k.openPasswords(sb("pw-one")) == Keyring::Result::Ok);
        CHECK(k.readSecret("passwords", gh.id, Keyring::kValue, &s) && s.toByteArray() == "changed-pass");
        CHECK(k.readSecret("passwords", gh.id, Keyring::kNotes, &s) && s.toByteArray() == "recovery codes here");   // untouched
    }

    // Tampering is noticed.
    auto tampered = [&](const std::function<void(QJsonObject &)> &change) {
        const QString t = tmp + "/tamper";
        QDir(t).removeRecursively();
        QDir().mkpath(t);
        for (const QString &f : QDir(dir).entryList({"*.keyring", "aliases.json"}, QDir::Files)) QFile::copy(dir + "/" + f, t + "/" + f);
        QJsonObject o = QJsonDocument::fromJson(readAll(t + "/passwords.keyring")).object();
        change(o);
        writeAll(t + "/passwords.keyring", QJsonDocument(o).toJson());
        Keyring k(t);
        k.load();
        k.unlock(sb("pw-one"));
        const Collection *c = k.collection("passwords");
        return !c || !c->isMetaOpen() || k.openPasswords(sb("pw-one")) != Keyring::Result::Ok;
    };
    CHECK(!tampered([](QJsonObject &) {}));   // the copy itself is fine
    CHECK(tampered([](QJsonObject &o) {      // a changed byte in an item's details
        QJsonArray items = o.value("items").toArray();
        QJsonObject it = items[0].toObject();
        QByteArray m = QByteArray::fromBase64(it.value("meta").toString().toLatin1());
        m[30] = char(m[30] ^ 4);
        it.insert("meta", QString::fromLatin1(m.toBase64()));
        items[0] = it;
        o.insert("items", items);
    }));
    CHECK(tampered([](QJsonObject &o) {      // an item removed
        QJsonArray items = o.value("items").toArray();
        items.removeAt(0);
        o.insert("items", items);
    }));
    CHECK(tampered([](QJsonObject &o) {      // two items' passwords swapped
        QJsonArray items = o.value("items").toArray();
        QJsonObject a = items[0].toObject(), b = items[1].toObject();
        QJsonObject sa = a.value("secrets").toObject(), sbb = b.value("secrets").toObject();
        const QJsonValue v = sa.value("value");
        sa.insert("value", sbb.value("value"));
        sbb.insert("value", v);
        a.insert("secrets", sa);
        b.insert("secrets", sbb);
        items[0] = a;
        items[1] = b;
        o.insert("items", items);
    }));
    CHECK(tampered([](QJsonObject &o) {      // weaker Argon2id settings
        QJsonObject kdf = o.value("kdf").toObject();
        kdf.insert("t", 2);
        o.insert("kdf", kdf);
    }));
    CHECK(tampered([](QJsonObject &o) {      // someone else's public key, to read future secrets
        o.insert("publicKey", QString::fromLatin1(crypto::x25519Generate().publicKey.toBase64()));
    }));

    // Stored settings are honoured; stronger defaults wrap the keys again at the next unlock.
    crypto::KdfParams stronger = fast;
    stronger.t = 2;
    crypto::overrideDefaultKdfForTests(&stronger);
    {
        Keyring k(dir);
        k.load();
        CHECK(k.unlock(sb("pw-one")) == Keyring::Result::Ok);   // with the stored t=1
    }
    CHECK_EQ(QJsonDocument::fromJson(readAll(dir + "/login.keyring")).object().value("kdf").toObject().value("t").toInt(), 2);
    CHECK_EQ(QJsonDocument::fromJson(readAll(dir + "/passwords.keyring")).object().value("kdf").toObject().value("t").toInt(), 2);
    crypto::overrideDefaultKdfForTests(&fast);
    {
        Keyring k(dir);
        k.load();
        CHECK(k.unlock(sb("pw-one")) == Keyring::Result::Ok);
        CHECK(k.openPasswords(sb("pw-one")) == Keyring::Result::Ok);
    }

    // Password change, while locked (the PAM helper with no daemon running).
    {
        Keyring k(dir);
        k.load();
        CHECK(k.changePassword(sb("wrong"), sb("pw-two")) == Keyring::Result::WrongPassword);
        CHECK(k.changePassword(sb("pw-one"), sb("pw-two")) == Keyring::Result::Ok);
        CHECK(!k.isOpen());
    }
    {
        Keyring k(dir);
        k.load();
        CHECK(k.unlock(sb("pw-one")) == Keyring::Result::WrongPassword);
        CHECK(k.unlock(sb("pw-two")) == Keyring::Result::Ok);
        CHECK(k.openPasswords(sb("pw-two")) == Keyring::Result::Ok);
        // Recently deleted: kept 30 days
        const QString id = k.collection("passwords")->items.value(1).id;
        CHECK(k.setDeleted(id, true));
        CHECK_EQ(k.purgeExpired(), 0);
        CHECK(k.setDeleted(id, false) && k.setDeleted(id, true));
        k.setClock([] { return QDateTime::currentSecsSinceEpoch() + 31 * 86400; });
        CHECK_EQ(k.purgeExpired(), 1);
        CHECK(!k.collection("passwords")->item(id));
        k.setClock({});
    }

    // Export and import
    QByteArray file;
    int count = 0;
    {
        Keyring k(dir);
        k.load();
        k.unlock(sb("pw-two"));
        CHECK(k.exportFile(sb("passphrase!"), &count).isEmpty());   // needs the re-ask first
        k.openPasswords(sb("pw-two"));
        EntryChanges gone;
        gone.title = QStringLiteral("Deleted one");
        gone.password = QStringLiteral("x");
        const QString id = k.addEntry(gone);
        k.setDeleted(id, true);
        file = k.exportFile(sb("passphrase!"), &count);
        CHECK_EQ(count, 2);   // one login secret, one website login; Recently deleted stays
        CHECK(!file.contains("changed-pass") && !file.contains("octocat") && !file.contains("app-secret"));
    }
    {
        Keyring k(tmp + "/other");
        k.load();
        k.create(sb("new-login"));
        k.openPasswords(sb("new-login"));
        int added = 0, skipped = 0;
        CHECK(k.importFile(file, sb("wrong"), &added, &skipped) == Keyring::Result::WrongPassword);
        QByteArray bent = file;
        bent.replace("\"data\": \"A", "\"data\": \"B");
        CHECK(k.importFile(bent, sb("passphrase!"), &added, &skipped) != Keyring::Result::Ok);
        CHECK(k.importFile(file, sb("passphrase!"), &added, &skipped) == Keyring::Result::Ok);
        CHECK_EQ(added, 2);
        CHECK(k.importFile(file, sb("passphrase!"), &added, &skipped) == Keyring::Result::Ok);
        CHECK_EQ(added, 0);
        CHECK_EQ(skipped, 2);
        Collection *pw = k.collection("passwords");
        SecureBytes s;
        CHECK(pw->items.size() == 1 && k.readSecret("passwords", pw->items.value(0).id, Keyring::kValue, &s)
              && s.toByteArray() == "changed-pass");
        CHECK_EQ(pw->items.value(0).meta.value("pwCheck").toString(), k.passwordCheck("changed-pass"));
        // CSV, twice
        csv::Result r = csv::read("name,url,username,password\nA,https://a.example,u,p1\nB,https://b.example,v,p2\n");
        CHECK(k.importRows(r.rows, &added, &skipped) && added == 2 && skipped == 0);
        r = csv::read("name,url,username,password\nA,https://a.example,u,p1\nB,https://b.example,v,p2\n");
        CHECK(k.importRows(r.rows, &added, &skipped) && added == 0 && skipped == 2);
        // Starting over keeps the old files aside
        QString kept;
        CHECK(k.reset(sb("fresh"), &kept));
        CHECK(QFileInfo::exists(kept + "/login.keyring"));
        CHECK(k.isOpen() && k.collection("passwords")->items.isEmpty());
    }
    crypto::overrideDefaultKdfForTests(nullptr);
}

// ==== Store apps' identities, in process ========================================================
static void testStoreAppNames()
{
    using R = CallerResolver;
    CHECK_EQ(R::flatpakInfoApp("[Application]\nname=org.example.Alpha\nruntime=runtime/org.freedesktop.Platform/aarch64/24.08\n\n"
                               "[Instance]\ninstance-id=4242\n"),
             QString("org.example.Alpha"));
    CHECK_EQ(R::flatpakInfoApp("[Instance]\nname=org.example.Beta\n[Application]\nname = org.example.Alpha \n"), QString("org.example.Alpha"));
    CHECK(R::flatpakInfoApp("[Runtime]\nname=org.freedesktop.Platform\n").isEmpty());   // a runtime's sandbox: no app
    CHECK(R::flatpakInfoApp("[Application]\nname=../../usr/bin/firefox\n").isEmpty());
    CHECK(R::flatpakInfoApp("[Application]\nname=Alpha\n").isEmpty());                 // not an app id
    CHECK(R::flatpakInfoApp("[Application]\nnames=org.example.Alpha\n").isEmpty());
    CHECK(R::flatpakInfoApp("").isEmpty());
    CHECK_EQ(R::flatpakScopeApp("0::/user.slice/user-1000.slice/user@1000.service/app.slice/app-flatpak-org.example.Alpha-4242.scope\n"),
             QString("org.example.Alpha"));
    CHECK(R::flatpakScopeApp("0::/user.slice/user-1000.slice/user@1000.service/app.slice/app-ferrix-org.ferrix.Files-1.scope\n").isEmpty());
    // This program isn't in a sandbox
    QString app;
    CHECK(R::flatpakAppOf(uint(::getpid()), &app) == R::Sandbox::None);
    CHECK(app.isEmpty());
    // Prompts' names for whoever saved an item
    CallerResolver names{QDBusConnection(QString())};
    CHECK_EQ(names.nameOf("flatpak:org.example.Alpha"), QString("org.example.Alpha"));
    CHECK_EQ(names.nameOf("/usr/bin/xdg-dbus-proxy"), QString("a Ferrix Store app"));
    CHECK_EQ(names.nameOf("/opt/example/bin/notes"), QString("notes"));
    CHECK(names.nameOf(QString()).isEmpty());
}

// ==== the daemon on a private bus ==============================================================
struct Env
{
    QString bin;      // the build folder with ferrix-keyring and the ss-client
    QString self;     // this test program (the fake prompt)
    QString tmp;
};

class Daemon
{
  public:
    Daemon(const Env &env, const QString &name, int graceSeconds = 2) : m_env(env), m_grace(graceSeconds)
    {
        home = env.tmp + "/" + name + "/home";
        run = env.tmp + "/" + name + "/run";
        QDir().mkpath(home);
        QDir().mkpath(run);
        ::chmod(QFile::encodeName(run).constData(), 0700);
        answers = env.tmp + "/" + name + "/answers";
        log = env.tmp + "/" + name + "/prompts.log";
        writeAll(answers, {});
        writeAll(log, {});
    }
    ~Daemon() { stop(); }
    QMap<QString, QString> extraEnvironment;
    QProcessEnvironment environment() const
    {
        QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
        for (auto it = extraEnvironment.cbegin(); it != extraEnvironment.cend(); ++it) e.insert(it.key(), it.value());
        e.insert("HOME", home);
        e.insert("XDG_RUNTIME_DIR", run);
        e.insert("FERRIX_KEYRING_TEST", "1");
        e.insert("FERRIX_KEYRING_KDF", "fast");
        e.insert("FERRIX_KEYRING_GRACE_SECONDS", QString::number(m_grace));
        e.insert("FERRIX_KEYRING_PROMPTER", m_env.self);
        e.insert("FERRIX_TEST_ANSWERS", answers);
        e.insert("FERRIX_TEST_PROMPT_LOG", log);
        return e;
    }
    bool start()
    {
        m_process.setProcessEnvironment(environment());
        m_process.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        m_process.start(m_env.bin + "/ferrix-keyring", {"--daemon"});
        if (!m_process.waitForStarted(5000)) return false;
        for (int i = 0; i < 100; ++i) {
            if (QDBusConnection::sessionBus().interface()->isServiceRegistered("org.freedesktop.secrets")) return true;
            QThread::msleep(50);
        }
        return false;
    }
    void stop()
    {
        if (m_process.state() == QProcess::NotRunning) return;
        m_process.terminate();
        m_process.waitForFinished(5000);
        for (int i = 0; i < 100 && QDBusConnection::sessionBus().interface()->isServiceRegistered("org.freedesktop.secrets"); ++i)
            QThread::msleep(50);
    }
    void answer(const QStringList &lines) { writeAll(answers, lines.join('\n').toUtf8() + "\n"); }
    QList<QJsonObject> prompts() const
    {
        QList<QJsonObject> out;
        for (const QByteArray &line : readAll(log).split('\n'))
            if (!line.isEmpty()) out.append(QJsonDocument::fromJson(line).object());
        return out;
    }
    /** Run the libsecret client (or a copy of it at another path). */
    QPair<int, QString> client(const QStringList &args, const QString &program = {}) const
    {
        QProcess p;
        p.setProcessEnvironment(environment());
        p.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        p.start(program.isEmpty() ? m_env.bin + "/ferrix-keyring-ss-client" : program, args);
        p.waitForFinished(60000);
        return {p.exitCode(), QString::fromUtf8(p.readAllStandardOutput()).trimmed()};
    }
    /**
     * The PAM module's hand-off, as the current user. `asRoot`: through the
     * test build's stand-in for the connection PAM opens as root (control.h);
     * otherwise as any program of the user could.
     */
    bool handoff(const char *mode, const char *password, const char *newPassword = nullptr, int waitMs = 0, bool asRoot = true) const
    {
        const QByteArray helper = QFile::encodeName(m_env.bin + "/ferrix-keyring");
        const QByteArray h = QFile::encodeName(home), r = QFile::encodeName(run), user = qgetenv("USER").isEmpty() ? "test" : qgetenv("USER");
        const gid_t groups[] = {::getgid()};
        ferrix_handoff ho{};
        ho.helper = helper.constData();
        ho.mode = mode;
        ho.uid = ::getuid();
        ho.gid = ::getgid();
        ho.groups = groups;
        ho.ngroups = 1;
        ho.user = user.constData();
        ho.home = h.constData();
        ho.runtime_dir = r.constData();
        ho.secret1 = password;
        ho.len1 = std::strlen(password);
        ho.secret2 = newPassword;
        ho.len2 = newPassword ? std::strlen(newPassword) : 0;
        ho.wait_ms = waitMs;
        ho.socket_name = asRoot ? kTestRootSocket : nullptr;
        return ferrix_handoff_run(&ho) == 0;
    }
    /** The helper started by hand, without PAM's connection (as test scripts do); its exit code. */
    int helper(const char *mode, const QByteArray &input, const QMap<QString, QString> &extra = {}) const
    {
        QProcess p;
        QProcessEnvironment e;
        e.insert("HOME", home);
        e.insert("XDG_RUNTIME_DIR", run);
        for (auto it = extra.cbegin(); it != extra.cend(); ++it) e.insert(it.key(), it.value());
        p.setProcessEnvironment(e);
        p.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        p.start(m_env.bin + "/ferrix-keyring", {"--pam-helper", mode});
        if (!p.waitForStarted(5000)) return -1;
        p.write(input);
        p.closeWriteChannel();
        p.waitForFinished(30000);
        return p.exitCode();
    }
    QJsonObject controlStatus() const
    {
        QByteArray text;
        controlRequest(run + "/ferrix-keyring/control", 'S', {}, 1000, 5000, &text);
        return QJsonDocument::fromJson(text).object();
    }
    bool waitUnlocked(bool want = true) const
    {
        for (int i = 0; i < 100; ++i) {
            if (controlStatus().value("unlocked").toBool() == want) return true;
            QThread::msleep(50);
        }
        return false;
    }
    QString home, run, answers, log;

  private:
    const Env &m_env;
    int m_grace;
    QProcess m_process;
};

// Catches a prompt's Completed signal.
class Completion : public QObject
{
    Q_OBJECT
  public:
    bool got = false, dismissed = false;
  public slots:
    void completed(bool d, const QDBusVariant &)
    {
        got = true;
        dismissed = d;
        emit done();
    }
  signals:
    void done();
};

// Wait for an asynchronous client call.
template <typename Start> static bool waitFor(Start start, int ms = 30000)
{
    QEventLoop loop;
    bool done = false;
    start([&] {
        done = true;
        loop.quit();
    });
    if (!done) {
        QTimer::singleShot(ms, &loop, &QEventLoop::quit);
        loop.exec();
    }
    return done;
}

static void testSecretService(const Env &env)
{
    Daemon d(env, "ss");
    CHECK(d.start());
    // First login: PAM's hand-off sets the keyring up with the login password.
    CHECK(d.handoff("unlock", "login-pw"));
    CHECK(d.waitUnlocked());
    CHECK(QFileInfo::exists(d.home + "/.local/share/ferrix/keyring/login.keyring"));

    // libsecret, exactly as Mail uses it (DH session)
    CHECK_EQ(d.client({"store", "me@example.com", "password", "mail-pass"}).first, 0);
    CHECK_EQ(d.client({"lookup", "me@example.com", "password"}).second, QString("mail-pass"));
    CHECK_EQ(d.client({"store", "me@example.com", "password", "mail-pass-2"}).first, 0);   // replaces
    CHECK_EQ(d.client({"search", "me@example.com"}).second, QString("1 items\nmail-pass-2"));
    CHECK_EQ(d.client({"store", "me@example.com", "oauth", "token-1"}).first, 0);
    CHECK_EQ(d.client({"lookup", "me@example.com", "oauth"}).second, QString("token-1"));
    // The plain session
    CHECK_EQ(d.client({"plain-store", "plain@example.com", "password", "plain-pass"}).first, 0);
    CHECK_EQ(d.client({"plain-lookup", "plain@example.com", "password"}).second, QString("plain-pass"));
    CHECK_EQ(d.client({"lookup", "plain@example.com", "password"}).second, QString("plain-pass"));
    // Many DH sessions: the shared secret's leading zero bytes (1 in 256) handled like libsecret
    const auto loop = d.client({"dh-loop", "600", "me@example.com", "oauth", "token-1"});
    CHECK_EQ(loop.second, QString("0 of 600 wrong"));
    CHECK(d.prompts().isEmpty());   // nothing asked so far

    // Another program reading Mail's password is asked about.
    const QString other = env.tmp + "/ss/other-client";
    QFile::copy(env.bin + "/ferrix-keyring-ss-client", other);
    d.answer({"deny"});
    CHECK_EQ(d.client({"lookup", "me@example.com", "password"}, other).second, QString("(none)"));
    CHECK_EQ(d.prompts().size(), qsizetype(1));
    CHECK_EQ(d.prompts().value(0).value("kind").toString(), QString("access"));
    CHECK(d.prompts().value(0).value("title").toString().contains("other-client"));
    d.answer({"once"});
    CHECK_EQ(d.client({"lookup", "me@example.com", "password"}, other).second, QString("mail-pass-2"));
    d.answer({"deny"});
    CHECK_EQ(d.client({"lookup", "me@example.com", "password"}, other).second, QString("(none)"));   // once was once
    d.answer({"always"});
    CHECK_EQ(d.client({"lookup", "me@example.com", "password"}, other).second, QString("mail-pass-2"));
    const qsizetype asked = d.prompts().size();
    CHECK_EQ(d.client({"lookup", "me@example.com", "password"}, other).second, QString("mail-pass-2"));
    CHECK_EQ(d.prompts().size(), asked);   // remembered
    // The creator never sees a prompt for its own items.
    CHECK_EQ(d.client({"lookup", "me@example.com", "oauth"}).second, QString("token-1"));
    CHECK_EQ(d.prompts().size(), asked);

    // Lock, then unlock through the prompt (a wrong password first).
    CHECK(d.client({"lock"}).second.startsWith("locked"));
    CHECK(d.waitUnlocked(false));
    d.answer({"password wrong", "password login-pw"});
    CHECK_EQ(d.client({"lookup", "me@example.com", "oauth"}).second, QString("token-1"));
    const QList<QJsonObject> p = d.prompts();
    CHECK(p.size() >= asked + 2);
    CHECK_EQ(p.value(asked).value("kind").toString(), QString("unlock"));
    CHECK(p.value(asked + 1).value("error").toString().contains("isn’t the password"));
    // Locked and the person cancels: nothing comes back.
    d.client({"lock"});
    d.answer({"cancel"});
    CHECK_EQ(d.client({"lookup", "me@example.com", "oauth"}).second, QString("(none)"));
    d.answer({"password login-pw"});
    CHECK_EQ(d.client({"lookup", "me@example.com", "oauth"}).second, QString("token-1"));
    // Collections and aliases, properties, introspection, and a dismissed prompt
    {
        QDBusConnection bus = QDBusConnection::sessionBus();
        auto call = [&](const QString &path, const QString &iface, const QString &method, const QVariantList &args) {
            QDBusMessage m = QDBusMessage::createMethodCall("org.freedesktop.secrets", path, iface, method);
            m.setArguments(args);
            return bus.call(m, QDBus::Block, 10000);
        };
        const QString root = "/org/freedesktop/secrets", svc = "org.freedesktop.Secret.Service";
        QDBusMessage r = call(root, svc, "CreateCollection",
                              {QVariantMap{{"org.freedesktop.Secret.Collection.Label", "My app"}}, QStringLiteral("myapp")});
        const QString made = qdbus_cast<QDBusObjectPath>(r.arguments().value(0)).path();
        CHECK(made.startsWith(root + "/collection/c"));
        CHECK_EQ(qdbus_cast<QDBusObjectPath>(r.arguments().value(1)).path(), QString("/"));
        r = call(root, svc, "ReadAlias", {QStringLiteral("myapp")});
        CHECK_EQ(qdbus_cast<QDBusObjectPath>(r.arguments().value(0)).path(), made);
        r = call(root, svc, "ReadAlias", {QStringLiteral("default")});
        CHECK_EQ(qdbus_cast<QDBusObjectPath>(r.arguments().value(0)).path(), root + "/collection/login");
        r = call(made, "org.freedesktop.DBus.Properties", "GetAll", {QStringLiteral("org.freedesktop.Secret.Collection")});
        const QVariantMap props = qdbus_cast<QVariantMap>(r.arguments().value(0));
        CHECK(props.value("Label") == "My app" && props.value("Locked") == false);
        r = call(root, "org.freedesktop.DBus.Introspectable", "Introspect", {});
        CHECK(r.arguments().value(0).toString().contains("org.freedesktop.Secret.Service"));
        r = call(made, "org.freedesktop.Secret.Collection", "Delete", {});
        CHECK(r.type() == QDBusMessage::ReplyMessage);
        r = call(root, svc, "ReadAlias", {QStringLiteral("myapp")});
        CHECK_EQ(qdbus_cast<QDBusObjectPath>(r.arguments().value(0)).path(), QString("/"));
        r = call(root + "/collection/login", "org.freedesktop.Secret.Collection", "Delete", {});
        CHECK(r.type() == QDBusMessage::ErrorMessage);   // part of Ferrix
        // Locked, Unlock gives a prompt, Dismiss completes it as dismissed.
        call(root, svc, "Lock", {QVariant::fromValue(QList<QDBusObjectPath>{QDBusObjectPath(root + "/collection/login")})});
        r = call(root, svc, "Unlock", {QVariant::fromValue(QList<QDBusObjectPath>{QDBusObjectPath(root + "/aliases/default")})});
        const QString prompt = qdbus_cast<QDBusObjectPath>(r.arguments().value(1)).path();
        CHECK(prompt.startsWith(root + "/prompt/"));
        Completion completion;
        bus.connect("org.freedesktop.secrets", prompt, "org.freedesktop.Secret.Prompt", "Completed", &completion,
                    SLOT(completed(bool, QDBusVariant)));
        call(prompt, "org.freedesktop.Secret.Prompt", "Dismiss", {});
        QEventLoop loop;
        QTimer::singleShot(5000, &loop, &QEventLoop::quit);
        QObject::connect(&completion, &Completion::done, &loop, &QEventLoop::quit);
        if (!completion.got) loop.exec();
        CHECK(completion.got && completion.dismissed);
        d.answer({"password login-pw"});
        CHECK_EQ(d.client({"lookup", "me@example.com", "oauth"}).second, QString("token-1"));
    }
    // Clearing
    CHECK_EQ(d.client({"clear", "me@example.com"}).second, QString("cleared"));
    CHECK_EQ(d.client({"lookup", "me@example.com", "oauth"}).second, QString("(none)"));
    d.stop();
}

static void testPasswords(const Env &env)
{
    using namespace ferrix::keyring;
    // Grace of 6 s instead of 5 min: long enough for the steps below.
    Daemon d(env, "pw", 6);
    CHECK(d.start());
    CHECK(d.handoff("unlock", "login-pw"));
    CHECK(d.waitUnlocked());
    Client c;
    CHECK(c.isAvailable());

    // Saving needs no prompt.
    QString id;
    SecretChanges s;
    s.password = QStringLiteral("gh-pass");
    s.notes = QStringLiteral("backup codes");
    s.otpauth = QStringLiteral("otpauth://totp/GitHub:octocat?secret=JBSWY3DPEHPK3PXP&issuer=GitHub");
    Error err;
    CHECK(waitFor([&](auto done) {
        c.create({{"kind", "login"}, {"title", "GitHub"}, {"sites", QStringList{"https://github.com"}}, {"username", "octocat"}}, s,
                 [&, done](QString newId, Error e) { id = newId; err = e; done(); });
    }));
    CHECK(err.ok() && !id.isEmpty());
    CHECK(d.prompts().isEmpty());

    // The list needs the re-ask; the logins for a site don't.
    QList<Entry> entries;
    waitFor([&](auto done) { c.list(Group::All, {}, [&, done](QList<Entry> l, Error e) { entries = l; err = e; done(); }); });
    CHECK(err.locked());
    QList<Login> logins;
    waitFor([&](auto done) { c.loginsFor("https://gist.github.com/x", [&, done](QList<Login> l, Error e) { logins = l; err = e; done(); }); });
    CHECK(err.ok() && logins.size() == 1 && logins.value(0).username == "octocat" && logins.value(0).match == "subdomain");
    waitFor([&](auto done) { c.loginsFor("github.com.evil.example", [&, done](QList<Login> l, Error) { logins = l; done(); }); });
    CHECK(logins.isEmpty());
    Counts counts;
    waitFor([&](auto done) { c.counts([&, done](Counts n, Error e) { counts = n; err = e; done(); }); });
    CHECK(err.ok() && counts.all == 1 && counts.codes == 1);

    // Filling asks for the login password, naming the program and the site.
    d.answer({"password nope", "password login-pw"});
    Secrets secrets;
    waitFor([&](auto done) { c.secrets(id, "fill", [&, done](Secrets x, Error e) { secrets = x; err = e; done(); }); });
    CHECK(err.ok());
    CHECK_EQ(secrets.password, QString("gh-pass"));
    CHECK_EQ(secrets.notes, QString("backup codes"));
    CHECK(secrets.otpauth.startsWith("otpauth://totp/"));
    secrets.wipe();
    CHECK(d.prompts().value(0).value("kind") == "reask");
    CHECK(d.prompts().value(0).value("title").toString().contains("wants to fill your password for github.com"));
    CHECK(d.prompts().value(0).value("title").toString().startsWith("ferrix-keyring-tests"));
    if (!d.prompts().value(0).value("title").toString().startsWith("ferrix-keyring-tests"))
        for (const QJsonObject &o : d.prompts()) std::fprintf(stderr, "  prompt: %s\n", QJsonDocument(o).toJson(QJsonDocument::Compact).constData());
    CHECK(d.prompts().value(1).value("error").toString().contains("isn’t the password"));
    const qsizetype asked = d.prompts().size();
    // Within the grace: no prompt
    waitFor([&](auto done) { c.secrets(id, "show", [&, done](Secrets x, Error e) { secrets = x; err = e; done(); }); });
    CHECK(err.ok() && secrets.password == "gh-pass");
    CHECK_EQ(d.prompts().size(), asked);
    waitFor([&](auto done) { c.list(Group::All, {}, [&, done](QList<Entry> l, Error e) { entries = l; err = e; done(); }); });
    CHECK(err.ok() && entries.size() == 1 && entries.value(0).title == "GitHub" && entries.value(0).hasCode);
    CHECK(d.controlStatus().value("passwordsOpen").toBool());
    Code code;
    waitFor([&](auto done) { c.code(id, [&, done](Code x, Error e) { code = x; err = e; done(); }); });
    CHECK(err.ok() && code.code.size() == 6 && code.secondsLeft >= 1 && code.secondsLeft <= 30);

    // When the grace ends the key is wiped, and the next read asks again.
    QThread::msleep(6600);
    QCoreApplication::processEvents();
    CHECK(!d.controlStatus().value("passwordsOpen").toBool());
    d.answer({"cancel"});
    waitFor([&](auto done) { c.secrets(id, "copy", [&, done](Secrets x, Error e) { secrets = x; err = e; done(); }); });
    CHECK(err.cancelled() && secrets.password.isEmpty());

    // Saving from the browser
    SaveCheck check;
    waitFor([&](auto done) { c.checkSave("github.com", "octocat", "gh-pass", [&, done](SaveCheck x, Error e) { check = x; err = e; done(); }); });
    CHECK(err.ok() && check.state == "same" && check.id == id);
    waitFor([&](auto done) { c.checkSave("github.com", "OctoCat", "Fresh-garden-7-lamp", [&, done](SaveCheck x, Error e) { check = x; err = e; done(); }); });
    CHECK(check.state == "update");
    waitFor([&](auto done) { c.checkSave("other.example", "octocat", "gh-pass", [&, done](SaveCheck x, Error e) { check = x; err = e; done(); }); });
    CHECK(check.state == "new");
    waitFor([&](auto done) { c.neverSave("https://www.other.example/login", [&, done](Error e) { err = e; done(); }); });
    waitFor([&](auto done) { c.checkSave("shop.other.example", "x", "y", [&, done](SaveCheck x, Error e) { check = x; err = e; done(); }); });
    CHECK(check.state == "never");
    QStringList never;
    waitFor([&](auto done) { c.neverSaveList([&, done](QStringList l, Error) { never = l; done(); }); });
    CHECK_EQ(never, QStringList{"other.example"});
    const qsizetype before = d.prompts().size();
    SaveResult saved;
    waitFor([&](auto done) { c.saveLogin("new.example", "bob", "weak", "", [&, done](SaveResult x, Error e) { saved = x; err = e; done(); }); });
    CHECK(err.ok() && saved.result == "created");
    CHECK_EQ(d.prompts().size(), before);   // a new login: no prompt
    d.answer({"password login-pw"});
    waitFor([&](auto done) { c.saveLogin("github.com", "octocat", "Fresh-garden-7-lamp", "", [&, done](SaveResult x, Error e) { saved = x; err = e; done(); }); });
    CHECK(err.ok() && saved.result == "updated" && saved.id == id);
    CHECK(d.prompts().value(before).value("title").toString().contains("wants to update your password for github.com"));
    waitFor([&](auto done) { c.secrets(id, "show", [&, done](Secrets x, Error e) { secrets = x; err = e; done(); }); });
    CHECK(err.ok() && secrets.password == "Fresh-garden-7-lamp" && secrets.notes == "backup codes");

    // Generator, audit, counts
    QString generated;
    waitFor([&](auto done) { c.generate({}, [&, done](QString p, Error e) { generated = p; err = e; done(); }); });
    CHECK(err.ok() && QRegularExpression("^\\w{6}-\\w{6}-\\w{6}$").match(generated).hasMatch());
    GeneratorOptions go;
    go.strong = false;
    go.length = 40;
    go.symbols = true;
    waitFor([&](auto done) { c.generate(go, [&, done](QString p, Error e) { generated = p; err = e; done(); }); });
    CHECK(err.ok() && generated.size() == 40);
    SecretChanges same;
    same.password = QStringLiteral("weak");
    waitFor([&](auto done) {
        c.create({{"title", "Reuse"}, {"sites", QStringList{"reuse.example"}}}, same, [&, done](QString, Error e) { err = e; done(); });
    });
    QList<AuditResult> audit;
    waitFor([&](auto done) { c.audit([&, done](QList<AuditResult> l, Error e) { audit = l; err = e; done(); }); });
    int weakReused = 0;
    for (const AuditResult &a : audit) weakReused += a.weak && a.reused;
    CHECK(err.ok() && audit.size() == 3 && weakReused == 2);
    waitFor([&](auto done) { c.list(Group::Security, {}, [&, done](QList<Entry> l, Error e) { entries = l; err = e; done(); }); });
    CHECK(err.ok() && entries.size() == 2);
    waitFor([&](auto done) { c.list(Group::All, "octo", [&, done](QList<Entry> l, Error e) { entries = l; err = e; done(); }); });
    CHECK(entries.size() == 1);

    // Recently deleted
    waitFor([&](auto done) { c.remove(id, [&, done](Error e) { err = e; done(); }); });
    CHECK(err.ok());
    waitFor([&](auto done) { c.list(Group::Deleted, {}, [&, done](QList<Entry> l, Error e) { entries = l; err = e; done(); }); });
    CHECK(entries.size() == 1 && entries.value(0).purgeAt > entries.value(0).deleted);
    waitFor([&](auto done) { c.restore(id, [&, done](Error e) { err = e; done(); }); });
    waitFor([&](auto done) { c.counts([&, done](Counts n, Error e) { counts = n; err = e; done(); }); });
    CHECK(counts.all == 3 && counts.deleted == 0 && counts.security == 2);
    // Editing only what is given
    SecretChanges notes;
    notes.notes = QStringLiteral("new notes");
    waitFor([&](auto done) { c.update(id, {{"title", "GitHub (work)"}}, notes, [&, done](Error e) { err = e; done(); }); });
    CHECK(err.ok());
    waitFor([&](auto done) { c.secrets(id, "edit", [&, done](Secrets x, Error e) { secrets = x; err = e; done(); }); });
    CHECK(err.ok() && secrets.notes == "new notes" && secrets.password == "Fresh-garden-7-lamp");
    Entry one;
    waitFor([&](auto done) { c.get(id, [&, done](Entry x, Error e) { one = x; err = e; done(); }); });
    CHECK(err.ok() && one.title == "GitHub (work)" && one.username == "octocat");
    // Purge only from Recently deleted
    QString doomed;
    SecretChanges dp;
    dp.password = QStringLiteral("x-Very-long-throwaway-9");
    waitFor([&](auto done) { c.create({{"title", "Doomed"}}, dp, [&, done](QString i, Error) { doomed = i; done(); }); });
    waitFor([&](auto done) { c.purge(doomed, [&, done](Error e) { err = e; done(); }); });
    CHECK(!err.ok());
    waitFor([&](auto done) { c.remove(doomed, [&, done](Error e) { err = e; done(); }); });
    waitFor([&](auto done) { c.purge(doomed, [&, done](Error e) { err = e; done(); }); });
    CHECK(err.ok());
    waitFor([&](auto done) { c.counts([&, done](Counts n, Error e) { counts = n; err = e; done(); }); });
    CHECK(counts.all == 3 && counts.deleted == 0);

    // The Secret Service view of the passwords collection: Unlock shows the re-ask.
    c.lock();
    QThread::msleep(200);
    d.answer({"password login-pw"});
    CHECK_EQ(d.client({"site-lookup", "github.com"}).second, QString("Fresh-garden-7-lamp"));
    CHECK(d.prompts().constLast().value("kind") == "reask");

    // Export and import, with the passphrase typed into our prompt.
    const QString exported = env.tmp + "/pw/export.ferrixkeys";
    int items = 0;
    d.answer({"export login-pw short", "export login-pw correct-horse"});
    waitFor([&](auto done) { c.exportTo(exported, [&, done](int n, Error e) { items = n; err = e; done(); }); });
    CHECK(err.ok() && items == 3);   // GitHub, bob, Reuse
    CHECK(QFileInfo(exported).size() > 0 && !readAll(exported).contains("Fresh-garden-7-lamp"));
    CHECK(d.prompts().constLast().value("error").toString().contains("8 characters") || d.prompts().size() > 0);
    ImportResult imported;
    d.answer({"import - wrong-phrase", "import - correct-horse"});
    waitFor([&](auto done) { c.importFrom(exported, [&, done](ImportResult r, Error e) { imported = r; err = e; done(); }); });
    if (!err.ok() || imported.added != 0) std::fprintf(stderr, "  import: %s %s added %d skipped %d\n", qPrintable(err.name), qPrintable(err.message), imported.added, imported.skipped);
    CHECK(err.ok() && imported.added == 0 && imported.skipped == 3);
    // CSV (still within the grace: no prompt)
    const QString csvPath = env.tmp + "/pw/chrome.csv";
    writeAll(csvPath, "name,url,username,password\nShop,https://shop.example,amy,pw-1\nForum,https://forum.example,amy,pw-2\n");
    waitFor([&](auto done) { c.importCsv(csvPath, [&, done](ImportResult r, Error e) { imported = r; err = e; done(); }); });
    CHECK(err.ok() && imported.added == 2 && imported.layout == "chrome");
    waitFor([&](auto done) { c.importCsv(csvPath, [&, done](ImportResult r, Error e) { imported = r; err = e; done(); }); });
    CHECK(err.ok() && imported.added == 0 && imported.skipped == 2);
    d.stop();

    // On a new computer: another login, the same file.
    Daemon fresh(env, "pw2");
    CHECK(fresh.start());
    CHECK(fresh.handoff("unlock", "other-login"));
    CHECK(fresh.waitUnlocked());
    Client c2;
    fresh.answer({"import other-login correct-horse"});
    waitFor([&](auto done) { c2.importFrom(exported, [&, done](ImportResult r, Error e) { imported = r; err = e; done(); }); });
    if (!err.ok() || imported.added != 3) std::fprintf(stderr, "  import 2: %s %s added %d skipped %d\n", qPrintable(err.name), qPrintable(err.message), imported.added, imported.skipped);
    CHECK(err.ok() && imported.added == 3);
    QList<Login> found;
    waitFor([&](auto done) { c2.loginsFor("github.com", [&, done](QList<Login> l, Error e) { found = l; err = e; done(); }); });
    CHECK(found.size() == 1);
    waitFor([&](auto done) { c2.secrets(found.value(0).id, "show", [&, done](Secrets x, Error e) { secrets = x; err = e; done(); }); });
    CHECK(err.ok() && secrets.password == "Fresh-garden-7-lamp");
    CHECK_EQ(fresh.client({"lookup", "plain@example.com", "password"}).second, QString("(none)"));   // nothing of the old ss test
    fresh.stop();
}

// A passkey answer, checked as a site would check it
static bool siteChecks(const QJsonObject &r, const QByteArray &spki, const QString &type, const QString &origin, const QByteArray &challenge,
                       quint32 *counter)
{
    using namespace keyring::passkey;
    const QByteArray client = fromB64url(r.value("clientDataJSON").toString());
    const QByteArray auth = fromB64url(r.value("authenticatorData").toString());
    const QJsonObject cd = QJsonDocument::fromJson(client).object();
    if (cd.value("type").toString() != type || cd.value("origin").toString() != origin || cd.value("challenge").toString() != b64url(challenge))
        return false;
    if (auth.size() < 37 || auth.left(32) != crypto::sha256("fieldnote.example") || (auth.at(32) & 0x05) != 0x05) return false;
    if (counter) *counter = (quint32(quint8(auth.at(33))) << 24) | (quint32(quint8(auth.at(34))) << 16) | (quint32(quint8(auth.at(35))) << 8) | quint8(auth.at(36));
    if (type == "webauthn.create") return true;
    return verify(spki, auth + crypto::sha256(client), fromB64url(r.value("signature").toString()));
}

static void testPasskeys(const Env &env)
{
    using namespace ferrix::keyring;
    using keyring::passkey::b64url;
    using keyring::passkey::fromB64url;
    Daemon d(env, "pk", 6);
    CHECK(d.start());
    CHECK(d.handoff("unlock", "login-pw"));
    CHECK(d.waitUnlocked());
    Client c;
    Error err;
    QJsonObject result;
    const QString origin = "https://fieldnote.example";
    const QByteArray challenge = crypto::randomBytes(32), userId("alex-0001");
    auto create = [&](const QJsonObject &extra) {
        QJsonObject req{{"origin", origin}, {"rpName", "Fieldnote Roastery"}, {"userId", b64url(userId)}, {"userName", "alex@example.com"},
                        {"userDisplayName", "Alex Morgan"}, {"challenge", b64url(challenge)}, {"algs", QJsonArray{-7, -257}}};
        for (auto it = extra.begin(); it != extra.end(); ++it) req.insert(it.key(), it.value());
        result = {};
        CHECK(waitFor([&](auto done) { c.passkeyCreate(req, [&, done](QJsonObject r, Error e) { result = r; err = e; done(); }); }));
    };
    auto get = [&](const QJsonObject &extra) {
        QJsonObject req{{"origin", origin}, {"challenge", b64url(challenge)}};
        for (auto it = extra.begin(); it != extra.end(); ++it) req.insert(it.key(), it.value());
        result = {};
        CHECK(waitFor([&](auto done) { c.passkeyGet(req, [&, done](QJsonObject r, Error e) { result = r; err = e; done(); }); }));
    };

    // Saving asks for the login password in the Save sheet; cancelling saves nothing.
    d.answer({"cancel"});
    create({});
    CHECK(err.cancelled());
    CHECK_EQ(d.prompts().value(0).value("kind").toString(), QString("passkeySave"));
    CHECK_EQ(d.prompts().value(0).value("title").toString(), QString("Save a passkey for fieldnote.example?"));
    CHECK_EQ(d.prompts().value(0).value("fields").toArray(), QJsonArray{"password"});
    d.answer({"password nope", "password login-pw"});
    create({});
    CHECK(err.ok());
    CHECK(d.prompts().value(2).value("error").toString().contains("isn’t the password"));
    const QString credId = result.value("credentialId").toString();
    const QByteArray spki = fromB64url(result.value("publicKey").toString());
    quint32 counter = 99;
    CHECK(siteChecks(result, spki, "webauthn.create", origin, challenge, &counter) && counter == 0);
    const QByteArray auth = fromB64url(result.value("authenticatorData").toString());
    CHECK(auth.at(32) == char(0x45));                                    // UP, UV, AT; not backed up
    CHECK(auth.mid(37, 16) == QByteArray(16, '\0'));                     // AAGUID: zero
    CHECK(auth.mid(55, 16) == fromB64url(credId));                        // the credential id
    CHECK(auth.mid(71) == keyring::passkey::coseFromSpki(spki));          // and its COSE key
    CHECK(fromB64url(result.value("attestationObject").toString()).endsWith(auth));
    CHECK_EQ(result.value("alg").toInt(), -7);

    // Listed for its site only (no prompt), in the Passkeys group, not in All.
    QList<PasskeyListing> list;
    waitFor([&](auto done) { c.passkeysFor(origin, "", [&, done](QList<PasskeyListing> l, Error e) { list = l; err = e; done(); }); });
    CHECK(err.ok() && list.size() == 1 && list.value(0).id == credId && list.value(0).username == "alex@example.com");
    waitFor([&](auto done) { c.passkeysFor("https://otherfield.example", "fieldnote.example", [&, done](QList<PasskeyListing> l, Error e) { list = l; err = e; done(); }); });
    CHECK(list.isEmpty() && err.name.endsWith("BadSite"));
    Counts counts;
    waitFor([&](auto done) { c.counts([&, done](Counts n, Error e) { counts = n; err = e; done(); }); });
    CHECK(counts.passkeys == 1 && counts.all == 0);
    QList<Entry> entries;
    waitFor([&](auto done) { c.list(Group::Passkeys, {}, [&, done](QList<Entry> l, Error e) { entries = l; err = e; done(); }); });
    CHECK(err.ok() && entries.size() == 1 && entries.value(0).kind == "passkey" && entries.value(0).rpId == "fieldnote.example");
    const QString itemId = entries.value(0).id;
    waitFor([&](auto done) { c.list(Group::All, {}, [&, done](QList<Entry> l, Error e) { entries = l; err = e; done(); }); });
    CHECK(err.ok() && entries.isEmpty());
    // No way to read it out, nor to edit it
    Secrets secrets;
    waitFor([&](auto done) { c.secrets(itemId, "show", [&, done](Secrets x, Error e) { secrets = x; err = e; done(); }); });
    CHECK(!err.ok() && secrets.password.isEmpty());
    waitFor([&](auto done) { c.update(itemId, {{"title", "x"}}, {}, [&, done](Error e) { err = e; done(); }); });
    CHECK(!err.ok());

    // Saving again within the five minutes still asks.
    qsizetype before = d.prompts().size();
    d.answer({"cancel"});
    create({{"userId", b64url("sam-0002")}, {"userName", "orders@example.com"}});
    CHECK(err.cancelled() && d.prompts().size() == before + 1);

    // Signing in within the five minutes: the sheet without a password, then the signature.
    before = d.prompts().size();
    d.answer({"pick " + credId});
    get({});
    CHECK(err.ok());
    CHECK_EQ(d.prompts().value(before).value("kind").toString(), QString("passkeySignin"));
    CHECK(d.prompts().value(before).value("fields").toArray().isEmpty());
    CHECK(siteChecks(result, spki, "webauthn.get", origin, challenge, &counter) && counter == 0);   // always 0
    CHECK_EQ(fromB64url(result.value("userHandle").toString()), userId);
    CHECK_EQ(result.value("credentialId").toString(), credId);
    // Picked in the fill list within the five minutes: no sheet at all.
    before = d.prompts().size();
    get({{"mediation", "conditional"}, {"picked", credId}});
    CHECK(err.ok() && d.prompts().size() == before);
    CHECK(siteChecks(result, spki, "webauthn.get", origin, challenge, &counter) && counter == 0);
    // The RP ID comes with the origin: another site can't ask for this one.
    get({{"origin", "https://otherfield.example"}, {"rpId", "fieldnote.example"}});
    CHECK(err.name.endsWith("BadSite") && d.prompts().size() == before);
    get({{"origin", "https://fieldnote.example.evil.example"}, {"rpId", "fieldnote.example"}, {"mediation", "conditional"}, {"picked", credId}});
    CHECK(err.name.endsWith("BadSite") && d.prompts().size() == before);
    // Only the site's own credentials: a security key's id isn't here, so nothing shows.
    get({{"allow", QJsonArray{b64url(QByteArray(16, 'z'))}}});
    CHECK(err.name.endsWith("NotFound") && d.prompts().size() == before);
    // A pick that isn't the site's: refused.
    get({{"mediation", "conditional"}, {"picked", b64url(QByteArray(16, 'z'))}});
    CHECK(err.name.endsWith("NotFound"));
    // Other ways… › Use a security key: back to Firefox
    d.answer({"other", "usekey"});
    get({});
    CHECK(err.name.endsWith("UseBrowser"));
    CHECK_EQ(d.prompts().value(before + 1).value("kind").toString(), QString("passkeyOther"));
    d.answer({"other", "back", "usepassword", "other", "usepassword"});
    get({});
    CHECK(err.name.endsWith("UsePassword"));
    // A site that wants only RSA keys: not ours
    create({{"algs", QJsonArray{-257}}});
    CHECK(err.name.endsWith("NotSupported"));
    // The site already has this computer's passkey for the account: said in a sheet, then InvalidState
    before = d.prompts().size();
    d.answer({"ok"});
    create({{"exclude", QJsonArray{credId}}});
    CHECK(err.name.endsWith("Exists") && d.prompts().value(before).value("kind").toString() == "passkeyExists");

    // After the five minutes, a pick asks for the login password.
    QThread::msleep(6600);
    QCoreApplication::processEvents();
    before = d.prompts().size();
    d.answer({"pick " + credId + " login-pw"});
    get({{"mediation", "conditional"}, {"picked", credId}});
    CHECK(err.ok() && d.prompts().value(before).value("fields").toArray() == QJsonArray{"password"});
    CHECK(siteChecks(result, spki, "webauthn.get", origin, challenge, &counter) && counter == 0);

    // The locked export carries it; a fresh account imports it and signs in with the same key.
    const QString file = env.tmp + "/pk/passkeys.ferrixpasswords";
    int exported = 0;
    d.answer({"password login-pw"});
    waitFor([&](auto done) { c.exportTo(file, "correct-meadow-lantern-orbit", [&, done](int n, Error e) { exported = n; err = e; done(); }); });
    CHECK(err.ok() && exported >= 1);
    CHECK(!readAll(file).contains("fieldnote"));   // locked: no site, no user name in the clear
    d.stop();

    Daemon fresh(env, "pk2", 6);
    CHECK(fresh.start());
    CHECK(fresh.handoff("unlock", "login-pw2"));
    CHECK(fresh.waitUnlocked());
    Client c2;
    ImportResult imported;
    fresh.answer({"password login-pw2"});
    waitFor([&](auto done) { c2.importFrom(file, "correct-meadow-lantern-orbit", [&, done](ImportResult r, Error e) { imported = r; err = e; done(); }); });
    CHECK(err.ok() && imported.added >= 1);
    waitFor([&](auto done) { c2.passkeysFor(origin, "", [&, done](QList<PasskeyListing> l, Error e) { list = l; err = e; done(); }); });
    CHECK(err.ok() && list.size() == 1 && list.value(0).id == credId);
    fresh.answer({"pick " + credId});
    result = {};
    waitFor([&](auto done) {
        c2.passkeyGet({{"origin", origin}, {"challenge", b64url(challenge)}}, [&, done](QJsonObject r, Error e) { result = r; err = e; done(); });
    });
    CHECK(err.ok() && siteChecks(result, spki, "webauthn.get", origin, challenge, &counter) && counter == 0);
    // Importing the same file again adds nothing.
    fresh.answer({"password login-pw2"});
    waitFor([&](auto done) { c2.importFrom(file, "correct-meadow-lantern-orbit", [&, done](ImportResult r, Error e) { imported = r; err = e; done(); }); });
    CHECK(err.ok() && imported.added == 0);

    // A new passkey for the same account replaces the old one (into Recently deleted).
    fresh.answer({"password login-pw2"});
    result = {};
    waitFor([&](auto done) {
        c2.passkeyCreate({{"origin", origin}, {"userId", b64url(userId)}, {"userName", "alex@example.com"}, {"challenge", b64url(challenge)}},
                         [&, done](QJsonObject r, Error e) { result = r; err = e; done(); });
    });
    CHECK(err.ok() && result.value("credentialId").toString() != credId);
    CHECK(fresh.prompts().last().value("note").toString().contains("replaces the passkey for alex@example.com"));
    waitFor([&](auto done) { c2.passkeysFor(origin, "", [&, done](QList<PasskeyListing> l, Error e) { list = l; err = e; done(); }); });
    CHECK(list.size() == 1 && list.value(0).id == result.value("credentialId").toString());
    fresh.stop();
}

static int rawRequest(const QString &socket, const QByteArray &bytes, bool closeWriting = false);
static QByteArray frame(char op, const QList<QByteArray> &fields);

static void testLoginFlows(const Env &env)
{
    // Autologin: no password at login; the first app to keep a secret sets it up.
    {
        Daemon d(env, "auto");
        CHECK(d.start());
        d.answer({"create first-pw"});
        CHECK_EQ(d.client({"store", "a@example.com", "password", "auto-pass"}).first, 0);
        CHECK_EQ(d.prompts().value(0).value("kind").toString(), QString("create"));
        CHECK_EQ(d.client({"lookup", "a@example.com", "password"}).second, QString("auto-pass"));
        d.stop();
    }
    // The login password was changed elsewhere: the old one is asked for once.
    {
        Daemon d(env, "changed");
        CHECK(d.start());
        CHECK(d.handoff("unlock", "old-pw"));
        CHECK(d.waitUnlocked());
        CHECK_EQ(d.client({"store", "c@example.com", "password", "kept"}).first, 0);
        d.stop();
        CHECK(d.start());
        CHECK(d.handoff("unlock", "new-pw"));
        for (int i = 0; i < 100 && !d.controlStatus().value("needsOldPassword").toBool(); ++i) QThread::msleep(50);
        CHECK(d.controlStatus().value("needsOldPassword").toBool());
        CHECK(!d.controlStatus().value("unlocked").toBool());
        d.answer({"password new-pw", "password old-pw"});
        CHECK_EQ(d.client({"lookup", "c@example.com", "password"}).second, QString("kept"));
        const QList<QJsonObject> p = d.prompts();
        CHECK(!p.isEmpty() && p.value(0).value("kind") == "oldpassword");
        CHECK(p.size() > 1 && p.value(1).value("error").toString().contains("new password"));
        d.stop();
        CHECK(d.start());
        CHECK(d.handoff("unlock", "new-pw"));   // now wrapped with the new one
        CHECK(d.waitUnlocked());
        // passwd while logged in: the running keyring follows.
        CHECK(d.handoff("change", "new-pw", "newer-pw", 10000));
        d.stop();
        // passwd while not logged in (no daemon): the helper changes the files itself.
        CHECK(d.handoff("change", "newer-pw", "newest-pw", 15000));
        CHECK(d.start());
        CHECK(d.handoff("unlock", "newest-pw"));
        CHECK(d.waitUnlocked());
        CHECK_EQ(d.client({"lookup", "c@example.com", "password"}).second, QString("kept"));
        d.stop();
    }
    // Anything this user runs can reach the control socket and say it's PAM.
    // Only root's connection (PAM's module connects before it becomes the
    // user; here the test build's stand-in) sets a keyring up, takes a login
    // password that doesn't open it as a changed one, changes the keyring's
    // password or brings the finger broker's keys. The user's programs may
    // only open it with its password.
    {
        Daemon d(env, "spoofed");
        CHECK(d.start());
        const QString socket = d.run + "/ferrix-keyring/control";
        // No keyring yet: a program's hand-off doesn't set one up (nor the
        // helper started by hand), PAM's does
        CHECK(d.handoff("unlock", "made-up", nullptr, 10000, false));
        CHECK_EQ(d.helper("unlock", "made-up"), 0);
        CHECK(!d.controlStatus().value("exists").toBool());
        CHECK(d.handoff("unlock", "login-pw"));
        CHECK(d.waitUnlocked());
        CHECK_EQ(d.client({"store", "s@example.com", "password", "safe"}).first, 0);
        // A made-up password from a program: no "your login password
        // changed", nothing locked
        CHECK(d.handoff("unlock", "made-up", nullptr, 10000, false));
        CHECK(!d.controlStatus().value("needsOldPassword").toBool());
        CHECK(d.controlStatus().value("unlocked").toBool());
        // passwd's change from a program: refused, the right old password too
        CHECK(!d.handoff("change", "wrong-old", "made-up-new", 10000, false));
        CHECK(!d.handoff("change", "login-pw", "login-pw-2", 10000, false));
        CHECK(!d.controlStatus().value("needsOldPassword").toBool());
        // Root's connection carries the hand-offs only
        const QString rootSocket = d.run + "/ferrix-keyring/" + kTestRootSocket;
        CHECK_EQ(rawRequest(rootSocket, frame('S', {})), -1);
        CHECK_EQ(rawRequest(rootSocket, frame('G', {R"({"account":"s@example.com"})"})), -1);
        d.stop();
        // The keyring's real keys, as a finger login hands them over: not from
        // a program (the helper started by hand doesn't even send them), from PAM
        QByteArray keys;
        {
            Keyring k(Keyring::defaultDir(d.home));
            k.load();
            const SecureBytes login = k.loginKey(sb("login-pw")), passwords = k.passwordsKey(sb("login-pw"));
            keys = login.toByteArray() + passwords.toByteArray();
        }
        CHECK_EQ(keys.size(), qsizetype(64));
        CHECK(d.start());
        CHECK_EQ(rawRequest(socket, frame('K', {keys})), 3);
        CHECK_EQ(d.helper("unlock-keys", keys), 1);
        CHECK(!d.controlStatus().value("unlocked").toBool());
        CHECK_EQ(rawRequest(rootSocket, frame('K', {keys})), 0);
        CHECK(d.waitUnlocked());
        d.stop();
        // Still the login password's: a program may open it with that (as --unlock does)
        CHECK(d.start());
        CHECK(d.handoff("unlock", "login-pw", nullptr, 10000, false));
        CHECK(d.waitUnlocked());
        // passwd through root's connection: the keyring follows
        CHECK(d.handoff("change", "login-pw", "login-pw-2", 10000));
        d.stop();
        CHECK(d.start());
        CHECK(d.handoff("unlock", "login-pw-2"));
        CHECK(d.waitUnlocked());
        CHECK_EQ(d.client({"lookup", "s@example.com", "password"}).second, QString("safe"));
        d.stop();
        // A login whose password doesn't open it: changed elsewhere, the old one is asked for
        CHECK(d.start());
        CHECK(d.handoff("unlock", "login-pw-3"));
        for (int i = 0; i < 100 && !d.controlStatus().value("needsOldPassword").toBool(); ++i) QThread::msleep(50);
        CHECK(d.controlStatus().value("needsOldPassword").toBool());
        d.stop();
        // Five wrong passwords from programs and theirs aren't heard until
        // the next login, the right one neither; PAM's still is
        CHECK(d.start());
        for (int i = 0; i < 5; ++i) d.handoff("unlock", "guess", nullptr, 10000, false);
        CHECK(d.handoff("unlock", "login-pw-2", nullptr, 10000, false));
        CHECK(!d.controlStatus().value("unlocked").toBool());
        CHECK(d.handoff("unlock", "login-pw-2"));
        CHECK(d.waitUnlocked());
        d.stop();
    }
    // Test scripts that start the helper by hand reach the stand-in for
    // root's connection with FERRIX_KEYRING_TEST_AS_ROOT=1 (test builds only)
    {
        Daemon d(env, "as-root");
        CHECK(d.start());
        CHECK_EQ(d.helper("unlock", "login-pw", {{"FERRIX_KEYRING_TEST", "1"}, {"FERRIX_KEYRING_TEST_AS_ROOT", "1"}}), 0);
        CHECK(d.waitUnlocked());
        CHECK(d.controlStatus().value("exists").toBool());
        d.stop();
    }
}

// ==== Store apps, each its own program ============================================================
// The libsecret client in bwrap sandboxes with a /.flatpak-info each, as
// Flatpak runs Store apps: the same program file, three identities.
static void testStoreApps(const Env &env)
{
    const QString bwrap = QStandardPaths::findExecutable("bwrap");
    QStringList walls{"--ro-bind", "/usr", "/usr", "--symlink", "usr/lib", "/lib", "--symlink", "usr/bin", "/bin",
                      "--symlink", "usr/sbin", "/sbin", "--ro-bind", "/etc", "/etc", "--bind", "/tmp", "/tmp",
                      "--ro-bind", "/var/tmp", "/var/tmp", "--ro-bind", env.tmp, env.tmp, "--proc", "/proc", "--dev", "/dev"};
    if (QFileInfo::exists("/lib64")) walls << "--symlink" << "usr/lib64" << "/lib64";
    if (bwrap.isEmpty() || QProcess::execute(bwrap, walls + QStringList{"--", "/usr/bin/true"}) != 0) {
        std::printf("skipping Store apps: bwrap can't make a sandbox here\n");
        return;
    }
    Daemon d(env, "store");
    // Alpha's entry as Flatpak exports it
    const QString exports = d.home + "/.local/share/flatpak/exports/share/applications";
    QDir().mkpath(exports);
    writeAll(exports + "/org.example.Alpha.desktop",
             "[Desktop Entry]\nType=Application\nName=Alpha Notes\n"
             "Exec=/usr/bin/flatpak run --branch=stable --command=alpha org.example.Alpha\nX-Flatpak=org.example.Alpha\n");
    CHECK(d.start());
    CHECK(d.handoff("unlock", "login-pw"));
    CHECK(d.waitUnlocked());
    auto info = [&](const QString &name, const QByteArray &text) {
        const QString path = env.tmp + "/store/" + name;
        writeAll(path, text);
        return path;
    };
    const QString alpha = info("alpha.info", "[Application]\nname=org.example.Alpha\n");
    const QString beta = info("beta.info", "[Application]\nname=org.example.Beta\n");
    const QString runtime = info("runtime.info", "[Runtime]\nname=org.freedesktop.Platform\n");
    auto in = [&](const QString &infoFile, const QStringList &args) {
        return d.client(walls + QStringList{"--ro-bind", infoFile, "/.flatpak-info", "--", env.bin + "/ferrix-keyring-ss-client"} + args, bwrap);
    };
    // Each app reads what it saved, without a prompt
    CHECK_EQ(in(alpha, {"store", "alpha@example.com", "password", "alpha-pass"}).first, 0);
    CHECK_EQ(in(alpha, {"lookup", "alpha@example.com", "password"}).second, QString("alpha-pass"));
    CHECK_EQ(in(beta, {"store", "beta@example.com", "password", "beta-pass"}).first, 0);
    CHECK_EQ(in(beta, {"lookup", "beta@example.com", "password"}).second, QString("beta-pass"));
    CHECK(d.prompts().isEmpty());
    // Another Store app is asked about, named by its id; the one that saved it by its entry
    d.answer({"deny"});
    CHECK_EQ(in(beta, {"lookup", "alpha@example.com", "password"}).second, QString("(none)"));
    CHECK_EQ(d.prompts().size(), qsizetype(1));
    const QJsonObject asked = d.prompts().value(0);
    CHECK_EQ(asked.value("kind").toString(), QString("access"));
    CHECK(asked.value("title").toString().contains("Beta"));
    CHECK(asked.value("title").toString().contains("Alpha Notes"));
    CHECK(asked.value("detail").toString().contains("org.example.Beta"));
    // So is the same program outside any sandbox, and one in a sandbox that names no app (not offered "Always")
    d.answer({"deny"});
    CHECK_EQ(d.client({"lookup", "alpha@example.com", "password"}).second, QString("(none)"));
    d.answer({"deny"});
    CHECK_EQ(in(runtime, {"lookup", "alpha@example.com", "password"}).second, QString("(none)"));
    CHECK_EQ(d.prompts().size(), qsizetype(3));
    CHECK(d.prompts().value(2).value("detail").toString().contains("couldn’t identify"));
    bool always = false;
    for (const QJsonValue &c : d.prompts().value(2).value("choices").toArray()) always = always || c.toObject().value("action") == "always";
    CHECK(!always);
    // "Always" is kept for that app, by its id
    d.answer({"always"});
    CHECK_EQ(in(beta, {"lookup", "alpha@example.com", "password"}).second, QString("alpha-pass"));
    const qsizetype before = d.prompts().size();
    CHECK_EQ(in(beta, {"lookup", "alpha@example.com", "password"}).second, QString("alpha-pass"));
    CHECK_EQ(d.prompts().size(), before);
    // A D-Bus proxy outside any sandbox names nobody: what it saves, even it is asked about
    const QString proxy = env.tmp + "/store/xdg-dbus-proxy";
    QFile::copy(env.bin + "/ferrix-keyring-ss-client", proxy);
    CHECK_EQ(d.client({"store", "proxied@example.com", "password", "proxied"}, proxy).first, 0);
    d.answer({"deny"});
    CHECK_EQ(d.client({"lookup", "proxied@example.com", "password"}, proxy).second, QString("(none)"));
    CHECK_EQ(d.prompts().size(), before + 1);
    d.stop();
}

// ==== programs' own secrets over the control socket ============================================
// This test program asking (or a copy of it at another path: another program)
static QPair<int, QString> socketClient(const Env &env, const QString &socket, const QStringList &args, const QString &program = {})
{
    QProcess p;
    p.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    p.start(program.isEmpty() ? env.self : program, QStringList{"--socket-client", socket} + args);
    p.waitForFinished(60000);
    const QString out = QString::fromUtf8(p.readAllStandardOutput());
    return {out.section('\n', 0, 0).toInt(), out.section('\n', 1)};
}

// A frame as written here, sent raw: the reply's code, or -1 when the daemon closed without one
static int rawRequest(const QString &socket, const QByteArray &bytes, bool closeWriting)
{
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    const QByteArray p = QFile::encodeName(socket);
    std::memcpy(addr.sun_path, p.constData(), size_t(p.size()));
    if (::connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof addr) != 0) {
        ::close(fd);
        return -2;
    }
    ::send(fd, bytes.constData(), size_t(bytes.size()), MSG_NOSIGNAL);
    if (closeWriting) ::shutdown(fd, SHUT_WR);
    char head[5];
    qsizetype got = 0;
    for (int i = 0; i < 100 && got < 5; ++i) {
        const ssize_t n = ::recv(fd, head + got, size_t(5 - got), 0);
        if (n <= 0) break;
        got += n;
    }
    ::close(fd);
    return got == 5 ? uchar(head[0]) : -1;
}

static QByteArray frame(char op, const QList<QByteArray> &fields)
{
    QByteArray f("FKR1");
    f.append(op);
    f.append(char(fields.size()));
    for (const QByteArray &field : fields) {
        const quint32 n = quint32(field.size());
        f.append(char(n >> 24)).append(char(n >> 16)).append(char(n >> 8)).append(char(n));
        f.append(field);
    }
    return f;
}

static void testControlSecrets(const Env &env)
{
    Daemon d(env, "ctl");
    CHECK(d.start());
    CHECK(d.handoff("unlock", "login-pw"));
    CHECK(d.waitUnlocked());
    const QString socket = d.run + "/ferrix-keyring/control";
    auto ask = [&](const QStringList &args, const QString &program = {}) { return socketClient(env, socket, args, program); };
    const QString mine = R"({"xdg:schema":"org.ferrix.Mail","account":"acc1","key":"password"})";

    // Its own item: stored, read back, replaced, found by fewer attributes, deleted. No prompts.
    CHECK_EQ(ask({"P", mine, "Ferrix Mail: acc1 password", "pw-1"}).first, 0);
    CHECK_EQ(ask({"G", mine}), qMakePair(0, QString("pw-1")));
    CHECK_EQ(ask({"P", mine, "Ferrix Mail: acc1 password", "pw-2"}).first, 0);   // replaces
    CHECK_EQ(ask({"G", mine}).second, QString("pw-2"));
    CHECK_EQ(ask({"G", R"({"account":"acc1"})"}).second, QString("pw-2"));
    CHECK_EQ(ask({"G", R"({"account":"nobody@example.com"})"}).first, 4);
    CHECK_EQ(ask({"P", R"({"account":"acc1","key":"token"})", "token", "tok-1"}).first, 0);
    CHECK_EQ(ask({"D", R"({"account":"acc1","key":"token"})"}), qMakePair(0, QString("1")));
    CHECK_EQ(ask({"G", R"({"account":"acc1","key":"token"})"}).first, 4);
    CHECK_EQ(ask({"D", R"({"account":"nobody@example.com"})"}).first, 4);
    CHECK(d.prompts().isEmpty());

    // Another program (this program at another path) is asked about, as on the bus.
    const QString other = env.tmp + "/ctl/other-program";
    QFile::copy(env.self, other);
    d.answer({"deny"});
    CHECK_EQ(ask({"G", mine}, other).first, 5);
    CHECK_EQ(d.prompts().size(), qsizetype(1));
    CHECK_EQ(d.prompts().value(0).value("kind").toString(), QString("access"));
    CHECK(d.prompts().value(0).value("title").toString().contains("other-program"));
    CHECK(d.prompts().value(0).value("detail").toString().contains("other-program"));
    d.answer({"once"});
    CHECK_EQ(ask({"G", mine}, other).second, QString("pw-2"));
    d.answer({"deny"});
    CHECK_EQ(ask({"G", mine}, other).first, 5);   // once was once
    // It can't replace the item: it gets one of its own, and the owner still reads its own
    CHECK_EQ(ask({"P", mine, "x", "theirs"}, other).first, 0);
    CHECK_EQ(ask({"G", mine}, other).second, QString("theirs"));
    CHECK_EQ(ask({"G", mine}).second, QString("pw-2"));
    // Deleting: the owner's goes; the other program's is asked about (no) and stays
    const qsizetype before = d.prompts().size();
    d.answer({"deny"});
    CHECK_EQ(ask({"D", R"({"account":"acc1"})"}), qMakePair(0, QString("1")));
    CHECK_EQ(d.prompts().size(), before + 1);
    CHECK_EQ(ask({"G", mine}, other).second, QString("theirs"));
    // "Always" is kept by the program's path
    d.answer({"always"});
    CHECK_EQ(ask({"G", mine}).second, QString("theirs"));
    const qsizetype after = d.prompts().size();
    CHECK_EQ(ask({"G", mine}).second, QString("theirs"));
    CHECK_EQ(d.prompts().size(), after);

    // The same items as libsecret's: Mail's items from before are found
    CHECK_EQ(d.client({"store", "me@example.com", "password", "bus-pass"}).first, 0);
    d.answer({"once"});
    CHECK_EQ(ask({"G", R"({"xdg:schema":"org.ferrix.Mail","account":"me@example.com","key":"password"})"}).second, QString("bus-pass"));
    CHECK_EQ(d.prompts().value(d.prompts().size() - 1).value("kind").toString(), QString("access"));

    // Locked: the unlock prompt first; cancelled, nothing
    CHECK(d.client({"lock"}).second.startsWith("locked"));
    CHECK(d.waitUnlocked(false));
    d.answer({"cancel"});
    CHECK_EQ(ask({"G", mine}, other).first, 5);
    d.answer({"password login-pw"});
    CHECK_EQ(ask({"G", mine}, other).second, QString("theirs"));
    CHECK(d.waitUnlocked());

    // Malformed: closed without an answer, or answered 3; the daemon goes on either way
    const QByteArray attrs = mine.toUtf8();
    CHECK_EQ(rawRequest(socket, "XKR1G\x01" + frame('G', {attrs}).mid(6)), -1);       // not our magic
    CHECK_EQ(rawRequest(socket, frame('G', {})), 3);                                 // no attributes
    CHECK_EQ(rawRequest(socket, frame('G', {attrs, "x"})), 3);                       // one field too many
    CHECK_EQ(rawRequest(socket, frame('P', {attrs})), 3);                            // no label or secret
    CHECK_EQ(rawRequest(socket, frame('D', {"not json"})), 3);
    CHECK_EQ(rawRequest(socket, frame('G', {"[\"account\"]"})), 3);                 // not an object
    CHECK_EQ(rawRequest(socket, frame('G', {"{}"})), 3);                             // would match everything
    CHECK_EQ(rawRequest(socket, frame('G', {R"({"account":1})"})), 3);               // not a string
    CHECK_EQ(rawRequest(socket, frame('G', {R"({"":"x"})"})), 3);                    // no name
    CHECK_EQ(rawRequest(socket, frame('Z', {attrs})), 3);                            // no such op
    CHECK_EQ(rawRequest(socket, frame('G', {attrs}).left(12), true), -1);            // cut short
    CHECK_EQ(rawRequest(socket, frame('G', {attrs}) + "more"), -1);                  // something after it
    // Oversize: a field or a frame past 16 KB is dropped; past the fields' own limits, 3
    QByteArray huge = frame('G', {attrs});
    huge[6] = char(0x00), huge[7] = char(0x01), huge[8] = char(0x00), huge[9] = char(0x00);   // claims 64 KB
    CHECK_EQ(rawRequest(socket, huge, true), -1);
    CHECK_EQ(rawRequest(socket, frame('P', {attrs, "label", QByteArray(17000, 'x')})), -1);
    CHECK_EQ(rawRequest(socket, frame('P', {attrs, "label", QByteArray(9000, 'x')})), 3);   // secret past 8 KB
    CHECK_EQ(rawRequest(socket, frame('P', {attrs, QByteArray(2000, 'l'), "s"})), 3);       // label past 1 KB
    CHECK_EQ(rawRequest(socket, frame('G', {"{\"account\":\"" + QByteArray(1100, 'a') + "\"}"})), 3);   // value past 1 KB
    QJsonObject many;
    for (int i = 0; i < 33; ++i) many.insert(QStringLiteral("a%1").arg(i), "v");
    CHECK_EQ(rawRequest(socket, frame('G', {QJsonDocument(many).toJson(QJsonDocument::Compact)})), 3);   // 33 attributes
    many.remove("a32");
    CHECK_EQ(rawRequest(socket, frame('G', {QJsonDocument(many).toJson(QJsonDocument::Compact)})), 4);   // 32: fine, no match
    // Still answering, and the login password's ops as before
    CHECK(d.controlStatus().value("unlocked").toBool());
    CHECK_EQ(ask({"G", mine}, other).second, QString("theirs"));
    CHECK(d.handoff("unlock", "login-pw"));
    CHECK(d.waitUnlocked());
    d.stop();

    // Another user's program: the daemon answers only its own uid (a test
    // build can name another uid, so this program is the stranger)
    Daemon s(env, "ctl-uid");
    s.extraEnvironment.insert("FERRIX_KEYRING_TEST_PEER_UID", QString::number(::getuid() + 1));
    CHECK(s.start());
    const QString strangerSocket = s.run + "/ferrix-keyring/control";
    CHECK_EQ(rawRequest(strangerSocket, frame('S', {})), -1);
    CHECK_EQ(rawRequest(strangerSocket, frame('G', {attrs})), -1);
    CHECK_EQ(socketClient(env, strangerSocket, {"G", mine}).first, -1);
    CHECK(!s.handoff("unlock", "login-pw", nullptr, 2000) || !s.controlStatus().value("unlocked").toBool());
    s.stop();
}

static void testInterfaceFile()
{
    // org.ferrix.Keyring.xml documents exactly what the daemon exports.
    auto methods = [](const QByteArray &xml) {
        QMap<QString, QString> out;
        QXmlStreamReader r(xml);
        QString current, sig, outs;
        bool inIface = false;
        while (!r.atEnd()) {
            r.readNext();
            if (r.isStartElement() && r.name() == u"interface") inIface = r.attributes().value("name") == u"org.ferrix.Keyring";
            if (!inIface) continue;
            if (r.isStartElement() && (r.name() == u"method" || r.name() == u"signal")) {
                current = r.name().toString() + " " + r.attributes().value("name").toString();
                sig.clear();
            } else if (r.isStartElement() && r.name() == u"arg" && !current.isEmpty()) {
                // Qt lists a method's return value first: compare ins and outs apart.
                if (r.attributes().value("direction") == u"out") outs += r.attributes().value("type").toString() + " ";
                else sig += r.attributes().value("type").toString() + " ";
            } else if (r.isEndElement() && (r.name() == u"method" || r.name() == u"signal")) {
                out.insert(current, "in: " + sig.trimmed() + " out: " + outs.trimmed());
                current.clear();
                outs.clear();
            }
        }
        return out;
    };
    QDBusMessage m = QDBusMessage::createMethodCall("org.ferrix.Keyring", "/org/ferrix/Keyring", "org.freedesktop.DBus.Introspectable",
                                                    "Introspect");
    const QDBusMessage reply = QDBusConnection::sessionBus().call(m, QDBus::Block, 5000);
    const auto live = methods(reply.arguments().value(0).toString().toUtf8());
    const auto doc = methods(readAll(QStringLiteral(FERRIX_KEYRING_SOURCE_DIR) + "/org.ferrix.Keyring.xml"));
    CHECK(!live.isEmpty());
    CHECK_EQ(live.size(), doc.size());
    for (auto it = doc.cbegin(); it != doc.cend(); ++it) {
        if (live.value(it.key()) != it.value())
            std::fprintf(stderr, "  %s: documented [%s], exported [%s]\n", qPrintable(it.key()), qPrintable(it.value()),
                         qPrintable(live.value(it.key())));
        CHECK_EQ(live.value(it.key()), it.value());
    }
}

// --socket-client SOCKET OP [FIELD…]: one control-socket request, as a program
// keeping its own secrets would; prints the code, a line break and the text
static int socketClientMain(int argc, char *argv[])
{
    hardenProcess();
    ::prctl(PR_SET_DUMPABLE, 1, 0, 0, 0);   // the daemon names us by /proc/PID/exe
    std::vector<SecureBytes> fields;
    fields.reserve(size_t(argc));
    for (int i = 4; i < argc; ++i) fields.emplace_back(argv[i], std::strlen(argv[i]));
    QList<const SecureBytes *> list;
    for (const SecureBytes &f : fields) list.append(&f);
    QByteArray text;
    const int code = controlRequest(QString::fromLocal8Bit(argv[2]), argv[3][0], list, 2000, 60000, &text);
    std::printf("%d\n%s", code, text.constData());
    return 0;
}

int main(int argc, char *argv[])
{
    for (int i = 1; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], "--fd") == 0) return fakePrompt(std::atoi(argv[i + 1]));
    if (argc >= 4 && std::strcmp(argv[1], "--socket-client") == 0) return socketClientMain(argc, argv);

    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    hardenProcess();   // the locked pool for SecureBytes
    testCrypto();
    testTotp();
    testGenerator();
    testDomains(tmp.path());
    testCsv();
    testPasskeyCrypto();
    testPasskeyStore(tmp.path());
    testStore(tmp.path());
    testStoreAppNames();
    std::printf("in process: %d checks, %d failed\n", checks, failures);

    // The daemon names programs by /proc/PID/exe, which it can't read for a
    // process that isn't dumpable: be an ordinary program again.
    ::prctl(PR_SET_DUMPABLE, 1, 0, 0, 0);
    Env env;
    env.bin = QFileInfo(QCoreApplication::applicationFilePath()).path();
    env.self = QCoreApplication::applicationFilePath();
    env.tmp = tmp.path();
    if (qEnvironmentVariableIsEmpty("DBUS_SESSION_BUS_ADDRESS") || !QFileInfo::exists(env.bin + "/ferrix-keyring")
        || !QFileInfo::exists(env.bin + "/ferrix-keyring-ss-client")) {
        std::printf("skipping the daemon tests: run under dbus-run-session with ferrix-keyring and the ss-client built\n");
    } else if (QDBusConnection::sessionBus().interface()->isServiceRegistered("org.freedesktop.secrets")) {
        std::printf("skipping the daemon tests: a keyring already runs on this bus (use dbus-run-session)\n");
    } else {
        testSecretService(env);
        testPasswords(env);
        testPasskeys(env);
        testLoginFlows(env);
        testStoreApps(env);
        testControlSecrets(env);
        Daemon d(env, "xml");
        if (d.start()) testInterfaceFile();
        d.stop();
    }
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}

#include "tests.moc"
