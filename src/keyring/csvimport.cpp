#include "csvimport.h"

#include "domains.h"
#include "secure.h"

#include <QHash>
#include <QRegularExpression>
#include <QUrl>

namespace keyring::csv
{
void Row::wipe()
{
    keyring::wipe(password);
    keyring::wipe(notes);
    keyring::wipe(otp);
    keyring::wipe(username);
}

QList<QStringList> parseCsv(const QString &text)
{
    QList<QStringList> records;
    QStringList fields;
    QString field;
    bool quoted = false, any = false;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (quoted) {
            if (c == '"') {
                if (i + 1 < text.size() && text.at(i + 1) == '"') { field += '"'; ++i; }
                else quoted = false;
            } else {
                field += c;
            }
            continue;
        }
        if (c == '"') { quoted = true; any = true; }
        else if (c == ',') { fields.append(field); field.clear(); any = true; }
        else if (c == '\r') continue;
        else if (c == '\n') {
            if (any || !field.isEmpty()) { fields.append(field); records.append(fields); }
            fields.clear(); field.clear(); any = false;
        } else { field += c; any = true; }
    }
    if (any || !field.isEmpty()) { fields.append(field); records.append(fields); }
    return records;
}

namespace
{
QStringList hostsOf(const QString &urls)
{
    // Bitwarden puts several URIs in one field, separated by commas or line breaks.
    QStringList out;
    for (const QString &u : urls.split(QRegularExpression("[,\\n]"), Qt::SkipEmptyParts)) {
        const QString host = domains::normalizeHost(u);
        if (!host.isEmpty() && !out.contains(host)) out.append(host);
    }
    return out;
}

qint64 msToSeconds(const QString &ms)
{
    bool ok = false;
    const qint64 v = ms.toLongLong(&ok);
    return ok && v > 0 ? v / 1000 : 0;
}

QString kindOf(const Row &r)
{
    if (!r.password.isEmpty() || !r.username.isEmpty()) return "login";
    if (!r.otp.isEmpty()) return "code";
    if (!r.notes.isEmpty()) return "note";
    return {};
}
}

Result read(const QByteArray &file)
{
    Result result;
    QString text = QString::fromUtf8(file);
    if (text.startsWith(QChar(0xFEFF))) text.remove(0, 1);
    QList<QStringList> records = parseCsv(text);
    wipe(text);
    if (records.isEmpty()) return result;

    QHash<QString, int> col;
    const QStringList header = records.takeFirst();
    for (int i = 0; i < header.size(); ++i) col.insert(header.at(i).trimmed().toLower(), i);
    auto has = [&](std::initializer_list<const char *> names) {
        for (const char *n : names)
            if (!col.contains(QString::fromLatin1(n))) return false;
        return true;
    };
    if (has({"login_uri", "login_username", "login_password"})) result.layout = "bitwarden";
    else if (has({"title", "url", "username", "password", "otpauth"})) result.layout = "safari";
    else if (has({"url", "username", "password", "httprealm"})) result.layout = "firefox";
    else if (has({"name", "url", "username", "password"})) result.layout = "chrome";
    else if (has({"title", "url", "username", "password"})) result.layout = "safari";   // older Safari, no codes
    if (result.layout.isEmpty()) {
        for (QStringList &r : records)
            for (QString &f : r) wipe(f);
        return result;
    }

    auto get = [&](const QStringList &r, const char *name) {
        const int i = col.value(QString::fromLatin1(name), -1);
        return i >= 0 && i < r.size() ? r.at(i) : QString();
    };
    for (QStringList &r : records) {
        Row row;
        if (result.layout == "chrome") {
            row.title = get(r, "name");
            row.sites = hostsOf(get(r, "url"));
            row.username = get(r, "username");
            row.password = get(r, "password");
            row.notes = col.contains("note") ? get(r, "note") : get(r, "notes");
        } else if (result.layout == "firefox") {
            row.sites = hostsOf(get(r, "url"));
            row.username = get(r, "username");
            row.password = get(r, "password");
            row.created = msToSeconds(get(r, "timecreated"));
            row.lastUsed = msToSeconds(get(r, "timelastused"));
            // Firefox keeps no title: the site stands in for one.
            row.title = row.sites.value(0);
        } else if (result.layout == "safari") {
            row.title = get(r, "title");
            row.sites = hostsOf(get(r, "url"));
            row.username = get(r, "username");
            row.password = get(r, "password");
            row.notes = get(r, "notes");
            row.otp = get(r, "otpauth");
        } else {   // bitwarden
            const QString type = get(r, "type").toLower();
            if (type != "login" && type != "note") { ++result.rejected; continue; }
            row.title = get(r, "name");
            row.notes = get(r, "notes");
            if (type == "login") {
                row.sites = hostsOf(get(r, "login_uri"));
                row.username = get(r, "login_username");
                row.password = get(r, "login_password");
                row.otp = get(r, "login_totp");
            }
        }
        for (QString &f : r) wipe(f);
        if (row.title.isEmpty()) row.title = row.sites.value(0);
        row.kind = kindOf(row);
        if (row.kind.isEmpty()) { ++result.rejected; continue; }
        result.rows.append(row);
    }
    return result;
}
}
