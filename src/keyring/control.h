#pragma once
// The control socket: $XDG_RUNTIME_DIR/ferrix-keyring/control, a Unix
// socket only the user can open (0600 in a 0700 folder). systemd's
// ferrix-keyring.socket owns it from the moment the user's service manager
// starts, so PAM's helper can connect before the daemon runs; connecting
// starts it. The daemon also accepts only peers of its own uid
// (SO_PEERCRED).
//
// Not the session bus, because the login password travels here: the bus
// can be watched by every program of the user, this socket can't.
//
// Frame: "FKR1", one byte op, one byte field count, then per field a 4-byte
// big-endian length and the bytes. Replies: one byte code, 4-byte length, text.
//   'U' password            unlock (or set up) with the login password
//   'C' old, new            the login password changed
//   'S'                     status as JSON (no secrets)
#include "secure.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>

#include <functional>
#include <vector>

class QSocketNotifier;

namespace keyring
{
class Broker;

QString controlSocketPath(const QString &runtimeDir = QString());

class ControlServer : public QObject
{
    Q_OBJECT

  public:
    using StatusFn = std::function<QByteArray()>;
    ControlServer(Broker &broker, StatusFn status, QObject *parent = nullptr);
    ~ControlServer() override;
    /** Use the socket systemd passed (LISTEN_FDS), or make our own. */
    bool listen(const QString &path = QString());

  private:
    struct Client
    {
        int fd = -1;
        QSocketNotifier *notifier = nullptr;
        QByteArray buffer;
        qint64 since = 0;
    };
    void onAccept();
    void onReadable(int fd);
    void drop(int fd);
    void handle(Client &c, char op, std::vector<SecureBytes> &fields);

    Broker &m_broker;
    StatusFn m_status;
    int m_listenFd = -1;
    bool m_ownSocket = false;
    QString m_path;
    QSocketNotifier *m_notifier = nullptr;
    QHash<int, Client> m_clients;
};

/**
 * Client side (PAM helper, CLI): connect, retrying for up to `waitMs` while
 * the socket isn't there yet; send; wait for the reply. Returns the reply
 * code, or -1 if nothing answered.
 */
int controlRequest(const QString &path, char op, const QList<const SecureBytes *> &fields, int waitMs, int replyMs,
                   QByteArray *text = nullptr);
}
