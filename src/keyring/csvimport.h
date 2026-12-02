#pragma once
// Reading password exports from other browsers and managers (CSV). The
// layout is recognised from the header row:
//   Chrome/Edge/Brave   name,url,username,password[,note]
//   Firefox             "url","username","password","httpRealm","formActionOrigin","guid",
//                       "timeCreated","timeLastUsed","timePasswordChanged"
//   Safari/macOS        Title,URL,Username,Password,Notes,OTPAuth
//   Bitwarden           folder,favorite,type,name,notes,fields,reprompt,login_uri,
//                       login_username,login_password,login_totp
// The rows stay in memory only for the import; callers wipe them.
#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

namespace keyring::csv
{
struct Row
{
    QString kind;            // login, note, code
    QString title;
    QStringList sites;       // hosts
    QString username, password, notes, otp;
    qint64 created = 0, lastUsed = 0;   // Unix seconds, 0 when unknown
    void wipe();
};

struct Result
{
    QString layout;          // chrome, firefox, safari, bitwarden, or "" when not recognised
    QList<Row> rows;
    int rejected = 0;        // rows with nothing to keep
};

/** Fields of each record (RFC 4180: quotes, "" inside quotes, line breaks in quotes). */
QList<QStringList> parseCsv(const QString &text);
Result read(const QByteArray &file);
}
