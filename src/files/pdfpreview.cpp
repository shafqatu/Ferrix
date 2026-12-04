#include "pdfpreview.h"

#include "client.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QSet>

#include <optional>

using pdfrender::Reader;

namespace
{
struct State
{
    QMutex lock;
    pdfrender::Client *reader = nullptr;   // never deleted: it ends with Files (its socket closes)
    // The document the reader has now (it keeps the last one), so Quick
    // Look's pages don't send the whole file again each time
    QString key;
    int generation = -1;
    QSet<QString> spoiled;   // files that stopped a reader: not tried again
};

State &state()
{
    static State s;
    return s;
}

// A file as the reader knows it: changed contents are a new key
QString keyOf(const QFileInfo &fi)
{
    return fi.absoluteFilePath() + u'|' + QString::number(fi.size()) + u'|' + QString::number(fi.lastModified().toMSecsSinceEpoch());
}

// One "preview" request: { status, pages, image? }, checked
std::optional<QCborMap> ask(const QString &path, int page, int size, bool toWidth, const std::atomic_bool *cancel)
{
    const QFileInfo fi(path);
    if (!fi.isFile() || fi.size() <= 0 || fi.size() > pdfpreview::kMaxBytes) return std::nullopt;
    const QString key = keyOf(fi);
    State &s = state();
    QMutexLocker l(&s.lock);
    if (s.spoiled.contains(key)) return std::nullopt;
    if (!s.reader) s.reader = new pdfrender::Client;
    if (!s.reader->ensure(fi.size())) return std::nullopt;
    QCborMap args{{QLatin1String("key"), key}, {QLatin1String("page"), page}, {QLatin1String("size"), size},
                  {QLatin1String("fit"), toWidth ? QLatin1String("width") : QLatin1String("box")}};
    // A picture's bytes at most, and a little for the rest
    const qint64 maxReply = qMin<qint64>(qint64(size) * (toWidth ? pdfrender::kMaxSide : size), pdfrender::kMaxPixels) * 4 + 65536;
    for (int attempt = 0; attempt < 2; ++attempt) {
        const bool known = s.key == key && s.generation == s.reader->generation();
        if (!known) {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly)) return std::nullopt;
            args.insert(QLatin1String("pdf"), f.readAll());
        }
        const pdfrender::Reply r = s.reader->call(QStringLiteral("preview"), args, pdfrender::kOpenTimeout, maxReply, cancel);
        if (r.died && r.error == QLatin1String("gone")) {
            // It had died before this file was sent (killed, out of memory): not this file's doing
            s.key.clear();
            if (!s.reader->ensure(fi.size())) return std::nullopt;
            args.remove(QLatin1String("pdf"));
            continue;
        }
        if (r.died) {
            // This file stopped it (or ran out its time): no preview for it this session
            s.spoiled.insert(key);
            s.key.clear();
            return std::nullopt;
        }
        if (!r.ok) {
            if (r.error == QLatin1String("need-bytes") && known) {
                s.key.clear();
                continue;
            }
            return std::nullopt;
        }
        s.key = key;
        s.generation = s.reader->generation();
        Reader answer(r.result);
        const QString status = answer.text("status", 16);
        answer.integer("pages", 0, 10'000'000);
        if (!answer.ok() || (status != QLatin1String("ok") && status != QLatin1String("password") && status != QLatin1String("error"))) {
            s.reader->kill(QStringLiteral("preview: an answer that doesn't add up"));
            s.spoiled.insert(key);
            return std::nullopt;
        }
        if (status == QLatin1String("error")) s.key.clear();   // it keeps no document it couldn't read
        return answer.map();
    }
    return std::nullopt;
}
}

namespace pdfpreview
{
Info info(const QString &path)
{
    Info out;
    const std::optional<QCborMap> m = ask(path, -1, 16, false, nullptr);
    if (!m) return out;
    const QString status = m->value(QLatin1String("status")).toString();
    out.ok = status == QLatin1String("ok");
    out.locked = status == QLatin1String("password");
    out.pages = out.ok ? int(m->value(QLatin1String("pages")).toInteger()) : 0;
    return out;
}

QImage page(const QString &path, int page, int size, bool toWidth, const std::atomic_bool *cancel)
{
    size = qBound(16, size, 4096);
    const std::optional<QCborMap> m = ask(path, page, size, toWidth, cancel);
    if (!m || !m->contains(QLatin1String("image"))) return {};
    // Fitted in the box, or the width; a long page may be tall
    const QImage image = pdfrender::imageFrom(m->value(QLatin1String("image")), size, toWidth ? pdfrender::kMaxSide : size, false);
    if (image.isNull()) {
        State &s = state();
        QMutexLocker l(&s.lock);
        if (s.reader) s.reader->kill(QStringLiteral("preview: a picture that isn't one"));
        s.spoiled.insert(keyOf(QFileInfo(path)));
    }
    return image;
}
}
