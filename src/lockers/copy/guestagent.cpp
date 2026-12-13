#include "guestagent.h"

#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QRandomGenerator>

#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

namespace lockers
{
namespace
{
int connectTo(const QByteArray &path)
{
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (size_t(path.size()) >= sizeof addr.sun_path) return -1;
    std::memcpy(addr.sun_path, path.constData(), size_t(path.size()));
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    if (::connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof addr) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}
}

GuestAgent::~GuestAgent() { close(); }

void GuestAgent::close()
{
    if (m_fd >= 0) ::close(m_fd);
    m_fd = -1;
    m_buffer.clear();
}

bool GuestAgent::sendLine(const QByteArray &line, QString *why)
{
    const char *p = line.constData();
    size_t left = size_t(line.size());
    while (left > 0) {
        const ssize_t n = ::send(m_fd, p, left, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { *why = QString::fromLocal8Bit(std::strerror(errno)); return false; }
        p += n;
        left -= size_t(n);
    }
    return true;
}

bool GuestAgent::readReply(int waitMs, QJsonObject *reply, QString *why)
{
    QElapsedTimer t;
    t.start();
    for (;;) {
        int nl;
        while ((nl = m_buffer.indexOf('\n')) >= 0) {
            const QByteArray line = m_buffer.left(nl).trimmed();
            m_buffer.remove(0, nl + 1);
            const QJsonObject o = QJsonDocument::fromJson(line).object();
            if (o.contains(QLatin1String("return")) || o.contains(QLatin1String("error"))) {
                *reply = o;
                return true;
            }
        }
        const int left = waitMs - int(t.elapsed());
        pollfd pf{m_fd, POLLIN, 0};
        if (left <= 0 || ::poll(&pf, 1, left) <= 0) { *why = QStringLiteral("The system inside didn't answer."); return false; }
        char buf[4096];
        const ssize_t n = ::recv(m_fd, buf, sizeof buf, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { *why = QStringLiteral("The agent closed."); return false; }
        m_buffer.append(buf, n);
        if (m_buffer.size() > (1 << 20)) m_buffer.clear();
    }
}

bool GuestAgent::open(const QString &socketPath, int waitMs, QString *why)
{
    close();
    m_fd = connectTo(QFile::encodeName(socketPath));
    if (m_fd < 0) { *why = QString::fromLocal8Bit(std::strerror(errno)); return false; }
    // Whatever an earlier caller left in the channel is skipped: 0xFF resets
    // the agent's reader, and its answer to guest-sync-delimited starts with
    // 0xFF too, so the replies after it are ours
    const qint64 id = QRandomGenerator::global()->bounded(1, 1 << 30);
    const QByteArray sync = QByteArray(1, '\xff') + QJsonDocument(QJsonObject{{"execute", "guest-sync-delimited"}, {"arguments", QJsonObject{{"id", id}}}})
                                                         .toJson(QJsonDocument::Compact) + '\n';
    if (!sendLine(sync, why)) { close(); return false; }
    QElapsedTimer t;
    t.start();
    for (;;) {
        const int at = m_buffer.indexOf('\xff');
        if (at >= 0) {
            m_buffer.remove(0, at + 1);
            QJsonObject reply;
            while (readReply(qMax(1, waitMs - int(t.elapsed())), &reply, why))
                if (reply.value(QLatin1String("return")).toInteger() == id) return true;
            close();
            return false;
        }
        const int left = waitMs - int(t.elapsed());
        pollfd pf{m_fd, POLLIN, 0};
        if (left <= 0 || ::poll(&pf, 1, left) <= 0) {
            *why = QStringLiteral("No agent inside.");
            close();
            return false;
        }
        char buf[4096];
        const ssize_t n = ::recv(m_fd, buf, sizeof buf, 0);
        if (n <= 0) { *why = QStringLiteral("No agent inside."); close(); return false; }
        m_buffer.append(buf, n);
    }
}

bool GuestAgent::call(const QString &command, const QJsonObject &args, int waitMs, QJsonValue *ret, QString *why)
{
    if (m_fd < 0) { *why = QStringLiteral("Not connected."); return false; }
    QJsonObject o{{"execute", command}};
    if (!args.isEmpty()) o.insert(QStringLiteral("arguments"), args);
    if (!sendLine(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n', why)) return false;
    QJsonObject reply;
    if (!readReply(waitMs, &reply, why)) return false;
    if (reply.contains(QLatin1String("error"))) {
        *why = reply.value(QLatin1String("error")).toObject().value(QLatin1String("desc")).toString();
        return false;
    }
    if (ret) *ret = reply.value(QLatin1String("return"));
    return true;
}

ThawGuard::ThawGuard(const QString &socketPath)
{
    int fds[2];
    if (::pipe2(fds, O_CLOEXEC) != 0) return;
    const QByteArray path = QFile::encodeName(socketPath);
    const pid_t pid = ::fork();
    if (pid < 0) {
        ::close(fds[0]);
        ::close(fds[1]);
        return;
    }
    if (pid == 0) {
        // The guard: plain system calls only from here
        ::close(fds[1]);
        ::signal(SIGTERM, SIG_IGN);
        ::signal(SIGINT, SIG_IGN);
        ::signal(SIGHUP, SIG_IGN);
        ::setsid();
        char c = 0;
        ssize_t n;
        do n = ::read(fds[0], &c, 1); while (n < 0 && errno == EINTR);
        if (n == 1 && c == 'd') ::_exit(0);
        // The program ended with the system inside frozen: thaw it. The
        // agent's socket serves one at a time; it's free once the program's
        // connection is gone.
        static const char thaw[] = "\xff{\"execute\":\"guest-fsfreeze-thaw\"}\n";
        for (int i = 0; i < 40; ++i) {
            const int fd = connectTo(path);
            if (fd >= 0) {
                ::send(fd, thaw, sizeof thaw - 1, MSG_NOSIGNAL);
                pollfd pf{fd, POLLIN, 0};
                ::poll(&pf, 1, 10000);
                ::close(fd);
                ::_exit(0);
            }
            ::usleep(250000);
        }
        ::_exit(1);
    }
    ::close(fds[0]);
    m_pipe = fds[1];
    m_pid = pid;
}

ThawGuard::~ThawGuard()
{
    if (m_pipe < 0) return;
    const char d = 'd';
    ssize_t n;
    do n = ::write(m_pipe, &d, 1); while (n < 0 && errno == EINTR);
    ::close(m_pipe);
    int status = 0;
    while (::waitpid(m_pid, &status, 0) < 0 && errno == EINTR) {}
}
}
