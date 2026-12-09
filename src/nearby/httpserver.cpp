#include "httpserver.h"

#include "identity.h"

#include <QIODevice>
#include <QSslServer>
#include <QSslSocket>

// ---- One connection: requests one after another (keep-alive) -------------

class HttpConnection : public QObject
{
public:
    HttpConnection(HttpServer *server, QSslSocket *socket, const HttpServer::Limits &limits)
        : QObject(server), m_server(server), m_socket(socket), m_limits(limits)
    {
        m_socket->setParent(this);
        m_peer = m_socket->peerAddress();
        if (m_peer.protocol() == QAbstractSocket::IPv6Protocol) {
            bool ok = false;
            const QHostAddress v4(m_peer.toIPv4Address(&ok));
            if (ok) m_peer = v4;
        }
        m_fingerprint = Identity::fingerprintOf(m_socket->peerCertificate());
        m_idle.setSingleShot(true);
        m_idle.setInterval(m_limits.idleMs);
        connect(&m_idle, &QTimer::timeout, this, [this] { if (!m_held) shut(); });
        connect(m_socket, &QSslSocket::readyRead, this, &HttpConnection::onRead);
        connect(m_socket, &QSslSocket::disconnected, this, [this] { shut(); });
        connect(m_socket, &QSslSocket::bytesWritten, this, [this] { m_idle.start(); });
        m_idle.start();
        onRead();
    }

    QHostAddress peer() const { return m_peer; }
    bool connected() const { return m_socket && m_socket->state() == QAbstractSocket::ConnectedState; }

    void hold(bool on) { m_held = on; if (!on) m_idle.start(); }

    void readBody(qint64 max, const std::function<void(const QByteArray &)> &done)
    {
        if (!m_req) return;
        if ((m_req->contentLength > max) || (!m_req->chunked && m_req->contentLength < 0 && max < 0)) { respond(413, {}, {}); return; }
        m_bodyMax = max;
        m_bodyDone = done;
        m_body.clear();
        m_mode = Body::Buffer;
        if (!m_req->chunked && m_req->contentLength <= 0) { finishBody(true); return; }
        consume();
    }

    void streamBody(QIODevice *sink, qint64 max, const std::function<void(qint64)> &progress, const std::function<void(bool)> &done)
    {
        if (!m_req) return;
        if (m_req->contentLength > max) { respond(413, {}, {}); done(false); return; }
        m_sink = sink;
        m_bodyMax = max;
        m_progress = progress;
        m_streamDone = done;
        m_written = 0;
        m_mode = Body::Stream;
        if (!m_req->chunked && m_req->contentLength <= 0) { finishBody(true); return; }
        consume();
    }

    void respond(int status, const QByteArray &body, const QByteArray &type)
    {
        if (!m_req || m_responded) return;
        m_responded = true;
        static const QHash<int, QByteArray> reasons{{200, "OK"}, {204, "No Content"}, {400, "Bad Request"}, {401, "Unauthorized"},
            {403, "Forbidden"}, {404, "Not Found"}, {405, "Method Not Allowed"}, {409, "Conflict"}, {411, "Length Required"},
            {413, "Payload Too Large"}, {422, "Unprocessable Entity"}, {429, "Too Many Requests"}, {500, "Internal Server Error"},
            {503, "Service Unavailable"}};
        // A body not read to its end can't be skipped safely: the connection ends after this answer
        const bool bodyLeft = m_mode == Body::None && (m_req->chunked || m_req->contentLength > 0);
        m_keepAlive = m_keepAlive && !bodyLeft && m_mode != Body::Stream && m_mode != Body::Buffer;
        QByteArray out = "HTTP/1.1 " + QByteArray::number(status) + ' ' + reasons.value(status, "Status") + "\r\n";
        if (!body.isEmpty()) out += "Content-Type: " + type + "\r\n";
        if (status != 204) out += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
        out += m_keepAlive ? "Connection: keep-alive\r\n\r\n" : "Connection: close\r\n\r\n";
        if (status != 204) out += body;
        if (connected()) {
            m_socket->write(out);
            m_socket->flush();
        }
        HttpRequest *req = m_req;
        m_req = nullptr;
        req->deleteLater();
        m_mode = Body::None;
        if (!m_keepAlive) {
            if (m_socket) m_socket->disconnectFromHost();
            return;
        }
        // Next request on the same connection, if it's already here
        QTimer::singleShot(0, this, [this] { if (connected()) onRead(); });
    }

private:
    enum class Body { None, Buffer, Stream };

    void onRead()
    {
        m_idle.start();
        if (m_req) { consume(); return; }
        // Headers of the next request
        m_in += m_socket->read(m_limits.headerBytes + 1 - m_in.size());
        const qsizetype end = m_in.indexOf("\r\n\r\n");
        if (end < 0) {
            if (m_in.size() > m_limits.headerBytes) { m_keepAlive = false; startRequest(); respond(431, {}, {}); }
            return;
        }
        const QByteArray head = m_in.left(end);
        m_in = m_in.mid(end + 4);
        startRequest();
        const QList<QByteArray> lines = head.split('\n');
        const QList<QByteArray> first = lines.value(0).trimmed().split(' ');
        if (first.size() < 3 || !first.at(2).startsWith("HTTP/1.")) { m_keepAlive = false; respond(400, {}, {}); return; }
        m_req->method = first.at(0);
        const QByteArray target = first.at(1);
        const qsizetype q = target.indexOf('?');
        m_req->path = QString::fromUtf8(QByteArray::fromPercentEncoding(q < 0 ? target : target.left(q)));
        if (q >= 0) m_req->query = QUrlQuery(QString::fromUtf8(target.mid(q + 1)));
        m_keepAlive = first.at(2) == "HTTP/1.1";
        for (int i = 1; i < lines.size(); ++i) {
            const QByteArray line = lines.at(i).trimmed();
            const qsizetype colon = line.indexOf(':');
            if (colon <= 0) continue;
            m_req->headers.insert(line.left(colon).trimmed().toLower(), line.mid(colon + 1).trimmed());
        }
        const QByteArray conn = m_req->headers.value("connection").toLower();
        if (conn == "close") m_keepAlive = false;
        if (conn == "keep-alive") m_keepAlive = true;
        m_req->chunked = m_req->headers.value("transfer-encoding").toLower().contains("chunked");
        if (m_req->headers.contains("content-length")) {
            bool ok = false;
            m_req->contentLength = m_req->headers.value("content-length").toLongLong(&ok);
            if (!ok || m_req->contentLength < 0) { m_keepAlive = false; respond(400, {}, {}); return; }
        }
        if (m_req->headers.value("expect").toLower() == "100-continue") m_socket->write("HTTP/1.1 100 Continue\r\n\r\n");
        if (m_server->onRequest) m_server->onRequest(m_req);
        else respond(503, {}, {});
    }

    void startRequest()
    {
        m_req = new HttpRequest;
        m_req->setParent(this);
        m_req->m_conn = this;
        m_req->peer = m_peer;
        m_req->peerFingerprint = m_fingerprint;
        m_responded = false;
        m_mode = Body::None;
        m_chunkLeft = -1;
        m_bodyRead = 0;
    }

    // Takes body bytes from m_in and the socket, plain or chunked
    void consume()
    {
        if (!m_req || m_mode == Body::None) return;
        m_in += m_socket->readAll();
        while (!m_in.isEmpty() && m_req && m_mode != Body::None) {
            if (!m_req->chunked) {
                const qint64 want = m_req->contentLength - m_bodyRead;
                const QByteArray part = m_in.left(qsizetype(want));
                m_in.remove(0, part.size());
                if (!take(part)) return;
                if (m_bodyRead >= m_req->contentLength) { finishBody(true); return; }
                continue;
            }
            if (m_chunkLeft == -2) {              // waiting for the trailer's end (before "< 0": -2 is not a size line)
                const qsizetype tr = m_in.indexOf("\r\n");
                if (tr < 0) { if (m_in.size() > 64) fail(400); return; }
                m_in.remove(0, tr + 2);
                finishBody(true);
                return;
            }
            if (m_chunkLeft < 0) {                // a chunk's size line
                const qsizetype eol = m_in.indexOf("\r\n");
                if (eol < 0) { if (m_in.size() > 64) fail(400); return; }
                bool ok = false;
                const qint64 size = m_in.left(eol).split(';').first().trimmed().toLongLong(&ok, 16);
                m_in.remove(0, eol + 2);
                if (!ok || size < 0) { fail(400); return; }
                if (size == 0) {                  // the last chunk, then the trailer's empty line
                    const qsizetype tr = m_in.indexOf("\r\n");
                    if (tr < 0) { m_chunkLeft = -2; return; }
                    m_in.remove(0, tr + 2);
                    finishBody(true);
                    return;
                }
                m_chunkLeft = size;
                continue;
            }
            if (m_chunkLeft == 0) {               // the CRLF after a chunk's data
                if (m_in.size() < 2) return;
                m_in.remove(0, 2);
                m_chunkLeft = -1;
                continue;
            }
            const QByteArray part = m_in.left(qsizetype(m_chunkLeft));
            m_in.remove(0, part.size());
            m_chunkLeft -= part.size();
            if (!take(part)) return;
        }
    }

    bool take(const QByteArray &part)
    {
        m_bodyRead += part.size();
        if (m_bodyMax >= 0 && m_bodyRead > m_bodyMax) { fail(413); return false; }
        if (m_mode == Body::Buffer) { m_body += part; return true; }
        if (m_sink->write(part) != part.size()) { fail(500); return false; }
        m_written += part.size();
        if (m_progress) m_progress(m_written);
        return true;
    }

    void finishBody(bool ok)
    {
        const Body mode = m_mode;
        m_mode = Body::None;
        // The body was read to its end: the connection can carry on afterwards
        if (mode == Body::Buffer) { auto done = std::move(m_bodyDone); if (done) done(m_body); }
        else if (mode == Body::Stream) { auto done = std::move(m_streamDone); m_sink = nullptr; if (done) done(ok); }
    }

    void fail(int status)
    {
        const Body mode = m_mode;
        m_mode = Body::None;
        m_keepAlive = false;
        if (mode == Body::Stream) { auto done = std::move(m_streamDone); m_sink = nullptr; if (done) done(false); }
        respond(status, {}, {});
    }

    void shut()
    {
        if (m_closing) return;
        m_closing = true;
        if (m_mode == Body::Stream) { auto done = std::move(m_streamDone); m_sink = nullptr; m_mode = Body::None; if (done) done(false); }
        if (m_req) emit m_req->gone();
        if (m_socket) m_socket->abort();
        m_server->forget(this);
        deleteLater();
    }

    HttpServer *m_server;
    QSslSocket *m_socket;
    HttpServer::Limits m_limits;
    QHostAddress m_peer;
    QString m_fingerprint;
    QTimer m_idle;
    QByteArray m_in, m_body;
    HttpRequest *m_req = nullptr;
    Body m_mode = Body::None;
    bool m_keepAlive = true, m_responded = false, m_held = false, m_closing = false;
    qint64 m_bodyMax = -1, m_bodyRead = 0, m_chunkLeft = -1, m_written = 0;
    QIODevice *m_sink = nullptr;
    std::function<void(const QByteArray &)> m_bodyDone;
    std::function<void(qint64)> m_progress;
    std::function<void(bool)> m_streamDone;
};

// ---- The request's calls, passed to its connection -----------------------

void HttpRequest::readBody(qint64 max, const std::function<void(const QByteArray &)> &done)
{
    if (m_conn) m_conn->readBody(max, done);
}

void HttpRequest::streamBody(QIODevice *sink, qint64 max, const std::function<void(qint64)> &progress, const std::function<void(bool)> &done)
{
    if (m_conn) m_conn->streamBody(sink, max, progress, done);
    else done(false);
}

void HttpRequest::respond(int status, const QByteArray &body, const QByteArray &type)
{
    if (m_conn) m_conn->respond(status, body, type);
}

bool HttpRequest::alive() const { return m_conn && m_conn->connected(); }

void HttpRequest::hold(bool on) { if (m_conn) m_conn->hold(on); }

// ---- The server ----------------------------------------------------------

HttpServer::HttpServer(QObject *parent) : QObject(parent) {}

HttpServer::~HttpServer() { close(); }

QString HttpServer::listen(const QSslConfiguration &config, quint16 port)
{
    close();
    m_server = new QSslServer(this);
    m_server->setSslConfiguration(config);
    m_server->setHandshakeTimeout(m_limits.handshakeMs);
    m_server->setMaxPendingConnections(m_limits.connections);
    connect(m_server, &QSslServer::pendingConnectionAvailable, this, &HttpServer::accept);
    if (!m_server->listen(QHostAddress::AnyIPv4, port)) {
        const QString why = m_server->errorString();
        delete m_server;
        m_server = nullptr;
        return why;
    }
    return {};
}

void HttpServer::close()
{
    if (m_server) {
        m_server->close();
        delete m_server;
        m_server = nullptr;
    }
    const QList<HttpConnection *> conns = m_conns;
    m_conns.clear();
    for (HttpConnection *c : conns) c->deleteLater();
}

bool HttpServer::isListening() const { return m_server && m_server->isListening(); }

void HttpServer::accept()
{
    while (m_server && m_server->hasPendingConnections()) {
        auto *socket = qobject_cast<QSslSocket *>(m_server->nextPendingConnection());
        if (!socket) continue;
        int fromThere = 0;
        for (HttpConnection *c : std::as_const(m_conns)) if (c->peer().isEqual(socket->peerAddress(), QHostAddress::ConvertV4MappedToIPv4)) ++fromThere;
        if (m_conns.size() >= m_limits.connections || fromThere >= m_limits.perAddress) {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        m_conns.append(new HttpConnection(this, socket, m_limits));
    }
}

void HttpServer::forget(HttpConnection *c) { m_conns.removeAll(c); }
