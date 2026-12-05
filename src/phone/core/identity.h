#pragma once
// This computer as KDE Connect phones know it: a device id (32 letters and
// digits, as the protocol asks) and an EC P-256 key with a self-signed
// certificate whose Common Name is that id (protocol 8 checks it). Made once
// and kept in the phone link's own folder (identity/, 0600 files in a 0700
// folder): a new key would be a new computer to every phone, which would
// have to be linked again.
#include <QSslCertificate>
#include <QSslKey>
#include <QString>

namespace phone
{
class Identity
{
  public:
    /** Load from @dir, or make a new one there. False (and error()) if neither works. */
    bool load(const QString &dir);
    QString id() const { return m_id; }
    QSslCertificate certificate() const { return m_cert; }
    QSslKey key() const { return m_key; }
    QString error() const { return m_error; }

    /** Make a key and certificate for @id in memory (tests, and load()). */
    static bool make(const QString &id, QByteArray *keyPem, QByteArray *certPem);

  private:
    QString m_id, m_error;
    QSslCertificate m_cert;
    QSslKey m_key;
};

/**
 * The key both screens show while linking (protocol 8): the first 8 hex
 * characters, upper case, of SHA-256 over both certificates' public keys
 * (DER, the larger one first) and the pairing request's time in seconds
 * as decimal text. "4F9AC21E" (shown as "4F9A C21E").
 */
QString verificationKey(const QSslCertificate &mine, const QSslCertificate &theirs, qint64 timestamp);
/** A pairing request's time is within 30 minutes of now (else it's thrown away). */
bool freshPairing(qint64 timestamp, qint64 now);
}
