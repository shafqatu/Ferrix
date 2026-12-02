#pragma once
// One connection: GETs a URL (a range of it, or all of it) and hands the body
// to the engine, which decides how much to read and where it goes. Redirects
// are followed here, by hand, so cookies are sent only to the sites they
// belong to and a download is never moved from https to plain http.
// HTTP/2 is off: it would carry every piece over one connection, and the
// point of pieces is several connections.
#include <QByteArray>
#include <QList>
#include <QNetworkCookie>
#include <QNetworkReply>
#include <QObject>
#include <QUrl>

class QNetworkAccessManager;

class Worker : public QObject
{
    Q_OBJECT

  public:
    struct Context
    {
        QList<QNetworkCookie> cookies;
        QByteArray referrer, userAgent;
    };

    explicit Worker(QObject *parent = nullptr);
    ~Worker() override;

    /** GET url; with a range, bytes from..to (to inclusive, -1 = to the end). */
    void get(const QUrl &url, qint64 from, qint64 to, const QByteArray &ifRange, const Context &ctx, bool withRange = true);
    /** Stop now, quietly (no finished signal). */
    void abort();
    bool busy() const { return m_reply != nullptr; }

    // The response, once headersReady has been sent
    int status() const { return m_status; }
    QUrl finalUrl() const { return m_url; }
    QByteArray header(const QByteArray &name) const;
    qint64 contentLength() const;

    qint64 available() const;
    QByteArray read(qint64 max);

    // For the engine: which piece this connection fills, and its speed
    int piece = -1;
    qint64 counted = 0;   // bytes since the last speed sample
    double speed = 0;     // bytes per second, smoothed
    bool throttled = false;

  signals:
    void headersReady();
    void readable();
    void finished(QNetworkReply::NetworkError error, const QString &message);

  private:
    void send();
    void onMetaData();
    void onFinished();
    void drop();
    void complete();

    QNetworkAccessManager *m_nam;
    QNetworkReply *m_reply = nullptr;
    QUrl m_url;
    qint64 m_from = 0, m_to = -1;
    QByteArray m_ifRange;
    Context m_ctx;
    bool m_withRange = true;
    bool m_redirecting = false, m_headersSent = false;
    bool m_finishPending = false;   // ended, but some of the body is still unread (speed limit)
    QNetworkReply::NetworkError m_error = QNetworkReply::NoError;
    QString m_message;
    int m_hops = 0;
    int m_status = 0;
};

/** Cookie header for a URL from a list of cookies (domain, path, secure, expiry). */
QByteArray cookieHeaderFor(const QList<QNetworkCookie> &cookies, const QUrl &url);
