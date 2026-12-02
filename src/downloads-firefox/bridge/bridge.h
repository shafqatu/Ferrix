#pragma once
// The add-on's requests, checked strictly and passed on to Ferrix Downloads
// (org.ferrix.Downloads on the session bus). See ../README.md for the message
// set and the reasons behind each rule.
//
//  - The bridge only ever talks to the add-on (Firefox starts it for
//    allowed_extensions and passes the add-on's id; main.cpp checks that and
//    that our parent is Firefox).
//  - It makes the D-Bus calls itself, with no helper in between: Downloads
//    trusts a hand-over only from this program, started by Firefox.
//  - Every message is checked (types, sizes, http(s) addresses, a plain file
//    name, well-formed cookies). Nothing is logged: Firefox shows a host's
//    stderr in its console, and a hand-over carries the site's cookies.
#include "framing.h"
#include "look.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QJsonObject>
#include <QObject>
#include <QSet>

#include <functional>

namespace ferrix::downloads
{
class Bridge : public QObject
{
  public:
    static constexpr int kProtocol = 1;
    static constexpr int kMaxPending = 16;
    /** Downloads may be started by D-Bus activation on the first call: wait for it. */
    static constexpr int kCallTimeoutMs = 25 * 1000;

    Bridge(Framing &io, ferrix::passwords::LookWatcher &look, int timeoutMs = kCallTimeoutMs, QObject *parent = nullptr);

    void handle(QByteArray &json);
    void oversized(quint32 length);
    /** shell.json changed: tell the add-on. */
    void lookChanged();

  private:
    void ok(qint64 id, const QJsonObject &result = {});
    void fail(qint64 id, const QString &code);
    /** An error before the request was accepted (it was never counted as open). */
    void reject(qint64 id, const QString &code);
    void write(const QJsonObject &message);

    /** One call to Downloads; `then` gets the reply, errors are answered here. */
    void call(qint64 id, const QString &method, const QVariantList &args, std::function<void(const QDBusMessage &)> then);

    void settings(qint64 id);
    void handOver(qint64 id, const QJsonObject &request);
    void takeBack(qint64 id, const QString &download);
    void show(qint64 id);

    Framing &m_io;
    ferrix::passwords::LookWatcher &m_look;
    int m_timeoutMs;
    QDBusConnection m_bus;
    QSet<qint64> m_open;   // requests not answered yet
};
}
