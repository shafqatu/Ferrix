#include "deviceauth.h"

#include "pb.h"

#include <QFile>
#include <QRandomGenerator>

#include <openssl/asn1.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/obj_mac.h>
#include <openssl/objects.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

#include <memory>

namespace deviceauth
{
namespace
{
// cast_channel.proto
enum : int { RSASSA_PKCS1v15 = 1, RSASSA_PSS = 2 };
enum : int { SHA1 = 0, SHA256 = 1 };

// A device's TLS certificate is made afresh and lives a few days at most;
// openscreen refuses longer ones (kMaxSelfSignedCertLifetimeInDays).
constexpr qint64 kMaxTlsCertLifetime = 4 * 24 * 3600;
// Google's audio-only Cast policy: a chain that carries it may play sound only
constexpr const char *kAudioOnlyOid = "1.3.6.1.4.1.11129.2.5.2";

template<typename T, void (*F)(T *)>
struct Free {
    void operator()(T *p) const { F(p); }
};
using X509Ptr = std::unique_ptr<X509, Free<X509, X509_free>>;
using StorePtr = std::unique_ptr<X509_STORE, Free<X509_STORE, X509_STORE_free>>;
using CtxPtr = std::unique_ptr<X509_STORE_CTX, Free<X509_STORE_CTX, X509_STORE_CTX_free>>;
using MdCtxPtr = std::unique_ptr<EVP_MD_CTX, Free<EVP_MD_CTX, EVP_MD_CTX_free>>;
void freeStack(STACK_OF(X509) *s) { sk_X509_pop_free(s, X509_free); }
using StackPtr = std::unique_ptr<STACK_OF(X509), Free<STACK_OF(X509), freeStack>>;

X509Ptr fromDer(const QByteArray &der)
{
    const auto *p = reinterpret_cast<const unsigned char *>(der.constData());
    X509 *x = d2i_X509(nullptr, &p, der.size());
    // Trailing bytes would mean the field held something else as well
    if (x && p != reinterpret_cast<const unsigned char *>(der.constData()) + der.size()) {
        X509_free(x);
        return X509Ptr();
    }
    return X509Ptr(x);
}

qint64 toSecs(const ASN1_TIME *t)
{
    struct tm tm {};
    if (!t || ASN1_TIME_to_tm(t, &tm) != 1) return -1;
    return qint64(timegm(&tm));
}

QString commonName(X509 *x)
{
    char buf[256] = {};
    X509_NAME_get_text_by_NID(X509_get_subject_name(x), NID_commonName, buf, sizeof buf - 1);
    return QString::fromUtf8(buf);
}

bool hasPolicy(X509 *x, const ASN1_OBJECT *oid)
{
    auto *policies = static_cast<CERTIFICATEPOLICIES *>(X509_get_ext_d2i(x, NID_certificate_policies, nullptr, nullptr));
    if (!policies) return false;
    bool found = false;
    for (int i = 0; i < sk_POLICYINFO_num(policies) && !found; ++i)
        found = OBJ_cmp(sk_POLICYINFO_value(policies, i)->policyid, oid) == 0;
    CERTIFICATEPOLICIES_free(policies);
    return found;
}

StorePtr storeFromPem(const QByteArray &pem)
{
    StorePtr store(X509_STORE_new());
    BIO *bio = BIO_new_mem_buf(pem.constData(), int(pem.size()));
    int n = 0;
    while (X509 *x = PEM_read_bio_X509(bio, nullptr, nullptr, nullptr)) {
        X509_STORE_add_cert(store.get(), x);
        X509_free(x);
        ++n;
    }
    BIO_free(bio);
    ERR_clear_error();   // the read that ended the loop left "no start line" behind
    return n > 0 ? std::move(store) : StorePtr();
}

Result fail(const QString &why)
{
    Result r;
    r.why = why;
    return r;
}
}

QByteArray makeNonce()
{
    QByteArray n(16, Qt::Uninitialized);
    QRandomGenerator::system()->generate(reinterpret_cast<quint32 *>(n.data()), reinterpret_cast<quint32 *>(n.data() + n.size()));
    return n;
}

QByteArray challenge(const QByteArray &nonce)
{
    pb::Writer c;
    c.number(1, RSASSA_PKCS1v15);
    c.bytes(2, nonce);
    c.number(3, SHA256);
    pb::Writer msg;
    msg.bytes(1, c.data());
    return msg.data();
}

QByteArray rootsPem()
{
    QByteArray all;
    for (const char *name : {":/cast/roots/cast-root-ca.pem", ":/cast/roots/eureka-root-ca.pem"}) {
        QFile f(QString::fromLatin1(name));
        if (f.open(QIODevice::ReadOnly)) all += f.readAll();
    }
    return all;
}

Result verify(const QByteArray &reply, const QByteArray &nonce, const QByteArray &peerCertDer, qint64 nowSecs)
{
    return verifyWithRoots(reply, nonce, peerCertDer, nowSecs, rootsPem());
}

Result verifyWithRoots(const QByteArray &reply, const QByteArray &nonce, const QByteArray &peerCertDer, qint64 nowSecs, const QByteArray &rootsPemData)
{
    // OpenSSL's error queue is per thread and shared with the TLS link: a
    // failed check must not leave errors there for QSslSocket to trip over
    struct ClearErrors {
        ~ClearErrors() { ERR_clear_error(); }
    } clearErrors;
    QList<pb::Field> top;
    if (!pb::parse(reply, top)) return fail(QStringLiteral("its answer could not be read"));
    if (pb::find(top, 3)) return fail(QStringLiteral("it answered with an error instead of proof"));
    const pb::Field *resp = pb::find(top, 2);
    if (!resp || resp->wire != pb::Bytes) return fail(QStringLiteral("it sent no proof"));

    QList<pb::Field> f;
    if (!pb::parse(resp->bytes, f)) return fail(QStringLiteral("its proof could not be read"));
    QByteArray signature, deviceCert, responseNonce;
    QList<QByteArray> intermediates;
    int sigAlg = RSASSA_PKCS1v15, hashAlg = SHA1;
    for (const pb::Field &x : std::as_const(f)) {
        switch (x.number) {
        case 1: signature = x.bytes; break;
        case 2: deviceCert = x.bytes; break;
        case 3: intermediates.append(x.bytes); break;
        case 4: sigAlg = int(x.value); break;
        case 5: responseNonce = x.bytes; break;
        case 6: hashAlg = int(x.value); break;
        default: break;   // 7: a revocation list, optional (as in Chrome by default)
        }
    }
    if (signature.isEmpty() || deviceCert.isEmpty()) return fail(QStringLiteral("its proof was incomplete"));
    if (intermediates.size() > 8) return fail(QStringLiteral("its certificate chain was too long"));
    // Older devices leave the nonce out (then the signature covers the TLS
    // certificate alone, which still ties it to this connection); one that
    // echoes a different nonce is answering someone else's question.
    if (!responseNonce.isEmpty() && responseNonce != nonce) return fail(QStringLiteral("it answered a different question"));

    // The TLS certificate the device showed on this connection: short-lived
    // by design, so a long-lived one is a copy
    X509Ptr tls = fromDer(peerCertDer);
    if (!tls) return fail(QStringLiteral("its connection certificate could not be read"));
    const qint64 notBefore = toSecs(X509_get0_notBefore(tls.get()));
    const qint64 notAfter = toSecs(X509_get0_notAfter(tls.get()));
    if (notBefore < 0 || notAfter < 0) return fail(QStringLiteral("its connection certificate has no valid dates"));
    if (nowSecs < notBefore) return fail(QStringLiteral("its connection certificate starts in the future (is this computer's clock right?)"));
    if (notAfter < nowSecs) return fail(QStringLiteral("its connection certificate has expired"));
    if (notAfter > nowSecs + kMaxTlsCertLifetime) return fail(QStringLiteral("its connection certificate lives too long for a Cast device"));

    // The device certificate must lead to a Cast root
    X509Ptr device = fromDer(deviceCert);
    if (!device) return fail(QStringLiteral("its device certificate could not be read"));
    StackPtr chain(sk_X509_new_null());
    for (const QByteArray &der : std::as_const(intermediates)) {
        X509Ptr x = fromDer(der);
        if (!x) return fail(QStringLiteral("one of its certificates could not be read"));
        sk_X509_push(chain.get(), x.release());
    }
    StorePtr store = storeFromPem(rootsPemData);
    if (!store) return fail(QStringLiteral("Cast's root certificates are missing"));
    CtxPtr ctx(X509_STORE_CTX_new());
    if (!X509_STORE_CTX_init(ctx.get(), store.get(), device.get(), chain.get()))
        return fail(QStringLiteral("the check could not start"));
    X509_VERIFY_PARAM *param = X509_STORE_CTX_get0_param(ctx.get());
    X509_VERIFY_PARAM_set_time(param, time_t(nowSecs));
    X509_VERIFY_PARAM_set_depth(param, 8);
    if (X509_verify_cert(ctx.get()) != 1) {
        const int err = X509_STORE_CTX_get_error(ctx.get());
        return fail(QStringLiteral("its certificate doesn't lead to Google's Cast roots (%1)")
                        .arg(QString::fromLatin1(X509_verify_cert_error_string(err))));
    }

    Result r;
    r.subject = commonName(device.get());
    // Audio-only anywhere in the path restricts the whole device
    ASN1_OBJECT *audio = OBJ_txt2obj(kAudioOnlyOid, 1);
    STACK_OF(X509) *path = X509_STORE_CTX_get0_chain(ctx.get());
    for (int i = 0; audio && i < sk_X509_num(path); ++i)
        if (hasPolicy(sk_X509_value(path, i), audio)) r.audioOnly = true;
    ASN1_OBJECT_free(audio);

    // The signature: over the nonce it echoed, then the TLS certificate
    const EVP_MD *md = hashAlg == SHA256 ? EVP_sha256() : hashAlg == SHA1 ? EVP_sha1() : nullptr;
    if (!md) return fail(QStringLiteral("it signed with an unknown hash"));
    EVP_PKEY *key = X509_get0_pubkey(device.get());
    if (!key || EVP_PKEY_base_id(key) != EVP_PKEY_RSA) return fail(QStringLiteral("its device key is not an RSA key"));
    const QByteArray signedData = responseNonce + peerCertDer;
    MdCtxPtr mctx(EVP_MD_CTX_new());
    EVP_PKEY_CTX *pctx = nullptr;
    if (EVP_DigestVerifyInit(mctx.get(), &pctx, md, nullptr, key) != 1) return fail(QStringLiteral("the signature check could not start"));
    if (sigAlg == RSASSA_PSS) {
        EVP_PKEY_CTX_set_rsa_padding(pctx, RSA_PKCS1_PSS_PADDING);
        EVP_PKEY_CTX_set_rsa_pss_saltlen(pctx, RSA_PSS_SALTLEN_DIGEST);
    } else if (sigAlg != RSASSA_PKCS1v15) {
        return fail(QStringLiteral("it signed with an unknown method"));
    }
    if (EVP_DigestVerify(mctx.get(), reinterpret_cast<const unsigned char *>(signature.constData()), size_t(signature.size()),
                         reinterpret_cast<const unsigned char *>(signedData.constData()), size_t(signedData.size())) != 1)
        return fail(QStringLiteral("its signature doesn't match this connection"));
    r.genuine = true;
    return r;
}
}
