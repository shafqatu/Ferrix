#pragma once
// Small blocking fetches for ferrix-site (a command-line program; the event
// loop runs while it waits). Only https, bounded sizes, a Firefox-like name.
#include <QByteArray>
#include <QString>
#include <QUrl>

#include <functional>

namespace ferrix::sites
{
struct Fetched
{
    QByteArray body;
    QUrl finalUrl;      // after redirects
    QString contentType;
    QString error;      // empty when it worked
};

/** GET an https address; stops at maxBytes; progress(done, total) while it reads. */
Fetched fetch(const QUrl &url, qint64 maxBytes, int timeoutMs, const std::function<void(qint64, qint64)> &progress = {});
}
