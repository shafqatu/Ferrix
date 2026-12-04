#include "appchooser.h"
#include "appinfo.h"
#include "dbustypes.h"
#include "requests.h"

#include <QFileInfo>
#include <QQuickWindow>
#include <QUrl>

namespace portal
{
AppChooserPortal::AppChooserPortal(AppsContext *ctx, QObject *parent) : QObject(parent), m_ctx(ctx) {}

QVariantList AppChooserPortal::describe(const QStringList &ids)
{
    QVariantList out;
    for (QString id : ids) {
        if (id.endsWith(QLatin1String(".desktop"))) id.chop(8);
        if (id.isEmpty()) continue;
        const DesktopEntry e = DesktopEntries::byId(id);
        out << QVariantMap{{QStringLiteral("id"), id},
                           {QStringLiteral("name"), e.valid() && !e.name.isEmpty() ? e.name : appName(id)},
                           {QStringLiteral("icon"), e.valid() ? e.icon : QString()}};
    }
    return out;
}

QQuickWindow *AppChooserPortal::show(const QVariantMap &properties)
{
    return makeWindow(m_ctx, QStringLiteral("AppChooserWindow"), properties);
}

void AppChooserPortal::choose(const QDBusMessage &call, const QString &handle, const QString &appId, const QStringList &choices,
                              const QVariantMap &options)
{
    if (!acceptCall(m_ctx->portal, call)) return;
    auto *request = new Request(m_ctx->portal.bus, handle, call, this);
    if (!m_ctx->canShow) {
        request->reply(Failed);
        return;
    }
    DesktopEntries::reload();   // an app may have come since
    // What is being opened: a file's name, else the link's address
    QString what = options.value(QStringLiteral("filename")).toString();
    const QString uri = options.value(QStringLiteral("uri")).toString();
    if (what.isEmpty() && !uri.isEmpty()) {
        const QUrl u(uri);
        what = u.isLocalFile() ? QFileInfo(u.toLocalFile()).fileName() : u.toDisplayString(QUrl::RemoveUserInfo);
    }
    const AppInfo asking = identifyApp(appId, handle, m_ctx->portal.bus);
    auto *answer = new WindowAnswer(request);
    const QVariantMap props{
        {QStringLiteral("apps"), describe(choices)},
        {QStringLiteral("lastChoice"), options.value(QStringLiteral("last_choice")).toString()},
        {QStringLiteral("what"), what},
        {QStringLiteral("contentType"), options.value(QStringLiteral("content_type")).toString()},
        {QStringLiteral("askingName"), asking.name.isEmpty() ? appName(appId) : asking.name},
        {QStringLiteral("answer"), QVariant::fromValue<QObject *>(answer)},
    };
    QPointer<QQuickWindow> window = show(props);
    if (!window) {
        request->reply(Failed);
        return;
    }
    m_open.insert(handle, window);
    QPointer<Request> req(request);
    connect(answer, &WindowAnswer::given, this, [this, req, window, handle](const QVariant &value) {
        m_open.remove(handle);
        if (window) {
            window->hide();
            window->deleteLater();
        }
        if (!req || req->answered()) return;
        const QString choice = value.toMap().value(QStringLiteral("choice")).toString();
        if (choice.isEmpty()) {
            req->reply(Cancelled);
            return;
        }
        req->reply(Success, {{QStringLiteral("choice"), choice}});
    });
    connect(request, &Request::closed, this, [this, window, handle] {
        m_open.remove(handle);
        if (window) {
            window->hide();
            window->deleteLater();
        }
    });
}

void AppChooserPortal::updateChoices(const QDBusMessage &call, const QString &handle, const QStringList &choices)
{
    if (!acceptCall(m_ctx->portal, call)) return;
    DesktopEntries::reload();
    if (QQuickWindow *w = m_open.value(handle)) w->setProperty("apps", describe(choices));
}
}
