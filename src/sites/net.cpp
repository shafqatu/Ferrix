#include "net.h"

#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

namespace ferrix::sites
{
Fetched fetch(const QUrl &url, qint64 maxBytes, int timeoutMs, const std::function<void(qint64, qint64)> &progress)
{
    Fetched out;
    if (url.scheme() != QLatin1String("https")) {
        out.error = QStringLiteral("not https: ") + url.toString();
        return out;
    }
    static QNetworkAccessManager nam;
    QNetworkRequest req(url);
    // The name Firefox ESR on Linux gives, so sites answer as they do for the app itself
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Mozilla/5.0 (X11; Linux x86_64; rv:153.0) Gecko/20100101 Firefox/153.0"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setMaximumRedirectsAllowed(8);
    req.setTransferTimeout(timeoutMs);
    QNetworkReply *reply = nam.get(req);
    QEventLoop loop;
    bool tooBig = false;
    QObject::connect(reply, &QNetworkReply::downloadProgress, reply, [&](qint64 done, qint64 total) {
        if (done > maxBytes || total > maxBytes) {
            tooBig = true;
            reply->abort();
            return;
        }
        if (progress) progress(done, total);
    });
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QTimer::singleShot(timeoutMs + 1000, &loop, [reply] { reply->abort(); });
    loop.exec();
    out.finalUrl = reply->url();
    out.contentType = reply->header(QNetworkRequest::ContentTypeHeader).toString();
    if (tooBig) out.error = QStringLiteral("larger than expected");
    else if (reply->error() != QNetworkReply::NoError) out.error = reply->errorString();
    else if (out.finalUrl.scheme() != QLatin1String("https")) out.error = QStringLiteral("sent to a plain http address");
    else out.body = reply->readAll();
    reply->deleteLater();
    return out;
}
}
