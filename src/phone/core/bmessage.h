#pragma once
// An iPhone's texts over Bluetooth MAP come as bMessages (the MAP
// specification's text format): obexd saves each one to a file in the
// phone link's folder and the sealed engine reads it here. Sending builds
// one for obexd to push to the phone's outbox. vCards (who sent it; the
// names an Android phone shares) are read with the same few rules.
#include <QList>
#include <QString>
#include <QStringList>

namespace phone
{
struct VCardPerson
{
    QString name;          // FN, else N put in order
    QStringList numbers;   // TEL, as written
    QStringList emails;
};

/** Every vCard in @text (one or many). Folded lines, CHARSET and QUOTED-PRINTABLE handled. */
QList<VCardPerson> parseVCards(const QString &text);

struct BMessage
{
    QString type;      // SMS_GSM, SMS_CDMA, MMS, EMAIL, IM
    QString folder;    // telecom/msg/inbox …
    bool read = false;
    VCardPerson from;
    QList<VCardPerson> to;
    QString body;
};

/** False when it isn't a bMessage (or has no body). Only text: nothing else is taken. */
bool parseBMessage(const QByteArray &bytes, BMessage *out);
/** A text to @number (and the name shown for it) for the phone's outbox. */
QByteArray makeBMessage(const QString &number, const QString &name, const QString &text);

/** A phone number reduced for matching: digits and a leading +; "" for none. */
QString numberKey(const QString &number);
}
