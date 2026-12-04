// GLib's headers use "signals" as a name, which Qt defines as a keyword:
// they come first.
#define POLKIT_AGENT_I_KNOW_API_IS_SUBJECT_TO_CHANGE
#include <polkit/polkit.h>
#include <polkitagent/polkitagent.h>

#include "polkitagent.h"

#include <QDebug>
#include <QMetaObject>

#include <pwd.h>
#include <unistd.h>

// ---- the listener polkit calls (a GObject subclass) ------------------------------
namespace
{
typedef struct _FerrixListener
{
    PolkitAgentListener parent;
    AdminAgent *owner;
} FerrixListener;
typedef struct _FerrixListenerClass
{
    PolkitAgentListenerClass parent_class;
} FerrixListenerClass;

G_DEFINE_TYPE(FerrixListener, ferrix_listener, POLKIT_AGENT_TYPE_LISTENER)

void ferrix_listener_initiate(PolkitAgentListener *listener, const gchar *actionId, const gchar *message, const gchar *,
                              PolkitDetails *details, const gchar *cookie, GList *identities, GCancellable *cancellable,
                              GAsyncReadyCallback callback, gpointer userData)
{
    auto *self = reinterpret_cast<FerrixListener *>(listener);
    GTask *task = g_task_new(listener, cancellable, callback, userData);
    if (!self->owner) {
        g_task_return_new_error(task, POLKIT_ERROR, POLKIT_ERROR_FAILED, "The Ferrix agent is shutting down");
        g_object_unref(task);
        return;
    }
    QVariantMap d;
    if (details) {
        gchar **keys = polkit_details_get_keys(details);
        for (gchar **k = keys; k && *k; ++k) d.insert(QString::fromUtf8(*k), QString::fromUtf8(polkit_details_lookup(details, *k)));
        g_strfreev(keys);
    }
    self->owner->begin(task, QString::fromUtf8(actionId), QString::fromUtf8(message), d, QString::fromUtf8(cookie), identities, cancellable);
}

gboolean ferrix_listener_finish(PolkitAgentListener *, GAsyncResult *result, GError **error)
{
    return g_task_propagate_boolean(G_TASK(result), error);
}

void ferrix_listener_init(FerrixListener *self) { self->owner = nullptr; }
void ferrix_listener_class_init(FerrixListenerClass *klass)
{
    PolkitAgentListenerClass *listener = POLKIT_AGENT_LISTENER_CLASS(klass);
    listener->initiate_authentication = ferrix_listener_initiate;
    listener->initiate_authentication_finish = ferrix_listener_finish;
}

AdminAgent *s_instance = nullptr;

QString displayName(uid_t uid)
{
    const passwd *pw = getpwuid(uid);
    if (!pw) return QString::number(uid);
    QString gecos = QString::fromUtf8(pw->pw_gecos).section(',', 0, 0).trimmed();
    return gecos.isEmpty() ? QString::fromUtf8(pw->pw_name) : gecos;
}
}   // namespace

// ---- one request ---------------------------------------------------------------------
struct AdminAgent::Pending
{
    GTask *task = nullptr;
    QString action, message, cookie;
    QVariantMap details;
    PolkitIdentity *identity = nullptr;
    QString user;
    GCancellable *cancellable = nullptr;
    gulong cancelId = 0;
    bool prepared = false;
};

AdminAgent::AdminAgent(QObject *parent) : QObject(parent)
{
    s_instance = this;
    // Pictures without a session (main.cpp's FERRIX_SHELL_PICTURE): nothing to answer
    if (qEnvironmentVariableIsSet("FERRIX_SHELL_PICTURE")) return;
    GError *error = nullptr;
    PolkitSubject *subject = nullptr;
    const QByteArray sessionId = qgetenv("XDG_SESSION_ID");
    if (!sessionId.isEmpty()) subject = polkit_unix_session_new(sessionId.constData());
    else subject = polkit_unix_session_new_for_process_sync(getpid(), nullptr, &error);
    if (!subject) {
        qWarning("ferrix-shell: no login session, so no password prompts: %s", error ? error->message : "?");
        g_clear_error(&error);
        return;
    }
    auto *listener = static_cast<FerrixListener *>(g_object_new(ferrix_listener_get_type(), nullptr));
    listener->owner = this;
    m_listener = listener;
    m_handle = polkit_agent_listener_register(POLKIT_AGENT_LISTENER(listener), POLKIT_AGENT_REGISTER_FLAGS_NONE, subject,
                                              "/org/ferrix/PolicyKit1/AuthenticationAgent", nullptr, &error);
    if (!m_handle) {
        qWarning("ferrix-shell: couldn't become the session's polkit agent: %s", error ? error->message : "?");
        g_clear_error(&error);
    }
    g_object_unref(subject);
}

AdminAgent::~AdminAgent()
{
    if (m_handle) polkit_agent_listener_unregister(m_handle);
    while (!m_queue.isEmpty()) finish(false, true);
    if (m_listener) {
        static_cast<FerrixListener *>(m_listener)->owner = nullptr;
        g_object_unref(m_listener);
    }
    if (s_instance == this) s_instance = nullptr;
}

AdminAgent *AdminAgent::instance() { return s_instance; }

void AdminAgent::begin(GTask *task, const QString &actionId, const QString &message, const QVariantMap &details,
                       const QString &cookie, GList *identities, GCancellable *cancellable)
{
    auto *p = new Pending;
    p->task = task;
    p->action = actionId;
    p->message = message;
    p->details = details;
    p->cookie = cookie;
    // Ask for the person's own password when they are an administrator,
    // otherwise for the first administrator's.
    for (GList *l = identities; l; l = l->next) {
        auto *id = static_cast<PolkitIdentity *>(l->data);
        if (!POLKIT_IS_UNIX_USER(id)) continue;
        const uid_t uid = uid_t(polkit_unix_user_get_uid(POLKIT_UNIX_USER(id)));
        if (!p->identity || uid == getuid()) {
            if (p->identity) g_object_unref(p->identity);
            p->identity = static_cast<PolkitIdentity *>(g_object_ref(id));
            p->user = displayName(uid);
            if (uid == getuid()) break;
        }
    }
    if (!p->identity) {
        g_task_return_new_error(task, POLKIT_ERROR, POLKIT_ERROR_FAILED, "No user to ask for a password");
        g_object_unref(task);
        delete p;
        return;
    }
    if (cancellable) {
        p->cancellable = static_cast<GCancellable *>(g_object_ref(cancellable));
        p->cancelId = g_cancellable_connect(cancellable, G_CALLBACK(onCancelled), this, nullptr);
    }
    m_queue.append(p);
    if (m_queue.size() == 1) {
        if (!m_preparedPassword.isEmpty() && m_preparedAction == p->action) {
            p->prepared = true;
            startSession(QString::fromUtf8(m_preparedPassword));
        } else {
            emit requestChanged();
        }
    }
}

QVariantMap AdminAgent::request() const
{
    if (m_queue.isEmpty() || m_queue.first()->prepared) return {};
    const Pending *p = m_queue.first();
    QString program = p->details.value("program").toString();
    if (program.isEmpty()) program = p->details.value("command_line").toString().section(' ', 0, 0);
    return {{"message", p->message}, {"action", p->action}, {"user", p->user}, {"program", program}};
}

void AdminAgent::startSession(const QString &password)
{
    if (m_queue.isEmpty() || m_session) return;
    Pending *p = m_queue.first();
    m_password = password.toUtf8();
    m_sessionError.clear();
    m_session = polkit_agent_session_new(p->identity, p->cookie.toUtf8().constData());
    g_signal_connect(m_session, "request", G_CALLBACK(onSessionRequest), this);
    g_signal_connect(m_session, "completed", G_CALLBACK(onSessionCompleted), this);
    g_signal_connect(m_session, "show-error", G_CALLBACK(onSessionError), this);
    emit checkingChanged();
    polkit_agent_session_initiate(m_session);
}

void AdminAgent::onSessionRequest(PolkitAgentSession *session, const char *, int, void *self)
{
    auto *a = static_cast<AdminAgent *>(self);
    polkit_agent_session_response(session, a->m_password.constData());
    a->m_password.fill('\0');
    a->m_password.clear();
}

void AdminAgent::onSessionError(PolkitAgentSession *, const char *text, void *self)
{
    static_cast<AdminAgent *>(self)->m_sessionError = QString::fromUtf8(text);
}

void AdminAgent::onSessionCompleted(PolkitAgentSession *session, int gained, void *self)
{
    auto *a = static_cast<AdminAgent *>(self);
    // The session is let go of after its own signal has returned
    g_signal_handlers_disconnect_by_data(session, self);
    QMetaObject::invokeMethod(a, [session] { g_object_unref(session); }, Qt::QueuedConnection);
    a->m_session = nullptr;
    emit a->checkingChanged();
    if (a->m_queue.isEmpty()) return;
    Pending *p = a->m_queue.first();
    if (gained) {
        const bool prepared = p->prepared;
        a->finish(true, false);
        if (prepared) emit a->preparedAccepted();
        return;
    }
    a->setError(tr("That password isn’t right. Try again."));
    if (p->prepared) {
        a->m_preparedPassword.fill('\0');
        a->m_preparedPassword.clear();
        emit a->preparedFailed(a->m_error);
    }
}

void AdminAgent::onCancelled(GCancellable *cancellable, void *self)
{
    // polkit gave up on the request (the program asking went away). This can
    // run inside g_cancellable_connect(), so the work waits for the event loop.
    auto *a = static_cast<AdminAgent *>(self);
    QMetaObject::invokeMethod(a, [a, cancellable] {
        for (int i = 0; i < a->m_queue.size(); ++i) {
            if (a->m_queue.at(i)->cancellable != cancellable) continue;
            if (i == 0) {
                if (a->m_session) polkit_agent_session_cancel(a->m_session);
                a->finish(false, true);
            } else {
                Pending *p = a->m_queue.takeAt(i);
                g_task_return_new_error(p->task, POLKIT_ERROR, POLKIT_ERROR_CANCELLED, "Cancelled");
                g_object_unref(p->task);
                g_cancellable_disconnect(p->cancellable, p->cancelId);
                g_object_unref(p->cancellable);
                g_object_unref(p->identity);
                delete p;
            }
            return;
        }
    }, Qt::QueuedConnection);
}

void AdminAgent::respond(const QString &password)
{
    if (m_queue.isEmpty() || m_session) return;
    setError({});
    startSession(password);
}

void AdminAgent::cancel()
{
    if (m_queue.isEmpty()) return;
    if (m_session) {
        g_signal_handlers_disconnect_by_data(m_session, this);
        polkit_agent_session_cancel(m_session);
        g_object_unref(m_session);
        m_session = nullptr;
        emit checkingChanged();
    }
    finish(false, true);
}

void AdminAgent::finish(bool ok, bool cancelled)
{
    if (m_queue.isEmpty()) return;
    Pending *p = m_queue.takeFirst();
    if (ok) g_task_return_boolean(p->task, TRUE);
    else g_task_return_new_error(p->task, POLKIT_ERROR, cancelled ? POLKIT_ERROR_CANCELLED : POLKIT_ERROR_FAILED,
                                 "Authentication dialog was dismissed by the user");
    g_object_unref(p->task);
    if (p->cancellable) {
        g_cancellable_disconnect(p->cancellable, p->cancelId);
        g_object_unref(p->cancellable);
    }
    g_object_unref(p->identity);
    if (p->prepared) unprepare();
    delete p;
    setError({});
    emit requestChanged();
    // The next one waiting
    if (!m_queue.isEmpty()) {
        Pending *next = m_queue.first();
        if (!m_preparedPassword.isEmpty() && m_preparedAction == next->action) {
            next->prepared = true;
            startSession(QString::fromUtf8(m_preparedPassword));
        }
    }
}

void AdminAgent::prepare(const QString &actionId, const QString &password)
{
    m_preparedAction = actionId;
    m_preparedPassword = password.toUtf8();
}

void AdminAgent::unprepare()
{
    m_preparedAction.clear();
    m_preparedPassword.fill('\0');
    m_preparedPassword.clear();
}

bool AdminAgent::retryPrepared(const QString &password)
{
    if (m_queue.isEmpty() || !m_queue.first()->prepared || m_session) return false;
    setError({});
    startSession(password);
    return true;
}

void AdminAgent::setError(const QString &e)
{
    if (m_error == e) return;
    m_error = e;
    emit errorChanged();
}
