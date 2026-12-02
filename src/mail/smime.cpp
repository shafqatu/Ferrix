#include "smime.h"
#include "mime.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTimeZone>

namespace mail::smime
{
namespace
{
QDateTime asn1Time(const ASN1_TIME *t)
{
    if (!t) return {};
    struct tm tm{};
    if (!ASN1_TIME_to_tm(t, &tm)) return {};
    return QDateTime(QDate(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday), QTime(tm.tm_hour, tm.tm_min, tm.tm_sec), QTimeZone::UTC);
}

QDateTime signingTime(CMS_ContentInfo *cms)
{
    STACK_OF(CMS_SignerInfo) *infos = CMS_get0_SignerInfos(cms);
    if (!infos || sk_CMS_SignerInfo_num(infos) < 1) return {};
    CMS_SignerInfo *si = sk_CMS_SignerInfo_value(infos, 0);
    const int idx = CMS_signed_get_attr_by_NID(si, NID_pkcs9_signingTime, -1);
    if (idx < 0) return {};
    X509_ATTRIBUTE *attr = CMS_signed_get_attr(si, idx);
    ASN1_TYPE *t = attr ? X509_ATTRIBUTE_get0_type(attr, 0) : nullptr;
    if (!t || (t->type != V_ASN1_UTCTIME && t->type != V_ASN1_GENERALIZEDTIME)) return {};
    return asn1Time(reinterpret_cast<const ASN1_TIME *>(t->value.asn1_string));
}

QString codeFor(int err)
{
    switch (err) {
    case X509_V_OK: return "ok";
    case X509_V_ERR_CERT_HAS_EXPIRED: return "expired";
    case X509_V_ERR_CERT_NOT_YET_VALID: return "notyet";
    case X509_V_ERR_DEPTH_ZERO_SELF_SIGNED_CERT:
    case X509_V_ERR_SELF_SIGNED_CERT_IN_CHAIN: return "selfsigned";
    case X509_V_ERR_INVALID_PURPOSE: return "purpose";
    case X509_V_ERR_CERT_SIGNATURE_FAILURE:
    case X509_V_ERR_CERT_REJECTED: return "tampered";
    default: return "untrusted";
    }
}

// Check the signer's chain to an authority the person trusts.
void checkChain(CMS_ContentInfo *cms, X509 *signer, const CertStore &store, Signature &s)
{
    StorePtr trust = store.trustStore();
    X509StackPtr untrusted(CMS_get1_certs(cms));
    auto verifyAt = [&](const QDateTime &when, X509StackPtr *chainOut) {
        StoreCtxPtr ctx(X509_STORE_CTX_new());
        if (!X509_STORE_CTX_init(ctx.get(), trust.get(), signer, untrusted.get())) return X509_V_ERR_UNSPECIFIED;
        X509_STORE_CTX_set_purpose(ctx.get(), X509_PURPOSE_SMIME_SIGN);
        if (when.isValid()) X509_VERIFY_PARAM_set_time(X509_STORE_CTX_get0_param(ctx.get()), when.toSecsSinceEpoch());
        const int ok = X509_verify_cert(ctx.get());
        if (chainOut) chainOut->reset(X509_STORE_CTX_get1_chain(ctx.get()));
        return ok == 1 ? X509_V_OK : X509_STORE_CTX_get_error(ctx.get());
    };
    X509StackPtr chain;
    const int err = verifyAt({}, &chain);
    s.code = codeFor(err);
    if (err != X509_V_OK) s.detail = QString::fromLatin1(X509_verify_cert_error_string(err));
    if (err == X509_V_ERR_CERT_HAS_EXPIRED && s.signedAt.isValid() && verifyAt(s.signedAt, nullptr) == X509_V_OK)
        s.code = "expiredsince";

    // Authorities the person turned off: in the chain, or the missing issuer at its top
    const QSet<QString> off = store.distrusted();
    if (!off.isEmpty() && chain) {
        for (int i = 0; i < sk_X509_num(chain.get()); ++i)
            if (off.contains(CertStore::fingerprint(sk_X509_value(chain.get(), i)))) s.code = "distrusted";
        if (s.code == "untrusted" && sk_X509_num(chain.get()) > 0) {
            X509 *top = sk_X509_value(chain.get(), sk_X509_num(chain.get()) - 1);
            const QDir dir(store.base() + "/distrusted");
            for (const QFileInfo &fi : dir.entryInfoList({"*.pem"}, QDir::Files)) {
                QFile f(fi.filePath());
                if (!f.open(QIODevice::ReadOnly)) continue;
                X509Ptr ca = CertStore::readPem(f.read(1024 * 1024));
                if (ca && X509_check_issued(ca.get(), top) == X509_V_OK) {
                    s.code = "distrusted";
                    s.issuer = CertStore::commonName(ca.get());
                }
            }
        }
    }
    // The issuer people know: the top of the chain that was found
    if (chain && sk_X509_num(chain.get()) > 1 && s.code != "distrusted")
        s.issuer = CertStore::issuerName(sk_X509_value(chain.get(), 0));
}

Signature verify(CMS_ContentInfo *cms, BIO *detached, const QString &from, const CertStore &store, bool saveSigner, QByteArray *content)
{
    Signature s;
    s.present = true;
    // In case the signature didn't bring its certificate: the one kept for the sender
    X509StackPtr extra = newStack();
    if (X509Ptr kept = store.personCert(from)) sk_X509_push(extra.get(), kept.release());
    StorePtr trust = store.trustStore();
    BioPtr out = newMemBio();
    ERR_clear_error();
    // The chain is checked separately below, so a good signature from an
    // unknown authority can be told apart from a changed message.
    const int ok = CMS_verify(cms, extra.get(), trust.get(), detached, out.get(), CMS_NO_SIGNER_CERT_VERIFY);
    const unsigned long err = ERR_peek_last_error();
    *content = bioBytes(out.get());
    s.signedAt = signingTime(cms);

    STACK_OF(X509) *signers = CMS_get0_signers(cms);
    X509 *signer = signers && sk_X509_num(signers) > 0 ? sk_X509_value(signers, 0) : nullptr;
    if (signer) {
        s.signerName = CertStore::commonName(signer);
        s.certEmails = CertStore::emailsOf(signer);
        s.signerEmail = s.certEmails.value(0);
        s.issuer = CertStore::issuerName(signer);
        s.validFrom = CertStore::notBefore(signer);
        s.validUntil = CertStore::notAfter(signer);
        s.fingerprint = CertStore::fingerprint(signer);
        s.certPem = CertStore::toPem(signer);
    }
    if (!ok) {
        s.detail = opensslError();
        if (ERR_GET_REASON(err) == CMS_R_SIGNER_CERTIFICATE_NOT_FOUND || !signer) {
            s.code = "nocert";
            s.state = "warn";
        } else {
            s.code = "tampered";
            s.state = "bad";
        }
        sk_X509_free(signers);
        return s;
    }
    checkChain(cms, signer, store, s);
    const QString f = from.trimmed().toLower();
    if (s.code == "ok" && (f.isEmpty() || !s.certEmails.contains(f))) s.code = "mismatch";
    s.state = s.code == "ok" ? "good" : (s.code == "tampered" || s.code == "distrusted" || s.code == "mismatch" ? "bad" : "warn");
    if (s.code == "ok" && saveSigner && !store.hasSaved(signer)) store.savePerson(signer);
    s.saved = store.hasSaved(signer);
    sk_X509_free(signers);
    ERR_clear_error();
    return s;
}

bool isPkcs7Mime(const mime::ContentType &ct)
{
    if (ct.type == "application/pkcs7-mime" || ct.type == "application/x-pkcs7-mime") return true;
    if (ct.type == "application/octet-stream") return ct.params.value("name").toLower().endsWith(".p7m");
    return false;
}
}

Layers unwrap(const QByteArray &message, const QString &fromEmail, const CertStore &store, bool saveSigner)
{
    Layers layers;
    QByteArray current = message;
    for (int depth = 0; depth < 4; ++depth) {
        const mime::ContentType ct = mime::contentTypeOf(current);
        const bool signedPart = ct.type == "multipart/signed"
                                && ct.params.value("protocol").toLower().contains("pkcs7-signature");
        if (!signedPart && !isPkcs7Mime(ct)) break;

        BioPtr in = memBio(current);
        BIO *detached = nullptr;
        ERR_clear_error();
        CmsPtr cms(SMIME_read_CMS(in.get(), &detached));
        BioPtr detachedOwner(detached);
        if (!cms) {
            if (signedPart) {   // a signature OpenSSL can't read: show the content, say so
                layers.signedMsg = true;
                layers.sig.present = true;
                layers.sig.state = "bad";
                layers.sig.code = "tampered";
                layers.sig.detail = opensslError();
            }
            break;
        }
        const int type = OBJ_obj2nid(CMS_get0_type(cms.get()));
        if (type == NID_pkcs7_signed) {
            QByteArray inner;
            Signature s = verify(cms.get(), detached, fromEmail, store, saveSigner, &inner);
            layers.signedMsg = true;
            // The innermost signature is the one about the content; keep the first
            // (outermost) unless it's missing.
            if (!layers.sig.present) layers.sig = s;
            if (inner.isEmpty()) break;
            current = inner;
            continue;
        }
        if (type == NID_pkcs7_enveloped || type == NID_id_smime_ct_authEnvelopedData) {
            layers.encrypted = true;
            QByteArray der;
            {
                BioPtr derBio = newMemBio();
                i2d_CMS_bio(derBio.get(), cms.get());
                der = bioBytes(derBio.get());
            }
            bool done = false, locked = false, any = false;
            for (const CertStore::Identity &id : store.yours()) {
                if (!id.hasKey) continue;
                any = true;
                X509Ptr cert;
                PkeyPtr key;
                X509StackPtr chain;
                if (!store.load(id, cert, key, chain, nullptr)) { locked = locked || id.keyLocked; continue; }
                // A fresh copy for every try: decrypting changes the structure
                BioPtr derIn = memBio(der);
                CmsPtr attempt(d2i_CMS_bio(derIn.get(), nullptr));
                BioPtr out = newMemBio();
                ERR_clear_error();
                if (attempt && CMS_decrypt(attempt.get(), key.get(), cert.get(), nullptr, out.get(), 0)) {
                    current = bioBytes(out.get());
                    layers.decrypted = true;
                    layers.decryptedWith = id.name;
                    done = true;
                    break;
                }
            }
            ERR_clear_error();
            if (!done) {
                layers.decryptProblem = locked ? "locked" : (any ? "nokey" : "nokey");
                layers.content.clear();
                return layers;
            }
            continue;
        }
        break;
    }
    layers.content = current;
    return layers;
}

QByteArray sign(const QByteArray &entity, X509 *cert, EVP_PKEY *key, STACK_OF(X509) *chain, QString *error)
{
    ERR_clear_error();
    // The entity is already in canonical form (CRLF), so it's signed as is.
    CmsPtr cms(CMS_sign(nullptr, nullptr, nullptr, nullptr, CMS_PARTIAL | CMS_DETACHED | CMS_BINARY));
    if (!cms || !CMS_add1_signer(cms.get(), cert, key, EVP_sha256(), CMS_BINARY)) {
        if (error) *error = opensslError();
        return {};
    }
    for (int i = 0; chain && i < sk_X509_num(chain); ++i) CMS_add1_cert(cms.get(), sk_X509_value(chain, i));
    BioPtr in = memBio(entity);
    if (!CMS_final(cms.get(), in.get(), nullptr, CMS_DETACHED | CMS_BINARY)) {
        if (error) *error = opensslError();
        return {};
    }
    BioPtr der = newMemBio();
    if (!i2d_CMS_bio(der.get(), cms.get())) {
        if (error) *error = opensslError();
        return {};
    }
    const QByteArray boundary = mime::newBoundary();
    QByteArray out;
    out += "Content-Type: multipart/signed; protocol=\"application/pkcs7-signature\"; micalg=sha-256;\r\n"
           " boundary=\"" + boundary + "\"\r\n\r\n";
    out += "This is a cryptographically signed message in MIME format.\r\n\r\n";
    out += "--" + boundary + "\r\n";
    out += entity;
    out += "\r\n--" + boundary + "\r\n";
    out += "Content-Type: application/pkcs7-signature; name=\"smime.p7s\"\r\n"
           "Content-Transfer-Encoding: base64\r\n"
           "Content-Disposition: attachment; filename=\"smime.p7s\"\r\n"
           "Content-Description: S/MIME Cryptographic Signature\r\n\r\n";
    out += mime::base64Lines(bioBytes(der.get()));
    out += "--" + boundary + "--\r\n";
    return out;
}

QByteArray encrypt(const QByteArray &entity, const QList<X509 *> &recipients, QString *error)
{
    ERR_clear_error();
    X509StackPtr certs = newStack();
    for (X509 *c : recipients) {
        X509_up_ref(c);
        sk_X509_push(certs.get(), c);
    }
    BioPtr in = memBio(entity);
    CmsPtr cms(CMS_encrypt(certs.get(), in.get(), EVP_aes_256_cbc(), CMS_BINARY));
    BioPtr der = newMemBio();
    if (!cms || !i2d_CMS_bio(der.get(), cms.get())) {
        if (error) *error = opensslError();
        return {};
    }
    QByteArray out;
    out += "Content-Type: application/pkcs7-mime; smime-type=enveloped-data; name=\"smime.p7m\"\r\n"
           "Content-Transfer-Encoding: base64\r\n"
           "Content-Disposition: attachment; filename=\"smime.p7m\"\r\n"
           "Content-Description: S/MIME Encrypted Message\r\n\r\n";
    out += mime::base64Lines(bioBytes(der.get()));
    return out;
}
}
