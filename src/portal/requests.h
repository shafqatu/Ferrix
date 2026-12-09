#pragma once
// The objects xdg-desktop-portal expects next to each call. A Request lives
// at the handle path while the person is being asked; the portal calls its
// Close() when the app gives up. A Session lives at the session path from
// CreateSession until either side closes it; Closed() tells the portal we
// ended it (the share was stopped from the top bar, or the window closed).
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QObject>
#include <QPointer>
#include <QVariant>
#include <QVariantMap>

namespace portal
{
class ShareStream;

class Request : public QObject
{
    Q_OBJECT

  public:
    /** Exports org.freedesktop.impl.portal.Request at path and holds back the call's reply. */
    Request(const QDBusConnection &bus, const QString &path, const QDBusMessage &call, QObject *parent = nullptr);
    ~Request() override;
    QString path() const { return m_path; }
    bool answered() const { return m_answered; }
    /** Sends the call's reply (once), takes the object off the bus and goes. */
    void reply(uint response, const QVariantMap &results = {});

  signals:
    /** The app gave up: stop asking. The reply (response 2) has been sent. */
    void closed();

  private:
    friend class RequestAdaptor;
    void close();
    QDBusConnection m_bus;
    QString m_path;
    QDBusMessage m_call;
    bool m_exported = false;
    bool m_answered = false;
};

class RequestAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Request")

  public:
    explicit RequestAdaptor(Request *parent) : QDBusAbstractAdaptor(parent), m_request(parent) {}

  public slots:
    void Close() { m_request->close(); }

  private:
    Request *m_request;
};

class Session : public QObject
{
    Q_OBJECT

  public:
    Session(const QDBusConnection &bus, const QString &path, const QString &appId, QObject *parent = nullptr);
    ~Session() override;
    QString path() const { return m_path; }
    QString appId() const { return m_appId; }
    bool exported() const { return m_exported; }

    // What SelectSources asked for
    uint types = 1;           // Monitor
    bool multiple = false;
    uint cursorMode = 1;      // Hidden
    uint persistMode = 0;
    QVariantMap restored;     // the app's restore data, when it was ours
    bool sourcesSelected = false;

    // While asking and sharing
    int askId = -1;
    // The Start call waiting for its answer. A QPointer: the app may close the
    // request (and it goes) while a share is still being set up
    QPointer<Request> starting;
    ShareStream *share = nullptr;
    QString label;            // the app's name, for the light and Stop
    bool started = false;

    /**
     * Ends it: stops asking and sharing and takes it off the bus. notify:
     * we ended it, so the portal (and the app) hear Closed.
     */
    void close(bool notify);

  signals:
    void closing(Session *session);

  private:
    friend class SessionAdaptor;
    QDBusConnection m_bus;
    QString m_path;
    QString m_appId;
    bool m_exported = false;
    bool m_closed = false;
};

class SessionAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Session")
    Q_PROPERTY(uint version READ version)

  public:
    explicit SessionAdaptor(Session *parent);
    uint version() const { return 1; }

  public slots:
    void Close();

  signals:
    // Sent by Session::close() itself (see there); declared for introspection
    void Closed();

  private:
    Session *m_session;
};
}
