#include "qmp.h"

#include <QJsonDocument>
#include <QSocketNotifier>
#include <QTimer>

#include <cerrno>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace lockers
{
Qmp::Qmp(const QString &path, QObject *parent) : QObject(parent), m_path(path) {}

Qmp::~Qmp() { close(); }

void Qmp::open()
{
    close();
    m_fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    sockaddr_un sa{};
    sa.sun_family = AF_UNIX;
    const QByteArray p = m_path.toLocal8Bit();
    if (m_fd < 0 || p.size() >= int(sizeof(sa.sun_path))) {
        const QString why = QStringLiteral("no socket");
        QTimer::singleShot(0, this, [this, why] { emit failed(why); });
        return;
    }
    memcpy(sa.sun_path, p.constData(), p.size());
    if (::connect(m_fd, reinterpret_cast<sockaddr *>(&sa), sizeof(sa)) != 0 && errno != EINPROGRESS && errno != EAGAIN) {
        const QString why = QString::fromLocal8Bit(strerror(errno));
        ::close(m_fd);
        m_fd = -1;
        QTimer::singleShot(0, this, [this, why] { emit failed(why); });
        return;
    }
    m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &Qmp::readSome);
    // QEMU speaks first ({"QMP": …}); if it doesn't, it isn't there
    QTimer::singleShot(8000, this, [this] {
        if (!m_greeted && m_fd >= 0) {
            close();
            emit failed(QStringLiteral("QEMU didn't answer"));
        }
    });
}

void Qmp::close()
{
    const bool wasOpen = m_fd >= 0;
    delete m_notifier;
    m_notifier = nullptr;
    if (m_fd >= 0) ::close(m_fd);
    m_fd = -1;
    m_buffer.clear();
    m_ready = m_greeted = false;
    const auto waiting = m_waiting;
    m_waiting.clear();
    for (const Reply &r : waiting)
        if (r) r(QJsonValue(), QStringLiteral("The virtual machine stopped."));
    if (wasOpen) emit closed();
}

bool Qmp::send(const QByteArray &line, int fd)
{
    if (m_fd < 0) return false;
    qsizetype done = 0;
    bool fdSent = fd < 0;
    while (done < line.size()) {
        iovec iov{const_cast<char *>(line.constData() + done), size_t(line.size() - done)};
        msghdr msg{};
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        alignas(cmsghdr) char ctrl[CMSG_SPACE(sizeof(int))] = {};
        if (!fdSent) {
            msg.msg_control = ctrl;
            msg.msg_controllen = sizeof(ctrl);
            cmsghdr *c = CMSG_FIRSTHDR(&msg);
            c->cmsg_level = SOL_SOCKET;
            c->cmsg_type = SCM_RIGHTS;
            c->cmsg_len = CMSG_LEN(sizeof(int));
            memcpy(CMSG_DATA(c), &fd, sizeof(int));
        }
        const ssize_t n = ::sendmsg(m_fd, &msg, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EAGAIN || errno == EINTR) {
                pollfd pf{m_fd, POLLOUT, 0};
                ::poll(&pf, 1, 1000);
                continue;
            }
            return false;
        }
        fdSent = true;
        done += n;
    }
    return true;
}

void Qmp::call(const QString &command, const QJsonObject &args, Reply done, int fd)
{
    const int id = m_next++;
    QJsonObject o{{"execute", command}, {"id", id}};
    if (!args.isEmpty()) o.insert(QStringLiteral("arguments"), args);
    if (!m_ready && command != QLatin1String("qmp_capabilities")) {
        if (done) QTimer::singleShot(0, this, [done] { done(QJsonValue(), QStringLiteral("Not connected to the virtual machine.")); });
        return;
    }
    if (done) m_waiting.insert(id, done);
    if (!send(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n', fd)) {
        const Reply r = m_waiting.take(id);
        if (r) QTimer::singleShot(0, this, [r] { r(QJsonValue(), QStringLiteral("The virtual machine stopped.")); });
    }
}

void Qmp::readSome()
{
    char buf[16384];
    for (;;) {
        const ssize_t n = ::read(m_fd, buf, sizeof(buf));
        if (n > 0) {
            m_buffer.append(buf, n);
            if (m_buffer.size() > (64 << 20)) { close(); return; }
            continue;
        }
        if (n == 0 || (errno != EAGAIN && errno != EINTR)) {
            close();
            return;
        }
        break;
    }
    int nl;
    while ((nl = m_buffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_buffer.left(nl);
        m_buffer.remove(0, nl + 1);
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        if (!o.isEmpty()) handle(o);
        if (m_fd < 0) return;
    }
}

void Qmp::handle(const QJsonObject &o)
{
    if (o.contains(QLatin1String("QMP"))) {
        m_greeted = true;
        call(QStringLiteral("qmp_capabilities"), {}, [this](const QJsonValue &, const QString &e) {
            if (!e.isEmpty()) {
                emit failed(e);
                return;
            }
            m_ready = true;
            emit ready();
        });
        return;
    }
    if (o.contains(QLatin1String("event"))) {
        emit event(o.value(QLatin1String("event")).toString(), o.value(QLatin1String("data")).toObject());
        return;
    }
    const int id = o.value(QLatin1String("id")).toInt(-1);
    const Reply r = m_waiting.take(id);
    if (!r) return;
    if (o.contains(QLatin1String("error")))
        r(QJsonValue(), o.value(QLatin1String("error")).toObject().value(QLatin1String("desc")).toString(QStringLiteral("QEMU refused it.")));
    else
        r(o.value(QLatin1String("return")), QString());
}
}   // namespace lockers
