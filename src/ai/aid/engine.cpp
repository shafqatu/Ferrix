// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine.h"

#include <QJsonArray>
#include <QJsonDocument>

Engine::Engine(const QString &socketPath, QObject *parent)
    : QObject(parent), m_path(socketPath)
{
}

void Engine::health(const std::function<void(bool)> &then)
{
    if (m_sock) { then(false); return; }
    m_healthThen = then;
    m_stream = false;
    send("GET", "/health", QByteArray());
}

void Engine::chat(const QJsonObject &body, bool stream)
{
    if (m_sock) { emit failed(QStringLiteral("The assistant is busy.")); return; }
    m_healthThen = nullptr;
    m_stream = stream;
    QJsonObject b = body;
    b.insert(QStringLiteral("stream"), stream);
    send("POST", "/v1/chat/completions", QJsonDocument(b).toJson(QJsonDocument::Compact));
}

void Engine::cancel()
{
    if (!m_sock) return;
    // Closing the connection makes llama-server stop generating
    m_finished = true;
    QLocalSocket *s = m_sock;
    m_sock = nullptr;
    s->disconnect(this);
    s->abort();
    s->deleteLater();
}

void Engine::send(const QByteArray &method, const QByteArray &path, const QByteArray &body)
{
    m_headersDone = m_chunked = m_finished = m_sawEnd = false;
    m_status = 0;
    m_in.clear();
    m_body.clear();
    m_events.clear();
    m_chunkLeft = -1;
    m_last = {};
    m_sock = new QLocalSocket(this);
    QByteArray req = method + ' ' + path + " HTTP/1.1\r\nHost: engine\r\nConnection: close\r\n";
    if (!body.isEmpty())
        req += "Content-Type: application/json\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n";
    req += "\r\n" + body;
    connect(m_sock, &QLocalSocket::connected, this, [this, req] { if (m_sock) m_sock->write(req); });
    connect(m_sock, &QLocalSocket::readyRead, this, &Engine::onRead);
    connect(m_sock, &QLocalSocket::disconnected, this, &Engine::onClosed);
    connect(m_sock, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError e) {
        if (e != QLocalSocket::PeerClosedError) onClosed();
    });
    m_sock->connectToServer(m_path);
}

void Engine::onRead()
{
    if (!m_sock) return;
    m_in += m_sock->readAll();
    if (!m_headersDone) {
        const qsizetype end = m_in.indexOf("\r\n\r\n");
        if (end < 0) return;
        const QList<QByteArray> lines = m_in.left(end).split('\n');
        const QList<QByteArray> status = lines.value(0).trimmed().split(' ');
        m_status = status.value(1).toInt();
        for (const QByteArray &l : lines) {
            const QByteArray low = l.trimmed().toLower();
            if (low.startsWith("transfer-encoding:") && low.contains("chunked")) m_chunked = true;
        }
        m_headersDone = true;
        m_in.remove(0, end + 4);
    }
    if (!m_chunked) {
        feedBody(m_in);
        m_in.clear();
        return;
    }
    // Chunked: size line, data, CRLF; a zero size ends it
    for (;;) {
        if (m_chunkLeft == -1) {
            const qsizetype nl = m_in.indexOf("\r\n");
            if (nl < 0) return;
            bool ok = false;
            const qint64 size = m_in.left(nl).split(';').value(0).trimmed().toLongLong(&ok, 16);
            m_in.remove(0, nl + 2);
            if (!ok) { m_in.clear(); return; }
            if (size == 0) { m_in.clear(); onClosed(); return; }
            m_chunkLeft = size;
        }
        if (m_chunkLeft == -2) {
            if (m_in.size() < 2) return;
            m_in.remove(0, 2);
            m_chunkLeft = -1;
            continue;
        }
        if (m_in.isEmpty()) return;
        const qint64 take = qMin<qint64>(m_chunkLeft, m_in.size());
        feedBody(m_in.left(take));
        m_in.remove(0, take);
        m_chunkLeft -= take;
        if (m_chunkLeft == 0) m_chunkLeft = -2;
        if (!m_sock) return;
    }
}

void Engine::feedBody(const QByteArray &bytes)
{
    if (m_stream && m_status == 200) feedEvents(bytes);
    else m_body += bytes;
}

void Engine::feedEvents(const QByteArray &bytes)
{
    m_events += bytes;
    for (;;) {
        const qsizetype nl = m_events.indexOf('\n');
        if (nl < 0) return;
        const QByteArray line = m_events.left(nl).trimmed();
        m_events.remove(0, nl + 1);
        if (!line.startsWith("data:")) continue;
        const QByteArray data = line.mid(5).trimmed();
        if (data == "[DONE]") { m_sawEnd = true; onClosed(); return; }
        const QJsonObject o = QJsonDocument::fromJson(data).object();
        if (o.isEmpty()) continue;
        m_last = o;
        const QJsonObject choice = o.value(QLatin1String("choices")).toArray().at(0).toObject();
        if (!choice.value(QLatin1String("finish_reason")).toString().isEmpty()) m_sawEnd = true;
        const QJsonObject delta = choice.value(QLatin1String("delta")).toObject();
        const QString t = delta.value(QLatin1String("content")).toString();
        if (!t.isEmpty()) emit token(t);
        if (!m_sock) return;
    }
}

void Engine::onClosed()
{
    if (m_finished || !m_sock) return;
    m_finished = true;
    QLocalSocket *s = m_sock;
    m_sock = nullptr;
    s->disconnect(this);
    s->abort();
    s->deleteLater();
    if (m_healthThen) {
        auto then = std::move(m_healthThen);
        m_healthThen = nullptr;
        then(m_status == 200);
        return;
    }
    // Streamed answers end with "[DONE]"; without it the engine went away mid-answer
    if (m_status == 200 && (!m_stream || m_sawEnd)) {
        if (m_stream) emit done(m_last);
        else emit done(QJsonDocument::fromJson(m_body).object());
        return;
    }
    QString why;
    const QJsonObject err = QJsonDocument::fromJson(m_body).object().value(QLatin1String("error")).toObject();
    if (m_status == 0 || m_status == 200) why = QStringLiteral("The assistant stopped answering.");
    else why = err.value(QLatin1String("message")).toString(QStringLiteral("The assistant couldn't answer (%1).").arg(m_status));
    emit failed(why);
}
