#pragma once
// The prompt's side of the socket pair with the daemon (see ../prompter.h):
// it receives the card to show, sends back what the person typed or chose,
// and shows the daemon's verdict ("That isn't the password…"). The daemon
// writes all the words; this only lays them out.
#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class QSocketNotifier;

class PromptController : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Prompt)
    QML_SINGLETON
    Q_PROPERTY(QString kind READ kind NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QString detail READ detail NOTIFY changed)
    Q_PROPERTY(QString app READ app NOTIFY changed)
    Q_PROPERTY(QString icon READ icon NOTIFY changed)
    Q_PROPERTY(QStringList fields READ fields NOTIFY changed)
    Q_PROPERTY(QVariantMap labels READ labels NOTIFY changed)
    Q_PROPERTY(QString primary READ primary NOTIFY changed)
    Q_PROPERTY(QString secondary READ secondary NOTIFY changed)
    Q_PROPERTY(bool danger READ danger NOTIFY changed)
    Q_PROPERTY(QVariantList choices READ choices NOTIFY changed)
    // The whole card, for the passkey sheets' extra parts (site, accounts, ways…)
    Q_PROPERTY(QVariantMap card READ card NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool demo READ demo CONSTANT)
    // A finger works here too (Passwords' question): waiting, retry, missed,
    // matched, password, "" (none); the daemon passes on the finger broker's word
    Q_PROPERTY(QString finger READ finger NOTIFY fingerChanged)
    Q_PROPERTY(int fingerTries READ fingerTries NOTIFY fingerChanged)

  public:
    /** fd: the socket from the daemon; demo: a sample card for snapshots ("" = none). */
    PromptController(int fd, const QString &demo, QObject *parent = nullptr);
    ~PromptController() override;
    static PromptController *create(QQmlEngine *, QJSEngine *);

    QString kind() const { return m_card.value("kind").toString(); }
    QString title() const { return m_card.value("title").toString(); }
    QString message() const { return m_card.value("message").toString(); }
    QString detail() const { return m_card.value("detail").toString(); }
    QString app() const { return m_card.value("app").toString(); }
    QString icon() const { return m_card.value("icon", QStringLiteral("lock")).toString(); }
    QStringList fields() const { return m_card.value("fields").toStringList(); }
    QVariantMap labels() const { return m_card.value("labels").toMap(); }
    QString primary() const { return m_card.value("primary").toString(); }
    QString secondary() const { return m_card.value("secondary").toString(); }
    bool danger() const { return m_card.value("danger").toBool(); }
    QVariantList choices() const { return m_card.value("choices").toList(); }
    QVariantMap card() const { return m_card; }
    QString error() const { return m_error; }
    bool busy() const { return m_busy; }
    bool demo() const { return !m_demo.isEmpty(); }
    QString finger() const { return m_finger; }
    int fingerTries() const { return m_fingerTries; }

    /** The typed values ({password, repeat, passphrase}); they are wiped after sending. */
    Q_INVOKABLE void submit(const QVariantMap &values);
    /** A button without typing: once, always, deny, reset; for passkeys other, back, usekey, usepassword, ok. */
    Q_INVOKABLE void choose(const QString &action);
    Q_INVOKABLE void cancel();

  signals:
    void changed();
    void errorChanged();
    void busyChanged();
    void fingerChanged();
    /** A card arrived: show the window. */
    void shown();
    /** Empty the fields (after a wrong password). */
    void clearFields();

  private:
    void onReadable();
    void send(QVariantMap answer);
    void setBusy(bool b);
    void loadDemo(const QString &kind);
    void loadPasskeyDemo(const QString &kind, QVariantMap &card);

    int m_fd = -1;
    QSocketNotifier *m_notifier = nullptr;
    QVariantMap m_card;
    QString m_error;
    QString m_demo;
    bool m_busy = false;
    QString m_finger;
    int m_fingerTries = 0;
};
