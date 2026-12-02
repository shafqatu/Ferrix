#pragma once
// S/MIME with OpenSSL's CMS: reading (verify multipart/signed and opaque
// signed-data, decrypt enveloped-data with the person's own key) and writing
// (detached SHA-256 signatures, AES-256-CBC envelopes).
#include "certstore.h"

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>

namespace mail::smime
{
struct Signature
{
    bool present = false;
    QString state;        // good, warn, bad
    // ok, expiredsince, untrusted, selfsigned, expired, notyet, purpose, nocert,
    // tampered, distrusted, mismatch
    QString code;
    QString detail;       // OpenSSL's own words, for "Certificate details"
    QString signerName, signerEmail, issuer;
    QStringList certEmails;
    QDateTime validFrom, validUntil, signedAt;
    QString fingerprint;
    QByteArray certPem;
    bool saved = false;   // the signer's certificate is in people/
};

struct Layers
{
    QByteArray content;               // the innermost MIME entity, to show
    bool signedMsg = false;
    bool encrypted = false;
    bool decrypted = false;
    QString decryptProblem;           // nokey, locked, error ("" when fine)
    QString decryptedWith;            // the identity's name
    Signature sig;
};

/**
 * Take S/MIME layers off a message (or entity): decrypt with the person's
 * keys, verify signatures against the system's and the person's authorities.
 * fromEmail is checked against the signer's certificate. With saveSigner,
 * a good signer's certificate is kept in people/ (so replies can be encrypted).
 */
Layers unwrap(const QByteArray &message, const QString &fromEmail, const CertStore &store, bool saveSigner);

/** A multipart/signed entity (headers and body) around this entity. */
QByteArray sign(const QByteArray &entity, X509 *cert, EVP_PKEY *key, STACK_OF(X509) *chain, QString *error);

/** An application/pkcs7-mime enveloped-data entity of this entity, for these certificates. */
QByteArray encrypt(const QByteArray &entity, const QList<X509 *> &recipients, QString *error);
}
