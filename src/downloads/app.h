#pragma once
// What Downloads' window sees (QML singleton "Downloads"): the list, the
// sidebar's counts and status lines, the toolbar's summary, the selected
// download's details, and the person's actions.
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QVariantList>
#include <QVariantMap>

class Engine;
class DownloadSettings;
class Conditions;
class DownloadList;
class DownloadFilter;

class QQmlEngine;
class QJSEngine;

class App : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Downloads)
    QML_SINGLETON
    Q_PROPERTY(QObject *list READ list CONSTANT)
    Q_PROPERTY(QObject *settings READ settings CONSTANT)
    Q_PROPERTY(QObject *conditions READ conditions CONSTANT)
    Q_PROPERTY(QVariantMap counts READ counts NOTIFY updated)
    Q_PROPERTY(QString summary READ summary NOTIFY updated)
    Q_PROPERTY(QString summaryTone READ summaryTone NOTIFY updated)
    Q_PROPERTY(bool anythingToPause READ anythingToPause NOTIFY updated)
    Q_PROPERTY(bool anythingPaused READ anythingPaused NOTIFY updated)
    Q_PROPERTY(QVariantMap banner READ banner NOTIFY updated)          // {kind, title, text} or {}
    Q_PROPERTY(QVariantList status READ status NOTIFY updated)         // sidebar: [{icon, label, sub, tone}]
    Q_PROPERTY(QString speedLabel READ speedLabel NOTIFY updated)
    Q_PROPERTY(QString scheduleLabel READ scheduleLabel NOTIFY updated)
    Q_PROPERTY(QString selectedId READ selectedId WRITE setSelectedId NOTIFY selectedChanged)
    Q_PROPERTY(QVariantMap selected READ selected NOTIFY selectedChanged)
    Q_PROPERTY(bool windowShown READ windowShown WRITE setWindowShown NOTIFY windowShownChanged)
    Q_PROPERTY(QVariantList checked READ checked NOTIFY checkedChanged)  // the Add sheet's links, as checked
    Q_PROPERTY(bool checking READ checking NOTIFY checkedChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)

  public:
    App(Engine *engine, DownloadSettings *settings, Conditions *conditions, QObject *parent = nullptr);
    /** QML's "Downloads": the one App, made in main() before the window loads. */
    static App *create(QQmlEngine *, QJSEngine *);

    QObject *list() const;
    QObject *settings() const;
    QObject *conditions() const;
    QVariantMap counts() const;
    QString summary() const;
    QString summaryTone() const;
    bool anythingToPause() const;
    bool anythingPaused() const;
    QVariantMap banner() const;
    QVariantList status() const;
    QString speedLabel() const;
    QString scheduleLabel() const;
    QString selectedId() const { return m_selectedId; }
    void setSelectedId(const QString &id);
    QVariantMap selected() const { return m_selected; }
    bool windowShown() const { return m_windowShown; }
    void setWindowShown(bool on);
    QVariantList checked() const { return m_checked; }
    bool checking() const { return m_pending > 0; }
    QString message() const { return m_message; }

    // The window: show it, with links for the Add sheet (from the command line or a drop)
    void show(const QStringList &links = {});
    void select(const QString &id);

    Q_INVOKABLE void act(const QString &id, const QString &action);   // pause, resume, start, show, problem
    Q_INVOKABLE void pause(const QString &id);
    Q_INVOKABLE void resume(const QString &id);
    Q_INVOKABLE void startNow(const QString &id);
    Q_INVOKABLE void pauseAll();
    Q_INVOKABLE void resumeAll();
    Q_INVOKABLE void downloadAnyway();
    Q_INVOKABLE void retry(const QString &id);
    Q_INVOKABLE void remove(const QString &id, bool deleteFile);
    Q_INVOKABLE void keepAnyway(const QString &id);
    Q_INVOKABLE void setChecksum(const QString &id, const QString &text);
    Q_INVOKABLE void clearFinished();
    Q_INVOKABLE void showInFiles(const QString &id);
    Q_INVOKABLE void openFile(const QString &id);
    Q_INVOKABLE void copyLink(const QString &id);

    // The Add sheet: check links, then add the ones that answered
    Q_INVOKABLE void check(const QString &text);
    Q_INVOKABLE void setLinkChecksum(int row, const QString &text);
    Q_INVOKABLE int addChecked(const QString &folder, bool startNow);
    Q_INVOKABLE void clearChecked();
    Q_INVOKABLE QVariantList folderChoices() const;   // [{label, path}]
    Q_INVOKABLE bool validChecksum(const QString &text) const;

  signals:
    void updated();
    void selectedChanged();
    void windowShownChanged();
    void showRequested(const QStringList &links);
    void checkedChanged();
    void messageChanged();

  private:
    QString leftText() const;
    void refreshSelected();
    void toast(const QString &text);

    Engine *m_engine;
    DownloadSettings *m_settings;
    Conditions *m_conditions;
    DownloadList *m_source;
    DownloadFilter *m_list;
    QString m_selectedId;
    QVariantMap m_selected;
    bool m_windowShown = false;
    QVariantList m_checked;
    int m_pending = 0;
    QString m_message;
};
