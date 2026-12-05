#include "bmessage.h"

#include <QRegularExpression>
#include <QStringDecoder>

namespace phone
{
namespace
{
struct Line
{
    QString name;          // upper case, without parameters (TEL, FN, BEGIN …)
    QStringList params;    // upper case: CHARSET=UTF-8, ENCODING=QUOTED-PRINTABLE, TYPE=CELL
    QString value;
};

// Unfolded lines: a line starting with a space or tab goes on the one before
// (vCard 3.0); a quoted-printable value ending in "=" goes on too (2.1)
QStringList unfold(const QString &text)
{
    QStringList out;
    const QStringList raw = text.split(QRegularExpression(QStringLiteral("\r\n|\n|\r")));
    for (const QString &l : raw) {
        if (!out.isEmpty() && (l.startsWith(u' ') || l.startsWith(u'\t'))) { out.last().append(l.mid(1)); continue; }
        if (!out.isEmpty() && out.last().endsWith(u'=') && out.last().contains(QLatin1String("QUOTED-PRINTABLE"), Qt::CaseInsensitive)) {
            out.last().chop(1);
            out.last().append(l);
            continue;
        }
        out.append(l);
    }
    return out;
}

QByteArray decodeQp(const QByteArray &in)
{
    QByteArray out;
    for (qsizetype i = 0; i < in.size(); ++i) {
        if (in[i] == '=' && i + 2 < in.size()) {
            bool ok = false;
            const int v = in.mid(i + 1, 2).toInt(&ok, 16);
            if (ok) { out.append(char(v)); i += 2; continue; }
        }
        out.append(in[i]);
    }
    return out;
}

Line split(const QString &l)
{
    Line out;
    const qsizetype colon = l.indexOf(u':');
    if (colon < 0) { out.name = l.trimmed().toUpper(); return out; }
    QStringList head = l.left(colon).split(u';');
    QString name = head.takeFirst().trimmed().toUpper();
    // "item1.TEL" (Apple's grouping)
    if (const qsizetype dot = name.lastIndexOf(u'.'); dot >= 0) name = name.mid(dot + 1);
    out.name = name;
    for (const QString &p : std::as_const(head)) out.params.append(p.trimmed().toUpper());
    QString value = l.mid(colon + 1);
    const bool qp = out.params.contains(QStringLiteral("ENCODING=QUOTED-PRINTABLE")) || out.params.contains(QStringLiteral("QUOTED-PRINTABLE"));
    if (qp) {
        QString charset = QStringLiteral("UTF-8");
        for (const QString &p : std::as_const(out.params))
            if (p.startsWith(QLatin1String("CHARSET="))) charset = p.mid(8);
        const QByteArray bytes = decodeQp(value.toLatin1());
        QStringDecoder dec(charset.toLatin1().constData());
        value = dec.isValid() ? dec.decode(bytes) : QString::fromUtf8(bytes);
    }
    out.value = value;
    return out;
}

QString unescape(QString v)
{
    v.replace(QLatin1String("\\n"), QLatin1String("\n")).replace(QLatin1String("\\N"), QLatin1String("\n"));
    v.replace(QLatin1String("\\,"), QLatin1String(",")).replace(QLatin1String("\\;"), QLatin1String(";")).replace(QLatin1String("\\\\"), QLatin1String("\\"));
    return v;
}

QString clean(QString s, int max)
{
    for (QChar &c : s)
        if (c.unicode() < 0x20 && c != u'\n') c = u' ';
    return s.trimmed().left(max);
}

// Lines from one BEGIN:VCARD to its END:VCARD into a person
void takeCard(const QList<Line> &lines, VCardPerson *p)
{
    QString n;
    for (const Line &l : lines) {
        if (l.name == QLatin1String("FN") && p->name.isEmpty()) p->name = clean(unescape(l.value), 120);
        else if (l.name == QLatin1String("N")) n = l.value;
        else if (l.name == QLatin1String("TEL") && p->numbers.size() < 16) {
            const QString t = clean(l.value, 40);
            if (!t.isEmpty()) p->numbers.append(t);
        } else if (l.name == QLatin1String("EMAIL") && p->emails.size() < 16) {
            const QString e = clean(l.value, 120);
            if (!e.isEmpty()) p->emails.append(e);
        }
    }
    if (p->name.isEmpty() && !n.isEmpty()) {
        // N: family;given;additional;prefix;suffix
        const QStringList parts = n.split(u';');
        QStringList shown;
        for (int i : {3, 1, 2, 0, 4})
            if (i < parts.size() && !parts.at(i).trimmed().isEmpty()) shown.append(unescape(parts.at(i).trimmed()));
        p->name = clean(shown.join(u' '), 120);
    }
}
}

QList<VCardPerson> parseVCards(const QString &text)
{
    QList<VCardPerson> out;
    QList<Line> card;
    bool in = false;
    for (const QString &raw : unfold(text)) {
        const Line l = split(raw);
        if (l.name == QLatin1String("BEGIN") && l.value.trimmed().compare(QLatin1String("VCARD"), Qt::CaseInsensitive) == 0) { in = true; card.clear(); continue; }
        if (l.name == QLatin1String("END") && l.value.trimmed().compare(QLatin1String("VCARD"), Qt::CaseInsensitive) == 0) {
            if (in) {
                VCardPerson p;
                takeCard(card, &p);
                out.append(p);
                if (out.size() >= 20000) break;
            }
            in = false;
            continue;
        }
        if (in && card.size() < 400) card.append(l);
    }
    return out;
}

bool parseBMessage(const QByteArray &bytes, BMessage *out)
{
    if (bytes.size() > 1024 * 1024) return false;
    const QString text = QString::fromUtf8(bytes);
    const QStringList lines = text.split(QRegularExpression(QStringLiteral("\r\n|\n|\r")));
    // Where we are: the outer message, a vCard (before the envelope: who sent
    // it; inside one: who it went to), the body
    int envDepth = 0;
    bool inCard = false, inMsg = false, sawBmsg = false;
    QList<Line> card;
    QStringList body;
    for (const QString &raw : lines) {
        if (inMsg) {
            if (raw == QLatin1String("END:MSG")) { inMsg = false; continue; }
            if (body.size() < 20000) body.append(raw);
            continue;
        }
        const Line l = split(raw);
        const QString what = l.value.trimmed().toUpper();
        if (l.name == QLatin1String("BEGIN")) {
            if (what == QLatin1String("BMSG")) sawBmsg = true;
            else if (what == QLatin1String("BENV")) ++envDepth;
            else if (what == QLatin1String("VCARD")) { inCard = true; card.clear(); }
            else if (what == QLatin1String("MSG")) { inMsg = true; if (!body.isEmpty()) body.append(QString()); }
            continue;
        }
        if (l.name == QLatin1String("END")) {
            if (what == QLatin1String("VCARD") && inCard) {
                VCardPerson p;
                takeCard(card, &p);
                if (envDepth == 0) out->from = p;
                else if (out->to.size() < 50) out->to.append(p);
                inCard = false;
            } else if (what == QLatin1String("BENV")) {
                envDepth = qMax(0, envDepth - 1);
            }
            continue;
        }
        if (inCard) { if (card.size() < 100) card.append(l); continue; }
        if (l.name == QLatin1String("TYPE") && envDepth == 0) out->type = l.value.trimmed().toUpper().left(16);
        else if (l.name == QLatin1String("FOLDER")) out->folder = l.value.trimmed().left(80);
        else if (l.name == QLatin1String("STATUS")) out->read = l.value.trimmed().compare(QLatin1String("READ"), Qt::CaseInsensitive) == 0;
    }
    out->body = clean(body.join(u'\n'), 20000);
    return sawBmsg && !out->body.isEmpty();
}

QByteArray makeBMessage(const QString &number, const QString &name, const QString &text)
{
    auto field = [](QString s) { s.remove(u'\r').replace(u'\n', u' '); return s.toUtf8(); };
    // The body, with a line that would end it early written so it doesn't
    QString t = text;
    t.replace(QLatin1String("\r\n"), QLatin1String("\n")).replace(u'\r', u'\n');
    QStringList lines = t.split(u'\n');
    for (QString &l : lines)
        if (l.startsWith(QLatin1String("END:MSG")) || l.startsWith(QLatin1String("BEGIN:MSG"))) l.prepend(u' ');
    const QByteArray msg = "BEGIN:MSG\r\n" + lines.join(QLatin1String("\r\n")).toUtf8() + "\r\nEND:MSG\r\n";
    QByteArray b;
    b += "BEGIN:BMSG\r\nVERSION:1.0\r\nSTATUS:READ\r\nTYPE:SMS_GSM\r\nFOLDER:telecom/msg/outbox\r\n";
    b += "BEGIN:VCARD\r\nVERSION:2.1\r\nN:\r\nTEL:\r\nEND:VCARD\r\n";
    b += "BEGIN:BENV\r\nBEGIN:VCARD\r\nVERSION:2.1\r\n";
    b += "N:" + field(name) + "\r\n";
    b += "TEL:" + field(number) + "\r\n";
    b += "END:VCARD\r\nBEGIN:BBODY\r\nCHARSET:UTF-8\r\n";
    b += "LENGTH:" + QByteArray::number(msg.size()) + "\r\n";
    b += msg;
    b += "END:BBODY\r\nEND:BENV\r\nEND:BMSG\r\n";
    return b;
}

QString numberKey(const QString &number)
{
    QString out;
    for (const QChar c : number) {
        if (c.isDigit()) out.append(c);
        else if (c == u'+' && out.isEmpty()) out.append(c);
    }
    if (out == QLatin1String("+")) return {};
    // Compare on the last 9 digits: "+44 7700 900123" and "07700 900123" are one person
    QString digits = out;
    digits.remove(u'+');
    return digits.size() > 9 ? digits.right(9) : out;
}
}
