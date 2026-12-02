// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QString>
#include <QStringList>

#include <future>
#include <memory>
#include <string>
#include <vector>

// The "UI" side of OpenSnitch's protocol (proto/ui.proto): its engine,
// opensnitchd, connects here and asks about each new outgoing connection that
// no rule covers, and reports every connection it handled. This file keeps
// gRPC away from the rest of the service.
namespace snitch {

struct Connection {
    QString proto, srcIp, dstIp, host, path, cwd;
    quint16 srcPort = 0, dstPort = 0;
    uint uid = 0, pid = 0;
    QStringList args;
    QHash<QString, QString> env;
};

// The answer for this one connection (lasting answers are rule files)
struct Verdict {
    QString action = QStringLiteral("deny");   // allow | deny
};

struct Event {
    Connection c;
    QString rule, action;   // the rule that decided, and what it did
    qint64 nano = 0;
};

class Handler
{
public:
    virtual ~Handler() = default;
    // Called on gRPC's threads; the engine waits for the future
    virtual std::future<Verdict> ask(const Connection &c) = 0;
    virtual void events(std::vector<Event> events) = 0;
    virtual void engineSeen(const QString &version) = 0;
};

class Server
{
public:
    explicit Server(Handler *handler);
    ~Server();
    bool start(const std::string &socketPath);
    void stop();

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};

}   // namespace snitch
