#pragma once
// Passkeys (WebAuthn), the keyring's side: the key pair, the bytes a site
// checks, and which site may use which passkey. Everything a site receives is
// built here, inside the daemon, so the private key never leaves it and the
// site named in what is signed is the one the browser reported.
//
//   - Keys: ECDSA P-256 with SHA-256 (COSE -7, "ES256"). The private key is
//     kept as PKCS#8 DER in a secret field of the item ("passkey"), sealed to
//     the passwords collection's public key like every other secret.
//   - Attestation: "none", with a zero AAGUID, so a passkey says nothing
//     about this computer.
//   - Flags: user present and user verified (the login password, typed now or
//     within the five minutes the person allowed); not backed up and not
//     eligible for it (no sync: the only way out is the locked export).
//   - Signature counter: always 0 ("no counter" in WebAuthn), as synced
//     passkeys have it.
//   - Client data: built here from the origin the browser reported (never
//     what the page claims), in the order the spec's limited verification
//     expects: type, challenge, origin, crossOrigin[, topOrigin].
#include "secure.h"

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace keyring::passkey
{
constexpr int kEs256 = -7;
constexpr quint8 kUserPresent = 0x01;
constexpr quint8 kUserVerified = 0x04;
constexpr quint8 kAttested = 0x40;

QString b64url(const QByteArray &bytes);
/** Strict: only A–Z a–z 0–9 - _ and no padding. Empty result and ok=false otherwise. */
QByteArray fromB64url(const QString &text, bool *ok = nullptr);

struct KeyPair
{
    SecureBytes privateKey;   // PKCS#8 DER
    QByteArray cose;          // the COSE_Key a site stores (EC2, P-256, ES256)
    QByteArray spki;          // SubjectPublicKeyInfo DER (getPublicKey())
};
/** A fresh P-256 key pair; false if OpenSSL failed. */
bool generate(KeyPair *out);
/** ES256 signature (ASN.1 DER) over data with the PKCS#8 key; empty on failure. */
QByteArray sign(const SecureBytes &privateKey, const QByteArray &data);
/** For tests and checks: does an SPKI public key verify this signature? */
bool verify(const QByteArray &spki, const QByteArray &data, const QByteArray &signature);
/** The COSE key of an SPKI public key (P-256 only); empty otherwise. */
QByteArray coseFromSpki(const QByteArray &spki);

/**
 * May a page from `origin` use passkeys for `rpId`?
 * origin: "https://host[:port]" (or http://localhost), as the browser
 * reported it. rpId: the page's choice, or "" for the origin's own host.
 * On success `rpIdOut` is the RP ID in the canonical form passkeys are kept
 * under (lower-case, ASCII). On failure `why` says what is wrong.
 * The rules (WebAuthn §5.1.3, step 8, and §5.1.4): a secure origin; a
 * domain, not an IP address; the RP ID is the origin's host or a domain the
 * host is under, but never a public suffix ("co.uk", "github.io").
 */
bool checkSite(const QString &origin, const QString &rpId, QString *rpIdOut, QString *why);
/** The host of an origin as checkSite reads it ("" if it isn't one). */
QString hostOf(const QString &origin);
/** Two origins of one site (one registrable domain): frames on the same site may use passkeys. */
bool sameSite(const QString &originA, const QString &originB);

/** CollectedClientData as JSON text (§5.8.1), with fields in the spec's order. */
QByteArray clientData(const QString &type, const QByteArray &challenge, const QString &origin, bool crossOrigin,
                      const QString &topOrigin = QString());
/** authenticatorData: SHA-256(rpId) ‖ flags ‖ counter ‖ attestedCredentialData. */
QByteArray authenticatorData(const QString &rpId, quint8 flags, quint32 counter, const QByteArray &attested = QByteArray());
/** attestedCredentialData: AAGUID (zero) ‖ length ‖ credential id ‖ COSE key. */
QByteArray attestedCredential(const QByteArray &credentialId, const QByteArray &cose);
/** The attestation object for "none": {"fmt": "none", "attStmt": {}, "authData": …} in CBOR. */
QByteArray attestationNone(const QByteArray &authData);
}
