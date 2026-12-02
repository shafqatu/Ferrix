#include "accounts.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

namespace mail
{
namespace
{
QJsonObject serverJson(const Server &s) { return {{"host", s.host}, {"port", s.port}, {"security", s.security}}; }
Server serverFrom(const QJsonObject &o)
{
    Server s;
    s.host = o.value("host").toString().trimmed();
    s.port = o.value("port").toInt();
    s.security = o.value("security").toString("tls");
    return s;
}

// Providers people use that don't follow imap.<domain> / smtp.<domain>
struct Known { const char *domain, *imap; int imapPort; const char *smtp; int smtpPort; const char *smtpSec; };
const Known kKnown[] = {
    {"icloud.com", "imap.mail.me.com", 993, "smtp.mail.me.com", 587, "starttls"},
    {"me.com", "imap.mail.me.com", 993, "smtp.mail.me.com", 587, "starttls"},
    {"mac.com", "imap.mail.me.com", 993, "smtp.mail.me.com", 587, "starttls"},
    {"yahoo.com", "imap.mail.yahoo.com", 993, "smtp.mail.yahoo.com", 465, "tls"},
    {"fastmail.com", "imap.fastmail.com", 993, "smtp.fastmail.com", 465, "tls"},
    {"posteo.de", "posteo.de", 993, "posteo.de", 465, "tls"},
    {"mailbox.org", "imap.mailbox.org", 993, "smtp.mailbox.org", 465, "tls"},
    {"gmx.com", "imap.gmx.com", 993, "mail.gmx.com", 465, "tls"},
    {"gmx.net", "imap.gmx.net", 993, "mail.gmx.net", 465, "tls"},
    {"web.de", "imap.web.de", 993, "smtp.web.de", 587, "starttls"},
    {"zoho.com", "imap.zoho.com", 993, "smtp.zoho.com", 465, "tls"},
    {"aol.com", "imap.aol.com", 993, "smtp.aol.com", 465, "tls"},
};
}

QString Account::label() const
{
    if (provider == "google") return QStringLiteral("Gmail");
    if (provider == "microsoft") return QStringLiteral("Outlook");
    if (provider == "demo") return QObject::tr("Demo");
    const QString domain = email.mid(email.indexOf('@') + 1);
    return domain.isEmpty() ? email : domain;
}

QJsonObject Account::toJson() const
{
    return {{"id", id}, {"provider", provider}, {"name", name}, {"email", email}, {"username", username},
            {"auth", auth}, {"imap", serverJson(imap)}, {"smtp", serverJson(smtp)}, {"saveSent", saveSent}};
}

Account Account::fromJson(const QJsonObject &o)
{
    Account a;
    a.id = o.value("id").toString();
    a.provider = o.value("provider").toString("other");
    a.name = o.value("name").toString();
    a.email = o.value("email").toString().trimmed();
    a.username = o.value("username").toString(a.email);
    a.auth = o.value("auth").toString("password");
    a.imap = serverFrom(o.value("imap").toObject());
    a.smtp = serverFrom(o.value("smtp").toObject());
    a.saveSent = o.value("saveSent").toBool(a.provider != "google");
    return a;
}

QString accountsFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/ferrix/mail.json";
}

QList<Account> loadAccounts()
{
    QFile f(accountsFile());
    QList<Account> out;
    if (!f.open(QIODevice::ReadOnly)) return out;
    const QJsonObject root = QJsonDocument::fromJson(f.read(1024 * 1024)).object();
    for (const QJsonValue &v : root.value("accounts").toArray()) {
        const Account a = Account::fromJson(v.toObject());
        if (!a.id.isEmpty() && !a.email.isEmpty() && a.provider != "demo") out << a;
    }
    return out;
}

bool saveAccounts(const QList<Account> &accounts)
{
    QJsonArray list;
    for (const Account &a : accounts)
        if (a.provider != "demo") list << a.toJson();
    QDir().mkpath(QFileInfo(accountsFile()).path());
    QSaveFile f(accountsFile());
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(QJsonDocument(QJsonObject{{"version", 1}, {"accounts", list}}).toJson());
    return f.commit();
}

QString newAccountId()
{
    return QString::number(QRandomGenerator::system()->generate64(), 36).left(10);
}

Account preset(const QString &provider, const QString &email)
{
    Account a;
    a.provider = provider;
    a.email = email.trimmed();
    a.username = a.email;
    const QString domain = a.email.mid(a.email.lastIndexOf('@') + 1).toLower();
    if (provider == "google") {
        a.imap = {"imap.gmail.com", 993, "tls"};
        a.smtp = {"smtp.gmail.com", 465, "tls"};
        a.saveSent = false;   // Gmail files sent mail by itself
        a.auth = oauthClient("google").configured() ? "oauth2" : "password";
        return a;
    }
    if (provider == "microsoft") {
        a.imap = {"outlook.office365.com", 993, "tls"};
        a.smtp = {"smtp.office365.com", 587, "starttls"};
        a.auth = "oauth2";
        return a;
    }
    for (const Known &k : kKnown) {
        if (domain == QLatin1String(k.domain)) {
            a.imap = {k.imap, k.imapPort, "tls"};
            a.smtp = {k.smtp, k.smtpPort, k.smtpSec};
            return a;
        }
    }
    a.imap = {domain.isEmpty() ? QString() : "imap." + domain, 993, "tls"};
    a.smtp = {domain.isEmpty() ? QString() : "smtp." + domain, 465, "tls"};
    return a;
}

OAuthClient oauthClient(const QString &provider)
{
    OAuthClient c;
    c.provider = provider;
    const QString file = qEnvironmentVariable("FERRIX_MAIL_OAUTH_CONF", "/etc/ferrix/mail-oauth.conf");
    QSettings s(file, QSettings::IniFormat);
    s.beginGroup(provider);
    c.clientId = s.value("client_id").toString().trimmed();
    c.clientSecret = s.value("client_secret").toString().trimmed();   // Google desktop clients have one; it isn't secret
    c.tenant = s.value("tenant", "common").toString().trimmed();
    s.endGroup();
    if (provider == "google") {
        c.authUrl = "https://accounts.google.com/o/oauth2/v2/auth";
        c.tokenUrl = "https://oauth2.googleapis.com/token";
        c.scope = "https://mail.google.com/";
    } else if (provider == "microsoft") {
        if (c.tenant.isEmpty()) c.tenant = "common";
        c.authUrl = "https://login.microsoftonline.com/" + c.tenant + "/oauth2/v2.0/authorize";
        c.tokenUrl = "https://login.microsoftonline.com/" + c.tenant + "/oauth2/v2.0/token";
        c.scope = "offline_access https://outlook.office.com/IMAP.AccessAsUser.All https://outlook.office.com/SMTP.Send";
    }
    return c;
}
}
