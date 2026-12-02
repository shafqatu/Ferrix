#include "control.h"

#include "broker.h"
#include "collection.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QSocketNotifier>
#include <QTimer>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace keyring
{
namespace
{
constexpr int kMaxFrame = 16 * 1024;
constexpr char kMagic[] = "FKR1";

quint32 be32(const unsigned char *p) { return (quint32(p[0]) << 24) | (quint32(p[1]) << 16) | (quint32(p[2]) << 8) | quint32(p[3]); }
void putBe32(unsigned char *p, quint32 v)
{
    p[0] = uchar(v >> 24);
    p[1] = uchar(v >> 16);
    p[2] = uchar(v >> 8);
    p[3] = uchar(v);
}

bool writeAll(int fd, const void *data, size_t size)
{
    const char *p = static_cast<const char *>(data);
    while (size) {
        const ssize_t n = ::send(fd, p, size, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && errno == EAGAIN) {
            pollfd pfd{fd, POLLOUT, 0};
            ::poll(&pfd, 1, 1000);
            continue;
        }
        if (n <= 0) return false;
        p += n;
        size -= size_t(n);
    }
    return true;
}

bool fillAddress(const QString &path, sockaddr_un *addr)
{
    const QByteArray p = QFile::encodeName(path);
    if (p.size() >= qsizetype(sizeof addr->sun_path)) return false;
    std::memset(addr, 0, sizeof *addr);
    addr->sun_family = AF_UNIX;
    std::memcpy(addr->sun_path, p.constData(), size_t(p.size()));
    return true;
}
}

QString controlSocketPath(const QString &runtimeDir)
{
    QString dir = runtimeDir.isEmpty() ? qEnvironmentVariable("XDG_RUNTIME_DIR") : runtimeDir;
    if (dir.isEmpty()) dir = QStringLiteral("/run/user/%1").arg(::getuid());
    return dir + "/ferrix-keyring/control";
}

ControlServer::ControlServer(Broker &broker, StatusFn status, QObject *parent)
    : QObject(parent), m_broker(broker), m_status(std::move(status))
{
    // Drop connections that never finish their message.
    auto *sweep = new QTimer(this);
    sweep->setInterval(5000);
    connect(sweep, &QTimer::timeout, this, [this] {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        QList<int> stale;
        for (const Client &c : std::as_const(m_clients))
            if (now - c.since > 10000) stale.append(c.fd);
        for (int fd : stale) drop(fd);
    });
    sweep->start();
}

ControlServer::~ControlServer()
{
    const QList<int> fds = m_clients.keys();
    for (int fd : fds) drop(fd);
    if (m_listenFd >= 0) ::close(m_listenFd);
    if (m_ownSocket) ::unlink(QFile::encodeName(m_path).constData());
}

bool ControlServer::listen(const QString &path)
{
    m_path = path.isEmpty() ? controlSocketPath() : path;
    // Socket activation: systemd hands the listening socket over as fd 3.
    if (qEnvironmentVariableIntValue("LISTEN_PID") == int(::getpid()) && qEnvironmentVariableIntValue("LISTEN_FDS") >= 1) {
        int accepting = 0, domain = 0;
        socklen_t len = sizeof accepting;
        ::getsockopt(3, SOL_SOCKET, SO_ACCEPTCONN, &accepting, &len);
        len = sizeof domain;
        ::getsockopt(3, SOL_SOCKET, SO_DOMAIN, &domain, &len);
        if (accepting && domain == AF_UNIX) {
            m_listenFd = 3;
            // Not for the prompts we start.
            ::fcntl(3, F_SETFD, FD_CLOEXEC);
            ::fcntl(3, F_SETFL, ::fcntl(3, F_GETFL) | O_NONBLOCK);
        }
        qunsetenv("LISTEN_PID");
        qunsetenv("LISTEN_FDS");
        qunsetenv("LISTEN_FDNAMES");
    }
    if (m_listenFd < 0) {
        const QString dir = QFileInfo(m_path).path();
        if (!makePrivateDir(dir)) {
            qWarning("ferrix-keyring: can't make %s", qPrintable(dir));
            return false;
        }
        const QByteArray p = QFile::encodeName(m_path);
        struct stat st;
        if (::lstat(p.constData(), &st) == 0) {
            if (!S_ISSOCK(st.st_mode) || st.st_uid != ::getuid()) return false;
            ::unlink(p.constData());   // left over from a daemon that died
        }
        sockaddr_un addr;
        const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
        if (fd < 0 || !fillAddress(m_path, &addr)) {
            if (fd >= 0) ::close(fd);
            return false;
        }
        const mode_t old = ::umask(0177);
        const bool bound = ::bind(fd, reinterpret_cast<sockaddr *>(&addr), sizeof addr) == 0;
        ::umask(old);
        if (!bound || ::chmod(p.constData(), 0600) != 0 || ::listen(fd, 8) != 0) {
            ::close(fd);
            return false;
        }
        m_listenFd = fd;
        m_ownSocket = true;
    }
    m_notifier = new QSocketNotifier(qintptr(m_listenFd), QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &ControlServer::onAccept);
    return true;
}

void ControlServer::onAccept()
{
    const int fd = ::accept4(m_listenFd, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK);
    if (fd < 0) return;
    ucred cred{};
    socklen_t len = sizeof cred;
    if (::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &len) != 0 || cred.uid != ::getuid() || m_clients.size() >= 16) {
        ::close(fd);
        return;
    }
    Client c;
    c.fd = fd;
    c.since = QDateTime::currentMSecsSinceEpoch();
    c.notifier = new QSocketNotifier(qintptr(fd), QSocketNotifier::Read, this);
    connect(c.notifier, &QSocketNotifier::activated, this, [this, fd] { onReadable(fd); });
    m_clients.insert(fd, c);
}

void ControlServer::drop(int fd)
{
    auto it = m_clients.find(fd);
    if (it == m_clients.end()) return;
    it->notifier->setEnabled(false);
    it->notifier->deleteLater();
    wipe(it->buffer);
    ::close(fd);
    m_clients.erase(it);
}

void ControlServer::onReadable(int fd)
{
    auto it = m_clients.find(fd);
    if (it == m_clients.end()) return;
    Client &c = *it;
    char chunk[4096];
    const ssize_t n = ::recv(fd, chunk, sizeof chunk, 0);
    if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
    if (n <= 0 || c.buffer.size() + n > kMaxFrame) {
        drop(fd);
        return;
    }
    c.buffer.append(chunk, n);
    std::memset(chunk, 0, sizeof chunk);
    // Wait for the whole message; anything malformed ends the connection.
    const auto *b = reinterpret_cast<const unsigned char *>(c.buffer.constData());
    const qsizetype size = c.buffer.size();
    if (size < 6) return;
    if (std::memcmp(b, kMagic, 4) != 0) {
        drop(fd);
        return;
    }
    const char op = char(b[4]);
    const int count = b[5];
    qsizetype pos = 6;
    std::vector<SecureBytes> fields;
    for (int i = 0; i < count; ++i) {
        if (pos + 4 > size) return;
        const quint32 len = be32(b + pos);
        pos += 4;
        if (len > quint32(kMaxFrame)) {
            drop(fd);
            return;
        }
        if (pos + qsizetype(len) > size) return;
        fields.emplace_back(b + pos, len);
        pos += len;
    }
    handle(c, op, fields);
    drop(fd);
}

void ControlServer::handle(Client &c, char op, std::vector<SecureBytes> &fields)
{
    int code = 3;
    QByteArray text;
    if (op == 'U' && fields.size() == 1) {
        code = m_broker.handoffUnlock(std::move(fields[0]));
    } else if (op == 'C' && fields.size() == 2) {
        code = m_broker.handoffChange(std::move(fields[0]), std::move(fields[1]));
    } else if (op == 'S') {
        code = 0;
        text = m_status ? m_status() : QByteArray();
    }
    unsigned char head[5];
    head[0] = uchar(code);
    putBe32(head + 1, quint32(text.size()));
    writeAll(c.fd, head, sizeof head);
    if (!text.isEmpty()) writeAll(c.fd, text.constData(), size_t(text.size()));
}

int controlRequest(const QString &path, char op, const QList<const SecureBytes *> &fields, int waitMs, int replyMs, QByteArray *text)
{
    sockaddr_un addr;
    if (!fillAddress(path, &addr)) return -1;
    const qint64 deadline = QDateTime::currentMSecsSinceEpoch() + waitMs;
    int fd = -1;
    for (;;) {
        fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd < 0) return -1;
        if (::connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof addr) == 0) break;
        ::close(fd);
        fd = -1;
        if (QDateTime::currentMSecsSinceEpoch() >= deadline) return -1;
        ::usleep(200 * 1000);   // the user's service manager may still be starting
    }
    size_t total = 6;
    for (const SecureBytes *f : fields) total += 4 + f->size();
    SecureBytes frame(total);
    unsigned char *p = frame.data();
    std::memcpy(p, kMagic, 4);
    p[4] = uchar(op);
    p[5] = uchar(fields.size());
    p += 6;
    for (const SecureBytes *f : fields) {
        putBe32(p, quint32(f->size()));
        if (f->size()) std::memcpy(p + 4, f->data(), f->size());
        p += 4 + f->size();
    }
    if (!writeAll(fd, frame.data(), frame.size())) {
        ::close(fd);
        return -1;
    }
    frame.clear();
    QByteArray reply;
    const qint64 until = QDateTime::currentMSecsSinceEpoch() + replyMs;
    while (reply.size() < 5 || reply.size() < 5 + qsizetype(be32(reinterpret_cast<const unsigned char *>(reply.constData()) + 1))) {
        const qint64 left = until - QDateTime::currentMSecsSinceEpoch();
        pollfd pfd{fd, POLLIN, 0};
        if (left <= 0 || ::poll(&pfd, 1, int(left)) <= 0) break;
        char buf[4096];
        const ssize_t n = ::recv(fd, buf, sizeof buf, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        reply.append(buf, n);
        if (reply.size() > 1024 * 1024) break;
    }
    ::close(fd);
    if (reply.size() < 5) return -1;
    if (text) *text = reply.mid(5);
    return uchar(reply.at(0));
}
}
