#include "promptcontroller.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSocketNotifier>

#include <openssl/crypto.h>

#include <cerrno>
#include <sys/socket.h>
#include <unistd.h>

namespace
{
PromptController *s_instance = nullptr;

void wipeString(QString &s)
{
    if (s.isEmpty()) return;
    OPENSSL_cleanse(s.data(), size_t(s.size()) * sizeof(QChar));
    s.clear();
}
}

PromptController::PromptController(int fd, const QString &demo, QObject *parent) : QObject(parent), m_fd(fd), m_demo(demo)
{
    s_instance = this;
    if (!m_demo.isEmpty()) {
        loadDemo(m_demo);
        return;
    }
    if (m_fd < 0) return;
    m_notifier = new QSocketNotifier(qintptr(m_fd), QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &PromptController::onReadable);
}

PromptController::~PromptController()
{
    if (m_fd >= 0) ::close(m_fd);
    if (s_instance == this) s_instance = nullptr;
}

PromptController *PromptController::create(QQmlEngine *, QJSEngine *engine)
{
    engine->setObjectOwnership(s_instance, QJSEngine::CppOwnership);
    return s_instance;
}

void PromptController::onReadable()
{
    QByteArray buf(64 * 1024, Qt::Uninitialized);
    ssize_t n;
    do n = ::recv(m_fd, buf.data(), size_t(buf.size()), 0); while (n < 0 && errno == EINTR);
    if (n <= 0) {
        // The daemon closed the prompt (or went away).
        QCoreApplication::quit();
        return;
    }
    buf.truncate(n);
    const QVariantMap msg = QJsonDocument::fromJson(buf).object().toVariantMap();
    const QString type = msg.value("type").toString();
    if (type == "show") {
        const bool first = m_card.isEmpty();
        m_card = msg;
        m_error.clear();
        setBusy(false);
        emit changed();
        emit errorChanged();
        emit clearFields();
        if (first) emit shown();
    } else if (type == "result") {
        if (msg.value("done").toBool()) {
            QCoreApplication::quit();
            return;
        }
        m_error = msg.value("error").toString();
        setBusy(false);
        emit errorChanged();
        emit clearFields();
    }
}

void PromptController::send(QVariantMap answer)
{
    answer.insert("type", "answer");
    QByteArray data = QJsonDocument(QJsonObject::fromVariantMap(answer)).toJson(QJsonDocument::Compact);
    if (m_fd >= 0)
        while (::send(m_fd, data.constData(), size_t(data.size()), MSG_NOSIGNAL) < 0 && errno == EINTR) {}
    OPENSSL_cleanse(data.data(), size_t(data.size()));
}

void PromptController::setBusy(bool b)
{
    if (m_busy == b) return;
    m_busy = b;
    emit busyChanged();
}

void PromptController::submit(const QVariantMap &values)
{
    if (m_busy) return;
    QVariantMap answer{{"action", "submit"}};
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        QString v = it.value().toString();
        answer.insert(it.key(), v);
        wipeString(v);
    }
    if (!m_demo.isEmpty()) {
        m_error = tr("That isn’t the password your keyring is locked with.");
        emit errorChanged();
        emit clearFields();
        return;
    }
    setBusy(true);   // Argon2id takes a moment
    send(answer);
}

void PromptController::choose(const QString &action)
{
    if (m_busy) return;
    if (!m_demo.isEmpty()) {
        QCoreApplication::quit();
        return;
    }
    send({{"action", action}});
}

void PromptController::cancel()
{
    if (!m_demo.isEmpty() || m_fd < 0) {
        QCoreApplication::quit();
        return;
    }
    send({{"action", "cancel"}});
}

void PromptController::loadDemo(const QString &spec)
{
    // Sample cards for snapshots: the same words the daemon sends.
    const QString kind = spec.section(':', 0, 0);
    const QString asked = tr("Asked by /usr/lib/firefox-esr/firefox-esr");
    QVariantMap c{{"kind", kind}, {"app", "Firefox ESR"}, {"detail", asked}};
    if (kind == "unlock") {
        c.insert("title", tr("Type your login password to unlock your passwords"));
        c.insert("message", tr("Mail wants to use your keyring, which is locked."));
        c.insert("detail", tr("Asked by /usr/bin/ferrix-mail"));
        c.insert("fields", QStringList{"password"});
        c.insert("primary", tr("Unlock"));
        c.insert("secondary", tr("I Don’t Know It…"));
    } else if (kind == "create") {
        c.insert("title", tr("Set up your keyring"));
        c.insert("message", tr("Mail wants to keep a password. Type your login password: your keyring is locked with it and opens when you log in."));
        c.insert("detail", tr("Asked by /usr/bin/ferrix-mail"));
        c.insert("fields", QStringList{"password", "repeat"});
        c.insert("primary", tr("Set Up"));
    } else if (kind == "reask") {
        c.insert("title", tr("Firefox ESR wants to fill your password for github.com"));
        c.insert("message", tr("Type your login password to allow this. Firefox ESR won’t ask again for 5 minutes."));
        c.insert("detail", tr("Asked by /usr/libexec/ferrix/ferrix-passwords-bridge, started by Firefox ESR"));
        c.insert("fields", QStringList{"password"});
        c.insert("primary", tr("Allow"));
        c.insert("icon", "key");
    } else if (kind == "access") {
        c.insert("title", tr("Allow Evolution to use a password saved by Mail?"));
        c.insert("message", tr("Ferrix Mail: me@example.com password"));
        c.insert("detail", tr("Asked by /usr/bin/evolution"));
        c.insert("icon", "app");
        c.insert("choices", QVariantList{QVariantMap{{"action", "deny"}, {"label", tr("Don’t Allow")}},
                                         QVariantMap{{"action", "once"}, {"label", tr("Allow Once")}},
                                         QVariantMap{{"action", "always"}, {"label", tr("Always Allow")}, {"primary", true}}});
    } else if (kind == "oldpassword") {
        c.insert("title", tr("Your login password was changed"));
        c.insert("message", tr("Type the password you used before. Your keyring opens with it once, and from then on with your new login password."));
        c.insert("detail", tr("Asked by /usr/bin/ferrix-mail"));
        c.insert("fields", QStringList{"password"});
        c.insert("labels", QVariantMap{{"password", tr("Previous password")}});
        c.insert("primary", tr("Open"));
        c.insert("secondary", tr("Start a New Keyring…"));
    } else if (kind == "export") {
        c.insert("title", tr("Passwords wants to export your passwords"));
        c.insert("message", tr("Everything in your keyring is saved to “Passwords 2026-11-30.ferrixkeys”, encrypted with a passphrase you choose. You’ll need it to import the file on your new computer; without it nobody can read the file."));
        c.insert("detail", tr("Asked by /usr/bin/ferrix-passwords"));
        c.insert("fields", QStringList{"password", "passphrase", "repeat"});
        c.insert("primary", tr("Export"));
        c.insert("icon", "export");
    } else if (kind == "import") {
        c.insert("title", tr("Passwords wants to import passwords"));
        c.insert("message", tr("Type the passphrase “Passwords 2026-11-30.ferrixkeys” was exported with."));
        c.insert("detail", tr("Asked by /usr/bin/ferrix-passwords"));
        c.insert("fields", QStringList{"passphrase"});
        c.insert("primary", tr("Import"));
        c.insert("icon", "import");
    } else {   // reset
        c.insert("kind", "reset");
        c.insert("title", tr("Start a new keyring?"));
        c.insert("message", tr("Your saved passwords are set aside, still locked with your previous password, in case you remember it. The new keyring opens with your login password."));
        c.insert("detail", tr("Asked by /usr/bin/ferrix-mail"));
        c.insert("primary", tr("Start New Keyring"));
        c.insert("danger", true);
    }
    m_card = c;
    if (spec.endsWith(":error")) m_error = tr("That isn’t the password your keyring is locked with.");
}
