#include "totp.h"

#include <openssl/evp.h>
#include <openssl/hmac.h>

#include <QUrl>
#include <QUrlQuery>

#include <cstring>

namespace keyring::totp
{
bool base32Decode(const QString &text, SecureBytes *out)
{
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
    SecureBytes buf(size_t(text.size()) * 5 / 8 + 1);
    size_t n = 0;
    quint32 bits = 0;
    int count = 0;
    for (QChar c : text) {
        if (c == ' ' || c == '-' || c == '=') continue;
        const char ch = c.toUpper().toLatin1();
        const char *pos = ch ? std::strchr(alphabet, ch) : nullptr;
        if (!pos) return false;
        bits = (bits << 5) | quint32(pos - alphabet);
        count += 5;
        if (count >= 8) {
            buf.data()[n++] = uchar(bits >> (count - 8));
            count -= 8;
        }
    }
    if (n == 0) return false;
    buf.truncate(n);
    *out = std::move(buf);
    return true;
}

QString base32Encode(const QByteArray &data)
{
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
    QString out;
    quint32 bits = 0;
    int count = 0;
    for (char byte : data) {
        bits = (bits << 8) | uchar(byte);
        count += 8;
        while (count >= 5) {
            out += QLatin1Char(alphabet[(bits >> (count - 5)) & 31]);
            count -= 5;
        }
    }
    if (count > 0) out += QLatin1Char(alphabet[(bits << (5 - count)) & 31]);
    return out;
}

bool parse(const QString &text, Params *out)
{
    const QString t = text.trimmed();
    Params p;
    if (t.startsWith(QLatin1String("otpauth://"), Qt::CaseInsensitive)) {
        const QUrl url(t);
        if (!url.isValid() || url.host().compare("totp", Qt::CaseInsensitive) != 0) return false;
        const QUrlQuery q(url);
        if (!base32Decode(q.queryItemValue("secret", QUrl::FullyDecoded), &p.secret)) return false;
        const QString alg = q.queryItemValue("algorithm").toUpper();
        if (!alg.isEmpty()) p.algorithm = alg;
        if (q.hasQueryItem("digits")) p.digits = q.queryItemValue("digits").toInt();
        if (q.hasQueryItem("period")) p.period = q.queryItemValue("period").toInt();
        p.issuer = q.queryItemValue("issuer", QUrl::FullyDecoded);
        QString label = url.path(QUrl::FullyDecoded);
        if (label.startsWith('/')) label.remove(0, 1);
        if (label.contains(':')) {
            if (p.issuer.isEmpty()) p.issuer = label.section(':', 0, 0).trimmed();
            label = label.section(':', 1).trimmed();
        }
        p.account = label;
    } else if (!base32Decode(t, &p.secret)) {
        return false;
    }
    if (p.algorithm != "SHA1" && p.algorithm != "SHA256" && p.algorithm != "SHA512") return false;
    if (p.digits < 6 || p.digits > 8 || p.period < 1 || p.period > 300) return false;
    *out = std::move(p);
    return true;
}

QString code(const Params &p, qint64 unixTime)
{
    if (p.secret.isEmpty() || unixTime < 0) return {};
    const EVP_MD *md = p.algorithm == "SHA256" ? EVP_sha256() : p.algorithm == "SHA512" ? EVP_sha512() : EVP_sha1();
    const quint64 counter = quint64(unixTime) / quint64(p.period);
    unsigned char msg[8];
    for (int i = 7; i >= 0; --i) msg[7 - i] = uchar(counter >> (i * 8));
    unsigned char mac[EVP_MAX_MD_SIZE];
    unsigned int len = 0;
    if (!HMAC(md, p.secret.data(), int(p.secret.size()), msg, sizeof msg, mac, &len) || len < 20) return {};
    // RFC 4226 dynamic truncation
    const int offset = mac[len - 1] & 0x0f;
    const quint32 value = (quint32(mac[offset] & 0x7f) << 24) | (quint32(mac[offset + 1]) << 16)
                          | (quint32(mac[offset + 2]) << 8) | quint32(mac[offset + 3]);
    quint32 mod = 1;
    for (int i = 0; i < p.digits; ++i) mod *= 10;
    OPENSSL_cleanse(mac, sizeof mac);
    return QString::number(value % mod).rightJustified(p.digits, '0');
}

int secondsLeft(const Params &p, qint64 unixTime) { return p.period - int(unixTime % p.period); }

QString toUri(const Params &p)
{
    QUrl url;
    url.setScheme("otpauth");
    url.setHost("totp");
    const QString label = p.issuer.isEmpty() ? p.account : (p.account.isEmpty() ? p.issuer : p.issuer + ":" + p.account);
    url.setPath("/" + label);
    QUrlQuery q;
    q.addQueryItem("secret", base32Encode(p.secret.toByteArray()));
    if (!p.issuer.isEmpty()) q.addQueryItem("issuer", QString::fromLatin1(QUrl::toPercentEncoding(p.issuer)));
    if (p.algorithm != "SHA1") q.addQueryItem("algorithm", p.algorithm);
    if (p.digits != 6) q.addQueryItem("digits", QString::number(p.digits));
    if (p.period != 30) q.addQueryItem("period", QString::number(p.period));
    url.setQuery(q);
    return url.toString(QUrl::FullyEncoded);
}
}
