#pragma once
// CalDAV (RFC 4791) and CardDAV (RFC 6352) on WebDAV, for iCloud, Fastmail,
// Nextcloud, Google (with a sign-in token) and any server: finding the
// person's calendars and address books (.well-known, the principal, its
// home sets), and keeping one collection in step (sync-collection, RFC 6578,
// where the server has it; otherwise every item's ETag), sending changes made
// here with If-Match so a newer copy on the server is never overwritten.
//
// Only HTTPS, except to this computer itself (a test server on 127.0.0.1).
// A server whose certificate no authority vouches for is refused, unless the
// person trusted that exact certificate (its SHA-256, kept as the account's
// "pin"); discovery then reports the certificate so it can be shown first.
// Redirects are followed by hand (5 at most, never from HTTPS to HTTP). The
// name and password (or token) go only to the account's own server, whatever
// hrefs, home sets or redirects the server names (see ownServer in dav.cpp).
#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>

#include <functional>
#include <memory>

class QNetworkAccessManager;
class QNetworkReply;

namespace pim
{
struct DavConfig
{
    QString account;          // for the traffic count
    QUrl calendars, contacts; // where discovery starts (or the home sets, once known)
    QString username;
    QByteArray password;      // app password (Basic), or
    QString bearer;           // a sign-in token (Google)
    QString pin;              // SHA-256 (hex) of a certificate the person trusted
};

struct DavCollection
{
    QUrl url;
    QString kind;             // calendar | contacts
    QString name, color, description, ctag, syncToken;
    bool readOnly = false;
    bool events = true;       // a calendar that holds events (not only tasks)
};

struct DavFound
{
    bool ok = false;
    QString error;            // for the person
    QString certificate;      // when the server's certificate wasn't trusted: its SHA-256 (hex)
    QJsonObject certificateInfo; // {subject, issuer, until, sha256}
    bool trustedByAuthority = false;
    QUrl calendarHome, contactsHome;
    QString principalEmail;
    bool scheduling = false;  // the server sends invitations and answers itself (calendar-auto-schedule)
    QList<DavCollection> collections;
};

/** An item as the server has it. */
struct DavItem
{
    QString href, etag;
    QByteArray data;
};

struct DavSync
{
    bool ok = false;
    QString error;
    int status = 0;
    QString syncToken, ctag;
    QList<DavItem> changed;   // new or changed, with their text
    QStringList removed;      // hrefs gone from the server
    bool full = false;        // every item listed: anything not in `changed` or `known` is gone
    QHash<QString, QString> etags; // full listing: every href → etag
};

struct DavPut
{
    bool ok = false;
    int status = 0;           // 412: changed on the server meanwhile
    QString href, etag, error;
};

class Dav : public QObject
{
    Q_OBJECT

  public:
    Dav(QNetworkAccessManager *nam, const DavConfig &config, QObject *parent = nullptr);
    ~Dav() override;
    DavConfig &config() { return m_config; }

    /** Find the calendars and address books (kind: "calendar", "contacts" or "" for both). */
    void discover(const QString &kind, std::function<void(const DavFound &)> done);
    /** What changed in a collection since `syncToken` (or since nothing: everything). */
    void sync(const QUrl &collection, const QString &kind, const QString &syncToken, const QHash<QString, QString> &knownEtags,
              std::function<void(const DavSync &)> done);
    /** Fetch these items' text. */
    void fetch(const QUrl &collection, const QString &kind, const QStringList &hrefs, std::function<void(const DavSync &)> done);
    /** Send an item: a new one (etag empty: If-None-Match) or a change (If-Match). */
    void put(const QUrl &collection, const QString &href, const QString &etag, const QByteArray &data, const QString &kind,
             std::function<void(const DavPut &)> done);
    void remove(const QUrl &collection, const QString &href, const QString &etag, std::function<void(const DavPut &)> done);
    /** A web calendar's file (webcal links), with If-None-Match. */
    void download(const QUrl &url, const QString &etag, std::function<void(int status, const QByteArray &data, const QString &etag)> done);

    /** An href for a new item in a collection (uid made safe for a path). */
    static QString newHref(const QUrl &collection, const QString &uid, const QString &kind);
    static bool allowedUrl(const QUrl &u);
    static QUrl startUrl(const QString &kind, const QString &serverKind, const QString &server, const QString &email);

  signals:
    void traffic(const QString &account, qint64 bytes);

  private:
    struct Reply
    {
        int status = 0;
        QByteArray body;
        QHash<QByteArray, QByteArray> headers;   // lower-case names
        QString error;
        QString sslProblem;                      // the certificate wasn't trusted
        QJsonObject certificate;
    };
    void send(const QByteArray &verb, const QUrl &url, const QByteArray &body, const QHash<QByteArray, QByteArray> &headers,
              std::function<void(const Reply &)> done, int hops = 0);
    QNetworkAccessManager *m_nam;
    DavConfig m_config;
    std::shared_ptr<bool> m_alive;
};
}
