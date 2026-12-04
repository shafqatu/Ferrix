#include "icon.h"

#include "net.h"

#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>

#include <algorithm>

namespace ferrix::sites
{
namespace
{
struct Candidate
{
    QUrl url;
    int size = 0;   // the size it claims (0: unknown)
};

QString attr(const QString &tag, const QString &name)
{
    const QRegularExpression re(QStringLiteral("\\b%1\\s*=\\s*(\"([^\"]*)\"|'([^']*)'|([^\\s>]+))").arg(name), QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(tag);
    if (!m.hasMatch()) return {};
    for (int i : {2, 3, 4})
        if (!m.captured(i).isNull()) return m.captured(i).trimmed();
    return {};
}

int largestSize(const QString &sizes)
{
    int best = 0;
    if (sizes.compare(QLatin1String("any"), Qt::CaseInsensitive) == 0) return 512;   // scalable
    for (const QString &s : sizes.split(QLatin1Char(' '), Qt::SkipEmptyParts)) best = qMax(best, s.section(QLatin1Char('x'), 0, 0, QString::SectionCaseInsensitiveSeps).toInt());
    return best;
}
}

bool fetchIcon(const QUrl &page, const QString &savePath, QString *error)
{
    QList<Candidate> found;
    const Fetched html = fetch(page, 2 * 1024 * 1024, 20000);
    if (!html.error.isEmpty()) {
        if (error) *error = html.error;
        return false;
    }
    const QUrl base = html.finalUrl;
    const QString text = QString::fromUtf8(html.body.left(1024 * 1024));
    static const QRegularExpression linkTag(QStringLiteral("<link\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption);
    for (auto it = linkTag.globalMatch(text); it.hasNext();) {
        const QString tag = it.next().captured(0);
        const QString rel = attr(tag, QStringLiteral("rel")).toLower();
        const QString href = attr(tag, QStringLiteral("href"));
        if (href.isEmpty()) continue;
        const QUrl url = base.resolved(QUrl(href));
        if (url.scheme() != QLatin1String("https")) continue;
        const QStringList rels = rel.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (rels.contains(QLatin1String("manifest"))) {
            // A web app's manifest lists its icons with their sizes
            const Fetched m = fetch(url, 512 * 1024, 15000);
            const QJsonArray icons = QJsonDocument::fromJson(m.body).object().value(QLatin1String("icons")).toArray();
            for (const QJsonValue &v : icons) {
                const QJsonObject o = v.toObject();
                const QString purpose = o.value(QLatin1String("purpose")).toString(QStringLiteral("any"));
                if (!purpose.contains(QLatin1String("any"))) continue;   // only "maskable": padded for phones
                const QUrl src = m.finalUrl.resolved(QUrl(o.value(QLatin1String("src")).toString()));
                if (src.scheme() == QLatin1String("https")) found << Candidate{src, largestSize(o.value(QLatin1String("sizes")).toString())};
            }
        } else if (rels.contains(QLatin1String("apple-touch-icon")) || rels.contains(QLatin1String("apple-touch-icon-precomposed"))) {
            const int s = largestSize(attr(tag, QStringLiteral("sizes")));
            found << Candidate{url, s ? s : 180};
        } else if (rels.contains(QLatin1String("icon"))) {
            found << Candidate{url, largestSize(attr(tag, QStringLiteral("sizes")))};
        }
    }
    found << Candidate{base.resolved(QUrl(QStringLiteral("/apple-touch-icon.png"))), 180};
    // Closest to 256 first, larger before smaller
    std::stable_sort(found.begin(), found.end(), [](const Candidate &a, const Candidate &b) {
        auto score = [](int s) { return s >= 256 ? 10000 - s : s; };
        return score(a.size) > score(b.size);
    });
    QStringList tried;
    for (const Candidate &c : found) {
        if (tried.contains(c.url.toString()) || tried.size() >= 6) continue;
        tried << c.url.toString();
        const Fetched img = fetch(c.url, 2 * 1024 * 1024, 15000);
        if (!img.error.isEmpty()) continue;
        QImage image;
        if (!image.loadFromData(img.body)) continue;
        if (qMin(image.width(), image.height()) < 64) continue;   // too small to look right in the dock
        if (qMax(image.width(), image.height()) > 256) image = image.scaled(256, 256, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        QSaveFile out(savePath);
        if (!out.open(QIODevice::WriteOnly) || !image.save(&out, "PNG") || !out.commit()) continue;
        return true;
    }
    if (error) *error = QStringLiteral("The site offers no icon of 64 pixels or more");
    return false;
}
}
