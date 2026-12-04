#include "passkey.h"

#include "crypto.h"
#include "domains.h"

#include <QRegularExpression>
#include <QUrl>

#include <openssl/core_names.h>
#include <openssl/evp.h>
#include <openssl/x509.h>

#include <memory>

namespace keyring::passkey
{
namespace
{
struct PkeyFree { void operator()(EVP_PKEY *k) const { EVP_PKEY_free(k); } };
struct MdCtxFree { void operator()(EVP_MD_CTX *c) const { EVP_MD_CTX_free(c); } };
struct P8Free { void operator()(PKCS8_PRIV_KEY_INFO *p) const { PKCS8_PRIV_KEY_INFO_free(p); } };
using Pkey = std::unique_ptr<EVP_PKEY, PkeyFree>;
using MdCtx = std::unique_ptr<EVP_MD_CTX, MdCtxFree>;

const unsigned char *u(const QByteArray &b) { return reinterpret_cast<const unsigned char *>(b.constData()); }

// ---- CBOR, only the little a COSE key and a "none" attestation need ---------------------------------
void cborHead(QByteArray &out, quint8 major, quint64 n)
{
    const quint8 m = quint8(major << 5);
    if (n < 24) out.append(char(m | n));
    else if (n < 0x100) out.append(char(m | 24)).append(char(n));
    else if (n < 0x10000) out.append(char(m | 25)).append(char(n >> 8)).append(char(n & 0xff));
    else {
        out.append(char(m | 26));
        for (int s = 24; s >= 0; s -= 8) out.append(char((n >> s) & 0xff));
    }
}
void cborInt(QByteArray &out, qint64 v)
{
    if (v >= 0) cborHead(out, 0, quint64(v));
    else cborHead(out, 1, quint64(-1 - v));
}
void cborBytes(QByteArray &out, const QByteArray &b)
{
    cborHead(out, 2, quint64(b.size()));
    out.append(b);
}
void cborText(QByteArray &out, const char *s)
{
    const QByteArray b(s);
    cborHead(out, 3, quint64(b.size()));
    out.append(b);
}

/** The uncompressed point 04 ‖ x ‖ y of a P-256 key; empty otherwise. */
QByteArray pointOf(EVP_PKEY *key)
{
    unsigned char buf[133];
    size_t len = 0;
    if (EVP_PKEY_get_octet_string_param(key, OSSL_PKEY_PARAM_ENCODED_PUBLIC_KEY, buf, sizeof buf, &len) != 1) return {};
    if (len != 65 || buf[0] != 0x04) return {};
    return QByteArray(reinterpret_cast<const char *>(buf), int(len));
}

bool isP256(EVP_PKEY *key)
{
    char group[64] = {};
    size_t len = 0;
    return EVP_PKEY_is_a(key, "EC") && EVP_PKEY_get_utf8_string_param(key, OSSL_PKEY_PARAM_GROUP_NAME, group, sizeof group, &len) == 1
           && (qstrcmp(group, "prime256v1") == 0 || qstrcmp(group, "P-256") == 0);
}

QByteArray coseOfPoint(const QByteArray &point)
{
    // {1: 2 (EC2), 3: -7 (ES256), -1: 1 (P-256), -2: x, -3: y}, keys in CTAP's canonical order
    QByteArray out;
    cborHead(out, 5, 5);
    cborInt(out, 1), cborInt(out, 2);
    cborInt(out, 3), cborInt(out, kEs256);
    cborInt(out, -1), cborInt(out, 1);
    cborInt(out, -2), cborBytes(out, point.mid(1, 32));
    cborInt(out, -3), cborBytes(out, point.mid(33, 32));
    return out;
}

bool isIpAddress(const QString &host)
{
    if (host.startsWith('[') || host.contains(':')) return true;
    static const QRegularExpression numeric(QStringLiteral("^[0-9.]+$"));
    if (numeric.match(host).hasMatch()) return true;
    // "1.2.3.0x7f" and other forms browsers read as addresses: a last label of digits or hex
    static const QRegularExpression lastNumeric(QStringLiteral("(^|\\.)(0x[0-9a-f]*|[0-9]+)$"));
    return lastNumeric.match(host).hasMatch();
}

bool isDomain(const QString &s)
{
    static const QRegularExpression shape(QStringLiteral("^[a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?(\\.[a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?)*$"));
    return !s.isEmpty() && s.size() <= 253 && shape.match(s).hasMatch();
}

QByteArray jsonString(const QString &s)
{
    QByteArray out("\"");
    for (const char c : s.toUtf8()) {
        if (c == '"') out.append("\\\"");
        else if (c == '\\') out.append("\\\\");
        else if (static_cast<unsigned char>(c) < 0x20) out.append(QByteArray("\\u00") + QByteArray::number(uchar(c), 16).rightJustified(2, '0'));
        else out.append(c);
    }
    return out.append('"');
}
}

QString b64url(const QByteArray &bytes)
{
    return QString::fromLatin1(bytes.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

QByteArray fromB64url(const QString &text, bool *ok)
{
    static const QRegularExpression shape(QStringLiteral("^[A-Za-z0-9_-]*$"));
    const bool shaped = shape.match(text).hasMatch() && text.size() % 4 != 1;
    if (ok) *ok = shaped;
    if (!shaped) return {};
    const auto r = QByteArray::fromBase64Encoding(text.toLatin1(), QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
    if (ok) *ok = bool(r);
    return r ? *r : QByteArray();
}

// ---- keys ------------------------------------------------------------------------------------------
bool generate(KeyPair *out)
{
    Pkey key(EVP_PKEY_Q_keygen(nullptr, nullptr, "EC", "P-256"));
    if (!key) return false;
    const QByteArray point = pointOf(key.get());
    if (point.isEmpty()) return false;
    const int spkiLen = i2d_PUBKEY(key.get(), nullptr);
    if (spkiLen <= 0) return false;
    QByteArray spki(spkiLen, Qt::Uninitialized);
    unsigned char *sp = reinterpret_cast<unsigned char *>(spki.data());
    if (i2d_PUBKEY(key.get(), &sp) != spkiLen) return false;

    std::unique_ptr<PKCS8_PRIV_KEY_INFO, P8Free> p8(EVP_PKEY2PKCS8(key.get()));
    if (!p8) return false;
    const int len = i2d_PKCS8_PRIV_KEY_INFO(p8.get(), nullptr);
    if (len <= 0) return false;
    // Written straight into locked memory.
    SecureBytes der{size_t(len)};
    unsigned char *p = der.data();
    if (i2d_PKCS8_PRIV_KEY_INFO(p8.get(), &p) != len) return false;
    out->privateKey = std::move(der);
    out->cose = coseOfPoint(point);
    out->spki = spki;
    return true;
}

QByteArray sign(const SecureBytes &privateKey, const QByteArray &data)
{
    const unsigned char *p = privateKey.data();
    Pkey key(d2i_AutoPrivateKey(nullptr, &p, long(privateKey.size())));
    if (!key || !isP256(key.get())) return {};
    MdCtx ctx(EVP_MD_CTX_new());
    size_t len = 0;
    if (!ctx || EVP_DigestSignInit(ctx.get(), nullptr, EVP_sha256(), nullptr, key.get()) != 1
        || EVP_DigestSign(ctx.get(), nullptr, &len, u(data), size_t(data.size())) != 1)
        return {};
    QByteArray sig(int(len), Qt::Uninitialized);
    if (EVP_DigestSign(ctx.get(), reinterpret_cast<unsigned char *>(sig.data()), &len, u(data), size_t(data.size())) != 1) return {};
    sig.truncate(int(len));
    return sig;
}

bool verify(const QByteArray &spki, const QByteArray &data, const QByteArray &signature)
{
    const unsigned char *p = u(spki);
    Pkey key(d2i_PUBKEY(nullptr, &p, long(spki.size())));
    MdCtx ctx(EVP_MD_CTX_new());
    return key && ctx && EVP_DigestVerifyInit(ctx.get(), nullptr, EVP_sha256(), nullptr, key.get()) == 1
           && EVP_DigestVerify(ctx.get(), u(signature), size_t(signature.size()), u(data), size_t(data.size())) == 1;
}

QByteArray coseFromSpki(const QByteArray &spki)
{
    const unsigned char *p = u(spki);
    Pkey key(d2i_PUBKEY(nullptr, &p, long(spki.size())));
    if (!key || !isP256(key.get())) return {};
    const QByteArray point = pointOf(key.get());
    return point.isEmpty() ? QByteArray() : coseOfPoint(point);
}

// ---- which site ---------------------------------------------------------------------------------------
QString hostOf(const QString &origin)
{
    // Browsers write origins in lower case and in ASCII (IDN as xn--).
    static const QRegularExpression shape(QStringLiteral("^(https?)://([a-z0-9.-]+|\\[[0-9a-f:.]+\\])(:[0-9]{1,5})?$"));
    const auto m = shape.match(origin);
    if (!m.hasMatch() || origin.size() > 300) return {};
    return m.captured(2);
}

bool checkSite(const QString &origin, const QString &rpId, QString *rpIdOut, QString *why)
{
    auto no = [why](const QString &text) {
        if (why) *why = text;
        return false;
    };
    const QString host = hostOf(origin);
    if (host.isEmpty()) return no(QStringLiteral("not a web page's origin"));
    const bool local = host == QLatin1String("localhost") || host.endsWith(QLatin1String(".localhost"));
    if (!origin.startsWith(QLatin1String("https://")) && !local) return no(QStringLiteral("passkeys need a secure (https) page"));
    if (isIpAddress(host)) return no(QStringLiteral("an IP address can't have passkeys"));
    if (!isDomain(host)) return no(QStringLiteral("not a domain"));
    QString rp = rpId;
    if (rp.isEmpty()) rp = host;
    else rp = QString::fromLatin1(QUrl::toAce(rp)).toLower();
    if (!isDomain(rp)) return no(QStringLiteral("the RP ID isn't a domain"));
    if (host != rp && !host.endsWith(u'.' + rp)) return no(QStringLiteral("the page isn't on %1").arg(rp));
    if (host != rp) {
        // Up to the site's registrable domain, never a public suffix above it.
        const QString registrable = domains::registrableDomain(host);
        if (registrable.isEmpty() || (rp != registrable && !rp.endsWith(u'.' + registrable)))
            return no(QStringLiteral("%1 is a public suffix").arg(rp));
    }
    if (rpIdOut) *rpIdOut = rp;
    return true;
}

bool sameSite(const QString &originA, const QString &originB)
{
    const QString a = hostOf(originA), b = hostOf(originB);
    if (a.isEmpty() || b.isEmpty()) return false;
    if (a == b) return true;
    if (isIpAddress(a) || isIpAddress(b) || !a.contains('.') || !b.contains('.')) return false;
    const QString ra = domains::registrableDomain(a);
    return !ra.isEmpty() && ra == domains::registrableDomain(b);
}

// ---- what a site checks ------------------------------------------------------------------------------
QByteArray clientData(const QString &type, const QByteArray &challenge, const QString &origin, bool crossOrigin, const QString &topOrigin)
{
    QByteArray json = "{\"type\":" + jsonString(type) + ",\"challenge\":" + jsonString(b64url(challenge)) + ",\"origin\":" + jsonString(origin)
                      + ",\"crossOrigin\":" + (crossOrigin ? "true" : "false");
    if (crossOrigin && !topOrigin.isEmpty()) json += ",\"topOrigin\":" + jsonString(topOrigin);
    return json + '}';
}

QByteArray authenticatorData(const QString &rpId, quint8 flags, quint32 counter, const QByteArray &attested)
{
    QByteArray out = crypto::sha256(rpId.toUtf8());
    out.append(char(flags));
    for (int s = 24; s >= 0; s -= 8) out.append(char((counter >> s) & 0xff));
    out.append(attested);
    return out;
}

QByteArray attestedCredential(const QByteArray &credentialId, const QByteArray &cose)
{
    QByteArray out(16, '\0');   // AAGUID: zero, as "none" attestation asks
    out.append(char((credentialId.size() >> 8) & 0xff)).append(char(credentialId.size() & 0xff));
    out.append(credentialId).append(cose);
    return out;
}

QByteArray attestationNone(const QByteArray &authData)
{
    // Canonical CBOR: keys by length, then bytes: "fmt", "attStmt", "authData".
    QByteArray out;
    cborHead(out, 5, 3);
    cborText(out, "fmt"), cborText(out, "none");
    cborText(out, "attStmt"), cborHead(out, 5, 0);
    cborText(out, "authData"), cborBytes(out, authData);
    return out;
}
}
