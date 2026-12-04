#include "lyrics.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringDecoder>

namespace Audio
{
Lyrics::Lyrics(QObject *parent) : QObject(parent) {}

QVariantList Lyrics::lines() const
{
    QVariantList out;
    for (const Line &l : m_lines) out << QVariantMap{{"time", l.time}, {"text", l.text}};
    return out;
}

QString Lyrics::text() const
{
    QStringList t;
    for (const Line &l : m_lines) t << l.text;
    return t.join(u'\n');
}

QString Lyrics::lrcFor(const QString &songPath)
{
    const QFileInfo fi(songPath);
    const QString base = fi.completeBaseName();
    // song.lrc, or song.LRC
    for (const char *suffix : {".lrc", ".LRC", ".Lrc"}) {
        const QString lrc = fi.absolutePath() + u'/' + base + QLatin1String(suffix);
        if (QFileInfo(lrc).isFile()) return lrc;
    }
    return {};
}

QList<Lyrics::Line> Lyrics::parseLrc(const QString &text)
{
    static const QRegularExpression stamp(QStringLiteral("\\[(\\d{1,3}):(\\d{1,2}(?:[.:]\\d{1,3})?)\\]"));
    static const QRegularExpression tag(QStringLiteral("^\\s*\\[([A-Za-z#]+):(.*)\\]\\s*$"));
    static const QRegularExpression wordStamp(QStringLiteral("<\\d{1,3}:\\d{1,2}(?:[.:]\\d{1,3})?>"));
    QList<Line> out;
    double offset = 0;
    for (const QString &raw : text.split(u'\n')) {
        const QString line = raw.trimmed();
        if (line.isEmpty()) continue;
        if (const auto t = tag.match(line); t.hasMatch() && !stamp.match(line).hasMatch()) {
            // [offset:+500]: the words come 0.5 s sooner
            if (t.captured(1).compare(QLatin1String("offset"), Qt::CaseInsensitive) == 0) offset = t.captured(2).trimmed().toDouble() / 1000.0;
            continue;
        }
        // The times at the start of the line, then its words
        QList<double> times;
        int at = 0;
        for (;;) {
            const auto m = stamp.match(line, at, QRegularExpression::NormalMatch, QRegularExpression::AnchorAtOffsetMatchOption);
            if (!m.hasMatch()) break;
            QString secs = m.captured(2);
            secs.replace(u':', u'.');
            times << m.captured(1).toInt() * 60 + secs.toDouble();
            at = int(m.capturedEnd());
            while (at < line.size() && line.at(at).isSpace()) ++at;
        }
        if (times.isEmpty()) continue;
        QString words = line.mid(at);
        words.remove(wordStamp);
        words = words.simplified();
        for (double t : times) out << Line{t, words};
    }
    for (Line &l : out) l.time = std::max(0.0, l.time - offset);
    std::stable_sort(out.begin(), out.end(), [](const Line &a, const Line &b) { return a.time < b.time; });
    return out;
}

int Lyrics::lineAt(const QList<Line> &lines, double seconds)
{
    // The last line whose time has come
    int lo = 0, hi = int(lines.size()) - 1, found = -1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (lines[mid].time <= seconds + 1e-6) {
            found = mid;
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return found;
}

void Lyrics::load(const QString &songPath, const QString &embedded)
{
    m_lines.clear();
    m_source.clear();
    m_file.clear();
    m_synced = false;
    const QString lrc = songPath.isEmpty() ? QString() : lrcFor(songPath);
    QFile f(lrc);
    if (!lrc.isEmpty() && f.size() < (1 << 20) && f.open(QIODevice::ReadOnly)) {
        QByteArray bytes = f.readAll();
        if (bytes.startsWith("\xEF\xBB\xBF")) bytes.remove(0, 3);
        QStringDecoder utf8(QStringDecoder::Utf8);
        QString text = utf8.decode(bytes);
        if (utf8.hasError()) text = QString::fromLatin1(bytes);
        m_lines = parseLrc(text);
        if (!m_lines.isEmpty()) {
            m_source = QStringLiteral("file");
            m_file = QFileInfo(lrc).fileName();
            m_synced = true;
        }
    }
    if (m_lines.isEmpty() && !embedded.trimmed().isEmpty()) {
        // Words in the tags may carry times too (some taggers write LRC there)
        const QList<Line> timed = parseLrc(embedded);
        if (timed.size() >= 2) {
            m_lines = timed;
            m_synced = true;
        } else {
            for (const QString &l : embedded.split(u'\n')) m_lines << Line{-1, l.trimmed()};
            while (!m_lines.isEmpty() && m_lines.last().text.isEmpty()) m_lines.removeLast();
        }
        m_source = QStringLiteral("tags");
    }
    m_current = -1;
    emit changed();
    emit currentChanged();
}

void Lyrics::setDemo(const QList<Line> &lines, const QString &file, int current)
{
    m_lines = lines;
    m_source = QStringLiteral("file");
    m_file = file;
    m_synced = true;
    m_current = current;
    emit changed();
    emit currentChanged();
}

void Lyrics::setPosition(double seconds)
{
    if (!m_synced) return;
    const int now = lineAt(m_lines, seconds);
    if (now == m_current) return;
    m_current = now;
    emit currentChanged();
}
}
