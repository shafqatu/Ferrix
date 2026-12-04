#pragma once
#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

// Talks to greetd over $GREETD_SOCK and lists the people who can log in.
// Exposed to QML as the singleton "Greeter".
class Greeter : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList users READ users CONSTANT)
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)        // idle, busy, error
    Q_PROPERTY(QString message READ message NOTIFY stateChanged)    // what to tell the person
    Q_PROPERTY(QString prompt READ prompt NOTIFY stateChanged)      // current PAM prompt, if not a password
    Q_PROPERTY(QString timeText READ timeText NOTIFY clockChanged)
    Q_PROPERTY(QString dateText READ dateText NOTIFY clockChanged)
    Q_PROPERTY(QVariantMap network READ network NOTIFY factsChanged)
    Q_PROPERTY(QVariantMap battery READ battery NOTIFY factsChanged)
    Q_PROPERTY(QString keyboardLayout READ keyboardLayout CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(bool developmentBuild READ developmentBuild CONSTANT)
    Q_PROPERTY(bool canPower READ canPower CONSTANT)
    Q_PROPERTY(bool accelerated READ accelerated CONSTANT)

public:
    explicit Greeter(QObject *parent = nullptr);
    QVariantList users() const { return m_users; }
    QString state() const { return m_state; }
    QString message() const { return m_message; }
    QString prompt() const { return m_prompt; }
    QString timeText() const { return m_timeText; }
    QString dateText() const { return m_dateText; }
    QVariantMap network() const { return m_network; }
    QVariantMap battery() const { return m_battery; }
    QString keyboardLayout() const;
    QString version() const;
    bool developmentBuild() const;
    bool canPower() const { return true; }
    bool accelerated() const { return !qEnvironmentVariableIsSet("QT_QUICK_BACKEND"); }

    Q_INVOKABLE void login(const QString &user, const QString &secret);
    Q_INVOKABLE void answer(const QString &response);   // to a non-password prompt
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void restart();
    Q_INVOKABLE void shutDown();

signals:
    void stateChanged();
    void clockChanged();
    void factsChanged();
    void sessionStarted();

private:
    // What each request was, so its reply is read as the answer to it:
    // greetd answers every request once, in the order sent.
    enum class Req { Create, Answer, Start, Cancel };
    struct Pending { Req kind; bool dropped; };

    bool ensureConnected();
    void send(const QJsonObject &msg, Req kind);
    void sendCancel();
    void readIncoming();
    void handle(const QJsonObject &reply);
    void setState(const QString &s, const QString &m = {}, const QString &p = {});
    void loadUsers();
    void tick();
    void refreshFacts();

    QLocalSocket m_socket;
    QByteArray m_buffer;
    QList<Pending> m_pending;
    QVariantList m_users;
    QString m_state = "idle", m_message, m_prompt, m_secret, m_user;
    bool m_sessionCreated = false;
    QTimer m_clock, m_facts;
    QString m_timeText, m_dateText;
    QVariantMap m_network, m_battery;
};
