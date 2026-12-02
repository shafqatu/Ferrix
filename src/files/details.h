#pragma once
// What the details pane says about one file or folder: its kind, size,
// dates, where it is and what opens it; a picture's size in pixels and a
// PDF's pages; and for a folder, what's inside it and how much space that
// takes (worked out in the background, given up on very large trees).
#include <QFutureWatcher>
#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>
#include <atomic>
#include <memory>

class ItemDetails : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QVariantMap info READ info NOTIFY infoChanged)
    Q_PROPERTY(bool measuring READ measuring NOTIFY measuredChanged)
    // A folder's contents ("3,402 files in 51 folders"), and their size ("1.2 GB", "More than 40 GB")
    Q_PROPERTY(QString contentsText READ contentsText NOTIFY measuredChanged)
    Q_PROPERTY(QString contentsSize READ contentsSize NOTIFY measuredChanged)
    // A picture's size ("4032 × 3024") or a PDF's pages ("12 pages"), read in the background too
    Q_PROPERTY(QString extraText READ extraText NOTIFY measuredChanged)

  public:
    struct Measured
    {
        qint64 bytes = 0;
        int files = 0, folders = 0;
        bool complete = true;
        QString extra;
    };

    explicit ItemDetails(QObject *parent = nullptr);
    ~ItemDetails() override;

    QString path() const { return m_path; }
    void setPath(const QString &path);
    QVariantMap info() const { return m_info; }
    bool measuring() const { return m_measuring; }
    QString contentsText() const { return m_contentsText; }
    QString contentsSize() const { return m_contentsSize; }
    QString extraText() const { return m_extraText; }

    /** Look again (after a rename, or a file changed). */
    Q_INVOKABLE void reload();

    /** "Today, 14:21", "2 December 2026, 09:14". */
    static QString longWhen(const class QDateTime &when);

  signals:
    void pathChanged();
    void infoChanged();
    void measuredChanged();

  private:
    void cancel();
    QString m_path;
    QVariantMap m_info;
    bool m_measuring = false;
    QString m_contentsText, m_contentsSize, m_extraText;
    int m_generation = 0;
    std::shared_ptr<std::atomic_bool> m_cancel;
};
