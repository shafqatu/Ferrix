#pragma once
// QEMU's guest agent (qemu-guest-agent inside a Linux VM, the drivers disc's
// on Windows), on the VM's qga.sock: before a running VM's disk is pictured
// for a copy, the system inside finishes writing and holds still
// (guest-fsfreeze-freeze), then carries on (thaw) a moment later. Blocking,
// with time limits; a VM without the agent simply doesn't answer.
// 13 December 2026.
#include <QJsonObject>
#include <QJsonValue>
#include <QString>

namespace lockers
{
class GuestAgent
{
public:
    GuestAgent() = default;
    ~GuestAgent();
    GuestAgent(const GuestAgent &) = delete;
    GuestAgent &operator=(const GuestAgent &) = delete;

    // Connects and checks the agent answers (within waitMs)
    bool open(const QString &socketPath, int waitMs, QString *why);
    bool call(const QString &command, const QJsonObject &args, int waitMs, QJsonValue *ret, QString *why);
    void close();

private:
    bool sendLine(const QByteArray &line, QString *why);
    bool readReply(int waitMs, QJsonObject *reply, QString *why);
    int m_fd = -1;
    QByteArray m_buffer;
};

// Thaws the system inside if this program ends while it's frozen: a small
// process that waits on a pipe and, if the pipe closes without "done",
// connects to the agent and thaws. It outlives a SIGTERM to this program.
class ThawGuard
{
public:
    explicit ThawGuard(const QString &socketPath);
    ~ThawGuard();   // done: the system was thawed here
private:
    int m_pipe = -1;
    int m_pid = -1;
};
}
