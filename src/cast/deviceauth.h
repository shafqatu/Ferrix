#pragma once
// Is this TV a genuine Google Cast device? The same check Chrome makes
// (openscreen's cast_auth_util.cc): after the TLS handshake we send a random
// nonce; the device answers with a signature over the nonce and its own TLS
// certificate, made with a key whose certificate leads, through the device's
// intermediates, to one of Google's two Cast roots (roots/, vendored from
// openscreen). A device that can't do this is "Not proven" and Cast asks the
// person before sending it anything.
//
// What it proves: the TLS link ends in hardware that holds a Cast device key.
// What it doesn't: which TV in the house it is (names are the owner's), or
// that the key was never stolen (revocation lists are optional in Chrome too,
// and not checked here).
#include <QByteArray>
#include <QString>

namespace deviceauth
{
struct Result
{
    bool genuine = false;
    bool audioOnly = false;   // the chain carries Google's audio-only policy (speakers, groups)
    QString why;              // empty when genuine; else what failed, for the log and the panel
    QString subject;          // the device certificate's common name, for the log
};

/** A fresh 16-byte nonce. */
QByteArray makeNonce();

/** DeviceAuthMessage { challenge { RSASSA_PKCS1v15, nonce, SHA256 } }, serialised. */
QByteArray challenge(const QByteArray &nonce);

/**
 * Checks a DeviceAuthMessage the device sent back. peerCertDer is the TLS
 * certificate the device presented on this very connection; nowSecs the
 * time to check validity at (seconds since 1970).
 */
Result verify(const QByteArray &reply, const QByteArray &nonce, const QByteArray &peerCertDer, qint64 nowSecs);
/** The same against other roots instead of Google's (the tests' own made-up chain). */
Result verifyWithRoots(const QByteArray &reply, const QByteArray &nonce, const QByteArray &peerCertDer, qint64 nowSecs, const QByteArray &rootsPem);

/** The Cast roots as PEM (from the resources), for tests. */
QByteArray rootsPem();
}
