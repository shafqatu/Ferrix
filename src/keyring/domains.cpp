#include "domains.h"

#include <QFile>
#include <QMutex>
#include <QSet>
#include <QUrl>

namespace keyring::domains
{
namespace
{
QString s_listPath;
QMutex s_mutex;

// Used when the publicsuffix package isn't installed: the multi-part
// suffixes people meet most, and hosting domains where every subdomain
// belongs to someone else.
const char *const kBuiltIn[] = {
    "co.uk", "org.uk", "me.uk", "ltd.uk", "plc.uk", "net.uk", "ac.uk", "gov.uk", "sch.uk", "nhs.uk", "police.uk",
    "com.au", "net.au", "org.au", "edu.au", "gov.au", "asn.au", "id.au", "co.nz", "net.nz", "org.nz", "govt.nz",
    "ac.nz", "co.jp", "ne.jp", "or.jp", "ac.jp", "go.jp", "gr.jp", "com.br", "net.br", "org.br", "gov.br", "com.cn",
    "net.cn", "org.cn", "gov.cn", "edu.cn", "com.hk", "com.tw", "com.sg", "com.my", "co.in", "net.in", "org.in",
    "gov.in", "ac.in", "co.za", "org.za", "gov.za", "com.mx", "gob.mx", "com.ar", "com.tr", "gov.tr", "co.kr",
    "or.kr", "com.ua", "co.il", "org.il", "ac.il", "com.pl", "com.es", "co.id", "or.id", "com.ph", "com.vn",
    "com.pk", "com.ng", "com.eg", "com.sa", "co.th", "github.io", "gitlab.io", "herokuapp.com", "appspot.com",
    "blogspot.com", "netlify.app", "vercel.app", "pages.dev", "workers.dev", "azurewebsites.net",
    "cloudfront.net", "s3.amazonaws.com", "firebaseapp.com", "web.app"};

struct Rules
{
    QSet<QString> rules;   // "co.uk", "*.ck", "!www.ck", ACE form
    bool loaded = false;
};
Rules s_rules;

const Rules &rules()
{
    Rules &r = s_rules;
    QMutexLocker lock(&s_mutex);
    if (r.loaded) return r;
    r.loaded = true;
    QFile f(s_listPath.isEmpty() ? QStringLiteral("/usr/share/publicsuffix/public_suffix_list.dat") : s_listPath);
    if (f.open(QIODevice::ReadOnly)) {
        while (!f.atEnd()) {
            QString line = QString::fromUtf8(f.readLine(1024)).trimmed();
            if (line.isEmpty() || line.startsWith("//")) continue;
            line = line.section(QLatin1Char(' '), 0, 0).toLower();
            QString prefix;
            if (line.startsWith('!')) { prefix = "!"; line.remove(0, 1); }
            QStringList labels = line.split('.');
            for (QString &l : labels)
                if (l != "*") l = QString::fromLatin1(QUrl::toAce(l));
            r.rules.insert(prefix + labels.join('.'));
        }
    }
    if (r.rules.isEmpty())
        for (const char *s : kBuiltIn) r.rules.insert(QString::fromLatin1(s));
    return r;
}

bool isIpAddress(const QString &host)
{
    if (host.contains(':')) return true;   // IPv6 (QUrl drops the brackets)
    const QStringList parts = host.split('.');
    if (parts.size() != 4) return false;
    for (const QString &p : parts) {
        bool ok = false;
        const int n = p.toInt(&ok);
        if (!ok || n < 0 || n > 255) return false;
    }
    return true;
}
}

void setSuffixListPath(const QString &path)
{
    QMutexLocker lock(&s_mutex);
    s_listPath = path;
    s_rules = Rules();   // read again on next use
}

QString normalizeHost(const QString &urlOrHost)
{
    QString text = urlOrHost.trimmed();
    if (text.isEmpty()) return {};
    if (!text.contains(QLatin1String("://"))) text.prepend(QLatin1String("https://"));
    const QUrl url(text);
    if (!url.isValid()) return {};
    QString host = QString::fromLatin1(QUrl::toAce(url.host())).toLower();
    while (host.endsWith('.')) host.chop(1);
    if (host.isEmpty() || host.contains(' ')) return {};
    if (host.startsWith(QLatin1String("www.")) && host.count('.') >= 2) host.remove(0, 4);
    return host;
}

QString registrableDomain(const QString &host)
{
    if (host.isEmpty() || isIpAddress(host) || !host.contains('.')) return host;
    const QStringList labels = host.split('.');
    const Rules &r = rules();
    const int n = int(labels.size());
    int suffixLabels = 1;   // the default rule "*"
    for (int i = 0; i < n; ++i) {
        const QString candidate = labels.mid(i).join('.');
        if (r.rules.contains("!" + candidate)) { suffixLabels = n - i - 1; break; }
        const bool wildcard = i + 1 < n && r.rules.contains("*." + labels.mid(i + 1).join('.'));
        if (r.rules.contains(candidate) || wildcard) { suffixLabels = n - i; break; }
    }
    if (suffixLabels >= n) return host;   // the host is itself a public suffix
    return labels.mid(n - suffixLabels - 1).join('.');
}

Match match(const QString &savedHost, const QString &pageHost)
{
    const QString saved = normalizeHost(savedHost), page = normalizeHost(pageHost);
    if (saved.isEmpty() || page.isEmpty()) return Match::None;
    if (saved == page) return Match::Exact;
    // Addresses and bare names (localhost) match only themselves.
    if (isIpAddress(saved) || isIpAddress(page) || !saved.contains('.') || !page.contains('.')) return Match::None;
    const QString a = registrableDomain(saved), b = registrableDomain(page);
    // A saved host that is itself a public suffix ("co.uk") is its own
    // registrable domain, so it can't equal another host's.
    if (a != b || a.isEmpty()) return Match::None;
    if (page.endsWith('.' + saved)) return Match::Subdomain;
    return Match::Related;
}
}
