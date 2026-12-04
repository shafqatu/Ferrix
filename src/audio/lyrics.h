#pragma once
// A song's words: a .lrc file beside it with the same name (lines with
// [mm:ss.xx] times, several times on a line, an [offset:], word times
// <mm:ss.xx> left out), else the words in the file's tags (USLT, LYRICS) as
// plain text. With times, the line being sung follows the position.
#include <QList>
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

namespace Audio
{
class Lyrics : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Lyrics)
    QML_UNCREATABLE("Use AudioApp.lyrics")
    Q_PROPERTY(QString source READ source NOTIFY changed)        // "file" (.lrc beside the song), "tags", "" (none)
    Q_PROPERTY(bool synced READ synced NOTIFY changed)
    Q_PROPERTY(QVariantList lines READ lines NOTIFY changed)     // [{time, text}] with times; [{time: -1, text}] without
    Q_PROPERTY(QString text READ text NOTIFY changed)            // the words as plain text
    Q_PROPERTY(int current READ current NOTIFY currentChanged)   // the line now (-1 before the first)
    Q_PROPERTY(QString file READ file NOTIFY changed)            // the .lrc's name ("Slow Rivers.lrc"), "" from the tags

  public:
    struct Line
    {
        double time = -1;
        QString text;
    };
    explicit Lyrics(QObject *parent = nullptr);

    QString source() const { return m_source; }
    bool synced() const { return m_synced; }
    QVariantList lines() const;
    QString text() const;
    int current() const { return m_current; }
    QString file() const { return m_file; }
    /** --screenshot: the words as the design shows them */
    void setDemo(const QList<Line> &lines, const QString &file, int current);

    /** The song's words: its .lrc, else `embedded` (from its tags) */
    void load(const QString &songPath, const QString &embedded);
    void setPosition(double seconds);

    /** [mm:ss.xx] lines, sorted by time, the [offset:] applied */
    static QList<Line> parseLrc(const QString &text);
    /** The line sung at `seconds` (-1 before the first) */
    static int lineAt(const QList<Line> &lines, double seconds);
    /** The .lrc beside a song ("" when there's none) */
    static QString lrcFor(const QString &songPath);

  signals:
    void changed();
    void currentChanged();

  private:
    QList<Line> m_lines;
    QString m_source, m_file;
    bool m_synced = false;
    int m_current = -1;
};
}
