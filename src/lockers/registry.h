#pragma once
// Asks an image's registry about it before anything downloads: whether it
// is made for this computer's chip, how big the download is, and the digest
// of the newest version (to say "newer version" without pulling). Speaks the
// registry API that Docker Hub, Quay, GitHub's and Fedora's registries share
// (anonymous tokens where they want one). Nothing is stored.
#include <QNetworkAccessManager>
#include <QObject>
#include <QVariantMap>

#include <functional>

namespace lockers
{
struct ImageRef
{
    QString registry;   // docker.io → registry-1.docker.io for the API
    QString repo;       // library/nginx
    QString tag;        // alpine (or a digest after @)
    QString full() const;   // docker.io/library/nginx:alpine
    static ImageRef parse(const QString &text);
};

class Registry : public QObject
{
    Q_OBJECT
  public:
    explicit Registry(QObject *parent = nullptr);
    /** The OCI architecture of this computer: arm64 or amd64. */
    static QString arch();
    /**
     * Facts about a remote image: { ok, error, arches: [..], fits (made for
     * this computer), size (bytes to download for this computer), digest }.
     */
    void check(const QString &ref, std::function<void(QVariantMap)> done);

  private:
    /** A manifest, or with kind "blobs" a small blob (an image's config). */
    void fetch(const ImageRef &ref, const QString &reference, const QString &bearer, int tries,
               std::function<void(int status, QByteArray body, QString digest, QString contentType, QString auth)> done,
               const QString &kind = QStringLiteral("manifests"));
    void fetchToken(const QString &challenge, std::function<void(QString)> done);
    QNetworkAccessManager m_net;
};
}
