#pragma once
// The list in Downloads' window: one row per download, with what its row
// shows worked out here (tag, line under the name, speed, time left, the bar
// in regions). A proxy sorts rows into Downloading, Waiting, Needs you and
// Finished, and filters them by the sidebar's choice.
#include <QAbstractListModel>
#include <QSortFilterProxyModel>
#include <QStringList>

class Engine;
class DownloadSettings;
struct Download;

class DownloadList : public QAbstractListModel
{
    Q_OBJECT

  public:
    enum Role {
        IdRole = Qt::UserRole + 1, NameRole, KindRole, GroupRole, GroupOrderRole, SectionRole, SortRole,
        TagRole, TagToneRole, SubRole, SpeedRole, LeftRole, LeftToneRole, RegionsRole, HasBarRole, BarToneRole,
        ActionRole, ActionLabelRole, StateRole,
        // Another app's download: the app, as Apps shows it
        WatchedRole, AppNameRole, AppIconRole, AppBadgeRole, AppHueRole
    };
    DownloadList(Engine *engine, DownloadSettings *settings, QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    /** Sidebar counts: all, downloading, waiting, problem, finished. */
    QVariantMap counts() const;
    /** The group a download is in: downloading, waiting, problem, finished. */
    QString groupOf(const Download *d) const;

  private:
    void refresh();
    QVariant value(const Download *d, int role) const;
    QVariant otherValue(const Download *d, int role) const;

    Engine *m_engine;
    DownloadSettings *m_settings;
    QStringList m_ids;
};

class DownloadFilter : public QSortFilterProxyModel
{
    Q_OBJECT
    Q_PROPERTY(QString group READ group WRITE setGroup NOTIFY groupChanged)   // "all" or a group
    Q_PROPERTY(int count READ count NOTIFY countChanged)

  public:
    explicit DownloadFilter(DownloadList *source, QObject *parent = nullptr);
    QString group() const { return m_group; }
    void setGroup(const QString &g);
    int count() const { return rowCount(); }
    Q_INVOKABLE QString idAt(int row) const;
    Q_INVOKABLE int rowOf(const QString &id) const;

  signals:
    void groupChanged();
    void countChanged();

  protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override;
    bool lessThan(const QModelIndex &a, const QModelIndex &b) const override;

  private:
    QString m_group = QStringLiteral("all");
};
