#pragma once
// Mail as MIME: reading headers and bodies (with vmime), making HTML safe
// to show, and writing messages (by hand, so the bytes that get signed are
// exactly the bytes that get sent).
#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>

#include <functional>

namespace vmime { class header; }

namespace mail::mime
{
struct Address
{
    QString name, email;
    QString display() const { return name.isEmpty() ? email : name; }
    QString full() const;                       // Dana Lee <dana@example.com>
    bool operator==(const Address &o) const { return email.compare(o.email, Qt::CaseInsensitive) == 0; }
};

struct ContentType
{
    QString type;                               // lower case, "multipart/signed"
    QHash<QString, QString> params;             // names lower case
};

struct Envelope
{
    QString subject;
    Address from;
    QList<Address> to, cc, replyTo;
    QDateTime date;
    QString messageId, inReplyTo, references;
    ContentType contentType;
};

struct Part
{
    QString name, type, contentId;
    QByteArray data;
};

struct Body
{
    QString plain, html;
    QList<Part> attachments;
    QList<Part> related;                        // inline images (by Content-ID)
};

struct Protection
{
    QString kind;                               // "", rpmsg (Purview / IRM), ome (message encryption)
    QString link;
    bool linkIsMicrosoft = false;
};

struct Html
{
    QString html;
    int blocked = 0;                            // remote images left out
};

// ---- reading ----
QByteArray headerBlock(const QByteArray &entity);
QString rawHeader(const QByteArray &entity, const QByteArray &name);   // unfolded, not decoded
ContentType parseContentType(const QString &value);
ContentType contentTypeOf(const QByteArray &entity);
Envelope envelopeOf(const QByteArray &message);
Envelope envelopeOf(const vmime::header &header);
Body parseBody(const QByteArray &entity);
Protection protectionOf(const Body &body);
QString snippetOf(const Body &body, int length = 160);
QString htmlToPlain(const QString &html);

/** Make mail HTML safe: no scripts, forms, frames or remote content (unless allowed). */
Html sanitizeHtml(const QString &html, bool allowRemote, const std::function<QString(const QString &cid)> &inlineUrl);
/** Plain text as rich text for the reader: links, quoted lines in a quieter colour. */
QString plainToHtml(const QString &text, const QString &quoteColour);

// ---- writing ----
struct Outgoing
{
    Address from;
    QList<Address> to, cc, bcc;
    QString subject, text;
    QList<Part> attachments;
    QString inReplyTo, references;
    // An invitation's answer (iMIP): a text/calendar part beside the text, with its METHOD
    QByteArray calendar;
    QString calendarMethod;
};
QByteArray toCrlf(const QByteArray &text);
QByteArray newBoundary();
QString newMessageId(const QString &fromEmail);
QByteArray base64Lines(const QByteArray &data);
QByteArray quotedPrintable(const QByteArray &utf8);
QByteArray encodeHeaderText(const QString &text, int used);
QByteArray encodeAddress(const Address &a);
QByteArray encodeAddressList(const QList<Address> &list, int used);
QByteArray rfc5322Date(const QDateTime &when);
/** The content (text and attachments) as one MIME entity: its own headers, a blank line, the body. */
QByteArray buildContent(const Outgoing &o);
/** The message's own header lines (Date, From, To, Subject…), without Content-* lines. */
QByteArray buildHeaders(const Outgoing &o, const QString &messageId, const QDateTime &date);

QList<Address> parseAddresses(const QString &text);
bool plausibleEmail(const QString &email);
QString replySubject(const QString &subject);
QString forwardSubject(const QString &subject);
QString quoted(const QString &plain, const Envelope &original);
QString forwardedHeader(const Envelope &original);
}
