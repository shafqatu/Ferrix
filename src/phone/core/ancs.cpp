#include "ancs.h"

#include <QDateTime>

#include <iterator>
#include <utility>

namespace phone::ancs
{
namespace
{
// The attributes asked for, in this order, and the most we take of each
struct Want { quint8 id; quint16 max; };
constexpr Want kWant[] = {{0, 0}, {1, 64}, {2, 64}, {3, 512}, {5, 0}, {6, 0}, {7, 0}};
constexpr int kMaxBuffer = 64 * 1024;

quint32 le32(const char *p)
{
    const auto *u = reinterpret_cast<const unsigned char *>(p);
    return quint32(u[0]) | (quint32(u[1]) << 8) | (quint32(u[2]) << 16) | (quint32(u[3]) << 24);
}
void putLe32(QByteArray &b, quint32 v) { b.append(char(v)).append(char(v >> 8)).append(char(v >> 16)).append(char(v >> 24)); }
void putLe16(QByteArray &b, quint16 v) { b.append(char(v)).append(char(v >> 8)); }

QString utf8(const QByteArray &b)
{
    QString s = QString::fromUtf8(b);
    // No control characters from the phone (but line breaks in a message)
    for (QChar &c : s)
        if (c.unicode() < 0x20 && c != u'\n') c = u' ';
    return s;
}
}

bool parseSource(const QByteArray &bytes, SourceEvent *out)
{
    if (bytes.size() != 8) return false;
    out->event = quint8(bytes[0]);
    out->flags = quint8(bytes[1]);
    out->category = quint8(bytes[2]);
    out->count = quint8(bytes[3]);
    out->uid = le32(bytes.constData() + 4);
    return out->event <= Removed;
}

QString categoryName(quint8 c)
{
    static const char *const names[] = {"other", "call", "missed-call", "voicemail", "social", "schedule", "email",
                                        "news", "health", "finance", "location", "entertainment"};
    return QString::fromLatin1(c < std::size(names) ? names[c] : "other");
}

QByteArray getNotificationAttributes(quint32 uid)
{
    QByteArray b;
    b.append(char(0));
    putLe32(b, uid);
    for (const Want &w : kWant) {
        b.append(char(w.id));
        if (w.max) putLe16(b, w.max);
    }
    return b;
}

QByteArray getAppAttributes(const QString &appId)
{
    QByteArray b;
    b.append(char(1));
    b.append(appId.toUtf8().left(255));
    b.append(char(0));
    b.append(char(0));   // DisplayName
    return b;
}

QByteArray performAction(quint32 uid, bool positive)
{
    QByteArray b;
    b.append(char(2));
    putLe32(b, uid);
    b.append(char(positive ? 0 : 1));
    return b;
}

void Reassembler::add(const QByteArray &piece)
{
    m_buf.append(piece);
    if (m_buf.size() > kMaxBuffer) { m_buf.clear(); return; }
    for (;;) {
        const int used = parseOne();
        if (used > 0) { m_buf.remove(0, used); continue; }
        if (used < 0) m_buf.clear();   // not an answer we asked for: start again with the next piece
        break;
    }
}

int Reassembler::parseOne()
{
    if (m_buf.isEmpty()) return 0;
    const char *p = m_buf.constData();
    const int n = int(m_buf.size());
    const quint8 command = quint8(p[0]);
    if (command == 0) {
        if (n < 5) return 0;
        Attributes a;
        a.uid = le32(p + 1);
        int at = 5;
        for (const Want &w : kWant) {
            if (n < at + 3) return 0;
            const quint8 id = quint8(p[at]);
            const quint16 len = quint16(quint8(p[at + 1]) | (quint8(p[at + 2]) << 8));
            if (id != w.id || (w.max && len > w.max) || len > 4096) return -1;
            if (n < at + 3 + len) return 0;
            const QString v = utf8(QByteArray(p + at + 3, len));
            switch (id) {
            case 0: a.appId = v; break;
            case 1: a.title = v; break;
            case 2: a.subtitle = v; break;
            case 3: a.message = v; break;
            case 5: a.date = v; break;
            case 6: a.positive = v; break;
            case 7: a.negative = v; break;
            }
            at += 3 + len;
        }
        m_notes.append(a);
        return at;
    }
    if (command == 1) {
        const int nul = m_buf.indexOf('\0', 1);
        if (nul < 0) return n > 256 ? -1 : 0;
        const QString app = utf8(m_buf.mid(1, nul - 1));
        int at = nul + 1;
        if (n < at + 3) return 0;
        if (quint8(p[at]) != 0) return -1;
        const quint16 len = quint16(quint8(p[at + 1]) | (quint8(p[at + 2]) << 8));
        if (len > 1024) return -1;
        if (n < at + 3 + len) return 0;
        m_apps.append({app, utf8(QByteArray(p + at + 3, len))});
        return at + 3 + len;
    }
    return -1;
}

QList<Attributes> Reassembler::takeNotifications() { return std::exchange(m_notes, {}); }
QList<QPair<QString, QString>> Reassembler::takeApps() { return std::exchange(m_apps, {}); }

qint64 parseDate(const QString &s)
{
    const QDateTime t = QDateTime::fromString(s, QStringLiteral("yyyyMMdd'T'HHmmss"));
    return t.isValid() ? t.toSecsSinceEpoch() : 0;
}
}
