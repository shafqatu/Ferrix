#pragma once
// Files' "Older versions" of one file, for QML: the shelf (oldest first, the
// file as it is now last), what's different in the one that's picked, and
// putting it back. The details pane uses the same with `peek` on: only the
// last three, each with a few words ("34 words gone since").
#include "oldfile.h"

#include <QAbstractListModel>
#include <QJsonObject>
#include <QPointer>
#include <QProcess>
#include <QQmlEngine>
#include <QTimer>

/** The paragraphs of a page, or the rows of a table. */
class PageModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("From OlderVersions")

  public:
    using QAbstractListModel::QAbstractListModel;
    enum Role { Kind = Qt::UserRole + 1, Level, Html, Changed, Cells };
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void setBlocks(const QList<versions::Shown> &blocks);
    void setRows(const QList<QList<versions::Cell>> &rows);

  private:
    QList<versions::Shown> m_blocks;
    QList<QList<versions::Cell>> m_rows;
};

class OlderVersions : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(bool peek MEMBER m_peek NOTIFY pathChanged)
    /** The list is here (it may be empty). */
    Q_PROPERTY(bool ready READ ready NOTIFY listChanged)
    /** Looking in the backup on the drive for older ones still. */
    Q_PROPERTY(bool searching READ searching NOTIFY listChanged)
    /** [{key, stamp, full, day, clock, when, backup, now}], the file itself last. */
    Q_PROPERTY(QVariantList entries READ entries NOTIFY listChanged)
    Q_PROPERTY(int count READ count NOTIFY listChanged)      // older ones, without the file itself
    Q_PROPERTY(QString why READ why NOTIFY listChanged)      // none are kept: "off", "cloud", "big"… ("" when they are)
    Q_PROPERTY(QString problem READ problem NOTIFY listChanged)   // the service doesn't answer
    Q_PROPERTY(int index READ index WRITE setIndex NOTIFY indexChanged)
    /** What the last three are like, by their key (peek). */
    Q_PROPERTY(QVariantMap briefs READ briefs NOTIFY briefsChanged)
    /**
     * The one that's picked, beside now: {kind: text | sheet | picture | pdf | other | "", same, summary, code,
     * thenPath, nowPath, thenPages, nowPages, firstThen, firstNow, sheets: [{name, changed, widths}]}
     */
    Q_PROPERTY(QVariantMap view READ view NOTIFY viewChanged)
    Q_PROPERTY(bool comparing READ comparing NOTIFY viewChanged)
    Q_PROPERTY(PageModel *thenPage READ thenPage CONSTANT)
    Q_PROPERTY(PageModel *nowPage READ nowPage CONSTANT)
    Q_PROPERTY(int sheet READ sheet WRITE setSheet NOTIFY viewChanged)
    /** Putting one back: "", "working", "done". */
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    /** When it's done: what the file is like now ("on Thursday 10 December at 14:05"). */
    Q_PROPERTY(QString putWhen READ putWhen NOTIFY stateChanged)
    Q_PROPERTY(QString message READ message NOTIFY stateChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY stateChanged)

  public:
    explicit OlderVersions(QObject *parent = nullptr);
    ~OlderVersions() override;

    QString path() const { return m_path; }
    void setPath(const QString &path);
    bool ready() const { return m_ready; }
    bool searching() const { return m_searching; }
    QVariantList entries() const { return m_entries; }
    int count() const { return int(m_sources.size()) - 1 < 0 ? 0 : int(m_sources.size()) - 1; }
    QString why() const { return m_why; }
    QString problem() const { return m_problem; }
    int index() const { return m_index; }
    void setIndex(int index);
    QVariantMap briefs() const { return m_briefs; }
    QVariantMap view() const { return m_view; }
    bool comparing() const { return m_busy; }
    PageModel *thenPage() { return &m_then; }
    PageModel *nowPage() { return &m_now; }
    int sheet() const { return m_sheet; }
    void setSheet(int sheet);
    QString state() const { return m_state; }
    QString putWhen() const { return m_putWhen; }
    QString message() const { return m_message; }
    bool canUndo() const { return m_undo != 0; }

    /** Pick by its key (the details pane's rows). */
    Q_INVOKABLE void pick(const QString &key);
    Q_INVOKABLE void putBack();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void good();          // it's fine: back to comparing
    Q_INVOKABLE void saveCopy();
    Q_INVOKABLE void openCopy();
    Q_INVOKABLE void forgetAll();
    Q_INVOKABLE QString pageSource(const QVariantMap &entry) const;

  signals:
    void pathChanged();
    void listChanged();
    void indexChanged();
    void briefsChanged();
    void viewChanged();
    void stateChanged();

  private:
    struct One
    {
        oldfile::Source source;
        qint64 size = 0;
    };
    void reload();
    void listed(const QJsonObject &o, const QString &why);
    void rebuild(const QString &keep);
    void searchBackup();
    void foundInBackup(const QByteArray &json);
    void compareNow();
    void show(const oldfile::Change &c);
    void brief();
    void say(const QString &state, const QString &message);
    QString when(qint64 stamp) const;
    QString sentence(qint64 stamp) const;
    static QString dated(qint64 stamp);
    QString lookFolder() const;

    QString m_path;
    bool m_peek = false, m_ready = false, m_searching = false, m_busy = false, m_again = false;
    QList<One> m_kept, m_backup, m_sources;   // the service's, the backup's, and all of them with the file itself
    QVariantList m_entries;
    QString m_why, m_problem;
    int m_index = 0;
    QVariantMap m_briefs, m_view;
    PageModel m_then, m_now;
    QList<versions::SheetChange> m_sheets;
    int m_sheet = 0;
    QString m_state, m_putWhen, m_message;
    qint64 m_undo = 0, m_undoStamp = 0;       // the version with what was there a moment ago
    QString m_undoKey;                        // and the one that was put back
    quint64 m_turn = 0;                       // another file, another comparison: answers to the old one are dropped
    QPointer<QProcess> m_find;
    QTimer m_soon;
};
