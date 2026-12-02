#pragma once
// Small owning wrappers for OpenSSL objects, so every early return frees
// what it made. Used by the certificate store and S/MIME.
#include <openssl/bio.h>
#include <openssl/cms.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

#include <QByteArray>
#include <QString>

#include <memory>

namespace mail
{
struct X509Free { void operator()(X509 *x) const { X509_free(x); } };
struct PkeyFree { void operator()(EVP_PKEY *k) const { EVP_PKEY_free(k); } };
struct BioFree { void operator()(BIO *b) const { BIO_free_all(b); } };
struct CmsFree { void operator()(CMS_ContentInfo *c) const { CMS_ContentInfo_free(c); } };
struct StoreFree { void operator()(X509_STORE *s) const { X509_STORE_free(s); } };
struct StoreCtxFree { void operator()(X509_STORE_CTX *s) const { X509_STORE_CTX_free(s); } };
struct StackFree { void operator()(STACK_OF(X509) *s) const { sk_X509_pop_free(s, X509_free); } };

using X509Ptr = std::unique_ptr<X509, X509Free>;
using PkeyPtr = std::unique_ptr<EVP_PKEY, PkeyFree>;
using BioPtr = std::unique_ptr<BIO, BioFree>;
using CmsPtr = std::unique_ptr<CMS_ContentInfo, CmsFree>;
using StorePtr = std::unique_ptr<X509_STORE, StoreFree>;
using StoreCtxPtr = std::unique_ptr<X509_STORE_CTX, StoreCtxFree>;
using X509StackPtr = std::unique_ptr<STACK_OF(X509), StackFree>;   // owns its certificates

// A read-only BIO over the bytes, which it doesn't copy: they must outlive it.
inline BioPtr memBio(const QByteArray &bytes)
{
    return BioPtr(BIO_new_mem_buf(bytes.constData(), int(bytes.size())));
}
BioPtr memBio(QByteArray &&) = delete;   // a temporary would be freed under the BIO
inline BioPtr newMemBio() { return BioPtr(BIO_new(BIO_s_mem())); }
inline QByteArray bioBytes(BIO *b)
{
    char *data = nullptr;
    const long n = BIO_get_mem_data(b, &data);
    return n > 0 ? QByteArray(data, n) : QByteArray();
}
inline X509StackPtr newStack() { return X509StackPtr(sk_X509_new_null()); }

/** The last OpenSSL error in words (for logs and details), and clear the queue. */
inline QString opensslError()
{
    unsigned long e = 0, last = 0;
    while ((e = ERR_get_error()) != 0) last = e;
    if (!last) return {};
    char buf[256];
    ERR_error_string_n(last, buf, sizeof buf);
    return QString::fromLatin1(buf);
}
}
