#pragma once
// The pictures in the folder of the one being shown: the film strip, the grid
// (G), next and previous. Sorted by the date taken (read from the details in
// the background; files without one by their date), by name, by size or by
// kind. Follows the folder: pictures added, renamed or deleted elsewhere
// appear and go. Files' colour tags (user.xdg.tags) are shown as dots.
#include <QAbstractListModel>
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QQmlEngine>
#include <QTimer>

namespace Pictures
{
class FolderModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QString folder READ folder NOTIFY folderChanged)
    Q_PROPERTY(QString folderName READ folderName NOTIFY folderChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QString sortBy READ sortBy WRITE setSortBy NOTIFY sortChanged)   // taken name modified size kind
    Q_PROPERTY(bool descending READ descending WRITE setDescending NOTIFY sortChanged)
    Q_PROPERTY(int videos READ videos NOTIFY countChanged)                       // short clips beside the pictures

  public:
    enum Role { PathRole = Qt::UserRole + 1, NameRole, BadgeRole, KindRole, TagRole, TakenRole, BytesRole, SuffixRole };
    explicit FolderModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Show this folder; the list is ready when it returns (dates follow)
    void setFolder(const QString &folder);
    // Or these, from anywhere, in this order (an album, pictures found by what's in them)
    void setList(const QString &title, const QStringList &paths);
    QString folder() const { return m_folder; }
    QString folderName() const;
    int count() const { return int(m_items.size()); }
    int videos() const { return m_videos; }
    QString sortBy() const { return m_sortBy; }
    void setSortBy(const QString &s);
    bool descending() const { return m_desc; }
    void setDescending(bool d);

    Q_INVOKABLE int indexOf(const QString &path) const;
    Q_INVOKABLE QString pathAt(int i) const;
    Q_INVOKABLE QString nameAt(int i) const;
    QStringList paths() const;
    // After a rename, trash or save done here: no need to wait for the folder watcher
    void renamed(const QString &from, const QString &to);
    void removed(const QString &path);
    void added(const QString &path);

  signals:
    void folderChanged();
    void countChanged();
    void sortChanged();
    // The list was sorted again or changed: the app finds its picture again
    void reordered();

  private:
    struct Item {
        QString path, name, suffix, badge, kind, tag;
        QDateTime taken;          // the details' date, or the file's date until read
        bool takenRead = false;
        qint64 bytes = 0;
        QDateTime modified;
    };
    Item itemFor(const QString &path) const;
    void scan();
    void sort();
    void readDates();
    QString m_folder, m_title;   // (m_title: a list of pictures, with no folder)
    QString m_sortBefore;        // what a folder was sorted by, before the list
    QList<Item> m_items;
    int m_videos = 0;
    QString m_sortBy = "taken";
    bool m_desc = false;
    QFileSystemWatcher m_watcher;
    QTimer m_rescan;
    QFutureWatcher<QList<QPair<QString, QDateTime>>> m_dates;
    quint64 m_generation = 0;
};
}
