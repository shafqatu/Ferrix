#pragma once
// The icons on the desktop: Home and the Trash, then what's in ~/Desktop.
// Lists and watches the folder; opening goes through ShellController.
#include <QAbstractListModel>
#include <QFileSystemWatcher>
#include <QQmlEngine>
#include <QTimer>

class DesktopModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QString folder READ folder CONSTANT)

  public:
    enum Roles { NameRole = Qt::UserRole + 1, PathRole, KindRole, SpecialRole };
    struct Entry
    {
        QString name, path, kind, special;   // special: "home", "trash" or ""
        bool operator==(const Entry &o) const { return name == o.name && path == o.path && kind == o.kind && special == o.special; }
    };

    explicit DesktopModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return m_entries.size(); }
    QString folder() const;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE int indexOfPath(const QString &path) const;
    /** Open an icon: a folder in Files, a file in its app. Returns why not, or "". */
    Q_INVOKABLE QString open(const QString &path) const;
    Q_INVOKABLE QString moveToTrash(const QStringList &paths);
    /** Make "New Folder" (or "New Folder 2"...) on the desktop; returns its path. */
    Q_INVOKABLE QString newFolder();
    Q_INVOKABLE QString rename(const QString &path, const QString &newName);

  signals:
    void countChanged();

  private:
    void watch();
    QList<Entry> m_entries;
    QFileSystemWatcher m_watcher;
    QTimer m_refresh;
};
