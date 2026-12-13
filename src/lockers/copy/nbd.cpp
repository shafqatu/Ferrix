#include "nbd.h"

#include <QFile>

#include <cerrno>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace lockers
{
namespace
{
constexpr quint64 kNbdMagic = 0x4e42444d41474943ULL;     // "NBDMAGIC"
constexpr quint64 kOptMagic = 0x49484156454F5054ULL;     // "IHAVEOPT"
constexpr quint32 kRequestMagic = 0x25609513;
constexpr quint32 kReplyMagic = 0x67446698;
constexpr quint16 kFixedNewstyle = 1, kNoZeroes = 2;
constexpr quint32 kOptExportName = 1;
constexpr quint16 kCmdRead = 0, kCmdDisc = 2;
constexpr int kWaitMs = 60000;   // a read slower than a minute: QEMU is stuck

void put16(unsigned char *p, quint16 v) { p[0] = v >> 8; p[1] = v; }
void put32(unsigned char *p, quint32 v) { for (int i = 0; i < 4; ++i) p[i] = v >> (24 - 8 * i); }
void put64(unsigned char *p, quint64 v) { for (int i = 0; i < 8; ++i) p[i] = v >> (56 - 8 * i); }
quint16 get16(const unsigned char *p) { return quint16(p[0]) << 8 | p[1]; }
quint32 get32(const unsigned char *p) { quint32 v = 0; for (int i = 0; i < 4; ++i) v = v << 8 | p[i]; return v; }
quint64 get64(const unsigned char *p) { quint64 v = 0; for (int i = 0; i < 8; ++i) v = v << 8 | p[i]; return v; }
}

NbdReader::~NbdReader() { close(); }

bool NbdReader::sendAll(const void *data, size_t length, QString *why)
{
    const char *p = static_cast<const char *>(data);
    while (length > 0) {
        pollfd pf{m_fd, POLLOUT, 0};
        if (::poll(&pf, 1, kWaitMs) <= 0) { *why = QStringLiteral("The disk picture stopped answering."); return false; }
        const ssize_t n = ::send(m_fd, p, length, MSG_NOSIGNAL);
        if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        if (n <= 0) { *why = QString::fromLocal8Bit(std::strerror(errno)); return false; }
        p += n;
        length -= size_t(n);
    }
    return true;
}

bool NbdReader::readAll(void *data, size_t length, QString *why)
{
    char *p = static_cast<char *>(data);
    while (length > 0) {
        pollfd pf{m_fd, POLLIN, 0};
        if (::poll(&pf, 1, kWaitMs) <= 0) { *why = QStringLiteral("The disk picture stopped answering."); return false; }
        const ssize_t n = ::recv(m_fd, p, length, 0);
        if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        if (n == 0) { *why = QStringLiteral("QEMU closed the disk picture."); return false; }
        if (n < 0) { *why = QString::fromLocal8Bit(std::strerror(errno)); return false; }
        p += n;
        length -= size_t(n);
    }
    return true;
}

bool NbdReader::open(const QString &socketPath, const QByteArray &exportName, QString *why)
{
    close();
    const QByteArray path = QFile::encodeName(socketPath);
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (size_t(path.size()) >= sizeof addr.sun_path) { *why = QStringLiteral("The socket's path is too long."); return false; }
    std::memcpy(addr.sun_path, path.constData(), size_t(path.size()));
    m_fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (m_fd < 0 || ::connect(m_fd, reinterpret_cast<sockaddr *>(&addr), sizeof addr) != 0) {
        *why = QString::fromLocal8Bit(std::strerror(errno));
        close();
        return false;
    }
    // Server: NBDMAGIC, IHAVEOPT, its handshake flags
    unsigned char hello[18];
    if (!readAll(hello, sizeof hello, why)) { close(); return false; }
    if (get64(hello) != kNbdMagic || get64(hello + 8) != kOptMagic || !(get16(hello + 16) & kFixedNewstyle)) {
        *why = QStringLiteral("That isn't an NBD server that this understands.");
        close();
        return false;
    }
    const bool noZeroes = get16(hello + 16) & kNoZeroes;
    unsigned char flags[4];
    put32(flags, kFixedNewstyle | (noZeroes ? kNoZeroes : 0));
    // The export by name: IHAVEOPT, option, length, name
    QByteArray opt(16, '\0');
    put64(reinterpret_cast<unsigned char *>(opt.data()), kOptMagic);
    put32(reinterpret_cast<unsigned char *>(opt.data()) + 8, kOptExportName);
    put32(reinterpret_cast<unsigned char *>(opt.data()) + 12, quint32(exportName.size()));
    opt += exportName;
    if (!sendAll(flags, sizeof flags, why) || !sendAll(opt.constData(), size_t(opt.size()), why)) { close(); return false; }
    // Its size and transmission flags (and 124 zeroes, unless left out)
    unsigned char info[10];
    if (!readAll(info, sizeof info, why)) { close(); return false; }
    m_size = qint64(get64(info));
    if (!noZeroes) {
        char zeroes[124];
        if (!readAll(zeroes, sizeof zeroes, why)) { close(); return false; }
    }
    return true;
}

bool NbdReader::read(qint64 offset, quint32 length, char *out, QString *why)
{
    if (m_fd < 0) { *why = QStringLiteral("Not open."); return false; }
    unsigned char req[28];
    put32(req, kRequestMagic);
    put16(req + 4, 0);
    put16(req + 6, kCmdRead);
    const quint64 handle = m_handle++;
    put64(req + 8, handle);
    put64(req + 16, quint64(offset));
    put32(req + 24, length);
    if (!sendAll(req, sizeof req, why)) return false;
    unsigned char reply[16];
    if (!readAll(reply, sizeof reply, why)) return false;
    if (get32(reply) != kReplyMagic || get64(reply + 8) != handle) { *why = QStringLiteral("The disk picture answered out of turn."); return false; }
    if (const quint32 err = get32(reply + 4)) { *why = QStringLiteral("Reading the disk picture failed (%1).").arg(QString::fromLocal8Bit(std::strerror(int(err)))); return false; }
    return readAll(out, length, why);
}

void NbdReader::close()
{
    if (m_fd < 0) return;
    unsigned char req[28]{};
    put32(req, kRequestMagic);
    put16(req + 6, kCmdDisc);
    put64(req + 8, m_handle++);
    ::send(m_fd, req, sizeof req, MSG_NOSIGNAL | MSG_DONTWAIT);
    ::close(m_fd);
    m_fd = -1;
}
}
