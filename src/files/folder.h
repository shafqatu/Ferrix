#pragma once
// The contents of one folder for the Files window: names, kinds, a short
// description per item, history, filtering and live updates.
#include <QAbstractListModel>
#include <QFileSystemWatcher>
#include <QQmlEngine>
#include <QStringList>
#include <QTimer>

class FolderModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QString title READ title NOTIFY pathChanged)
    Q_PROPERTY(bool isTrash READ isTrash NOTIFY pathChanged)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY pathChanged)
    Q_PROPERTY(bool canGoForward READ canGoForward NOTIFY pathChanged)
    Q_PROPERTY(bool canGoUp READ canGoUp NOTIFY pathChanged)
    Q_PROPERTY(bool showHidden READ showHidden WRITE setShowHidden NOTIFY showHiddenChanged)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(int count READ count NOTIFY contentsChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY contentsChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

  public:
    enum Roles { NameRole = Qt::UserRole + 1, PathRole, IsDirRole, KindRole, SubRole, HiddenRole };
    struct Item
    {
        QString name, path, kind, sub;
        bool isDir = false, hidden = false;
        bool operator==(const Item &o) const
        {
            return name == o.name && path == o.path && kind == o.kind && sub == o.sub && isDir == o.isDir && hidden == o.hidden;
        }
    };

    explicit FolderModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString path() const { return m_path; }
    void setPath(const QString &path);
    QString title() const;
    bool isTrash() const;
    bool canGoBack() const { return !m_back.isEmpty(); }
    bool canGoForward() const { return !m_forward.isEmpty(); }
    bool canGoUp() const;
    bool showHidden() const { return m_showHidden; }
    void setShowHidden(bool show);
    QString filter() const { return m_filter; }
    void setFilter(const QString &filter);
    int count() const { return m_items.size(); }
    QString statusText() const;
    QString error() const { return m_error; }

    Q_INVOKABLE void back();
    Q_INVOKABLE void forward();
    Q_INVOKABLE void up();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE int indexOfName(const QString &name) const;
    Q_INVOKABLE QString pathAt(int row) const;
    Q_INVOKABLE bool isDirAt(int row) const;

    static QString trashFilesPath();

  signals:
    void pathChanged();
    void showHiddenChanged();
    void filterChanged();
    void contentsChanged();
    void errorChanged();

  private:
    bool go(const QString &path, bool record);
    void setError(const QString &error);
    Item describe(const class QFileInfo &info, int &dirsCounted) const;

    QString m_path;
    QStringList m_back, m_forward;
    bool m_showHidden = false;
    QString m_filter;
    QString m_error;
    QList<Item> m_items;
    QFileSystemWatcher m_watcher;
    QTimer m_refresh;
};
