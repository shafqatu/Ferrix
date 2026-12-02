#pragma once
// Verification codes (RFC 6238 TOTP): from an otpauth:// link, as sites show
// in their QR codes, or a bare base32 secret.
#include "secure.h"

#include <QString>

namespace keyring::totp
{
struct Params
{
    SecureBytes secret;
    QString algorithm = "SHA1";   // SHA1, SHA256, SHA512
    int digits = 6;               // 6 or 8 (7 allowed too)
    int period = 30;              // seconds
    QString issuer, account;
};

/** Base32 (RFC 4648, case and spaces ignored, padding optional). */
bool base32Decode(const QString &text, SecureBytes *out);
QString base32Encode(const QByteArray &data);
/** From an otpauth://totp/… link or a bare base32 secret. */
bool parse(const QString &text, Params *out);
/** The code at a Unix time. "" on bad parameters. */
QString code(const Params &params, qint64 unixTime);
/** Seconds until the code changes. */
int secondsLeft(const Params &params, qint64 unixTime);
/** A canonical otpauth link for storage (secret in upper-case base32). */
QString toUri(const Params &params);
}
