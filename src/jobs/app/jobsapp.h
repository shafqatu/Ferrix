#pragma once
// Ferrix Jobs' side for QML (the singleton Jobs): every job on this computer
// with its state, the schedule parser, saving and changing jobs (yours with
// your own systemd, system jobs through the root helper), logs from the
// journal, importing a crontab, and "Run while logged out".
//
// Kinds of job in the list:
//   yours   made in Ferrix Jobs or with crontab (~/.config/ferrix/jobs)
//   system  made in Ferrix Jobs as the system (/etc/ferrix/jobs)
//   own     Ferrix's and Debian's own timers (in /usr): see, run, log
//   hand    timers you made by hand in ~/.config/systemd/user: run, pause, log
//
// FERRIX_JOBS_SAMPLE=src/jobs/app/sample.json shows made-up jobs at a fixed
// time (Friday 4 December 2026, 16:40), for pictures.
#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class QQmlEngine;
class QJSEngine;

class JobsApp : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Jobs)
    QML_SINGLETON
    Q_PROPERTY(QVariantList list READ list NOTIFY changed)
    Q_PROPERTY(QVariantMap counts READ counts NOTIFY changed)
    Q_PROPERTY(QVariantList boxes READ boxes NOTIFY changed)
    Q_PROPERTY(bool linger READ linger NOTIFY changed)
    Q_PROPERTY(bool loaded READ loaded NOTIFY changed)
    Q_PROPERTY(bool sample READ sample CONSTANT)
    Q_PROPERTY(double nowMs READ nowMs NOTIFY tick)
    Q_PROPERTY(QString user READ user CONSTANT)
    Q_PROPERTY(QStringList busy READ busy NOTIFY busyChanged)

  public:
    explicit JobsApp(QObject *parent = nullptr);
    static JobsApp *instance();
    static JobsApp *create(QQmlEngine *, QJSEngine *);

    QVariantList list() const { return m_list; }
    QVariantMap counts() const { return m_counts; }
    QVariantList boxes() const { return m_boxes; }
    bool linger() const { return m_linger; }
    bool loaded() const { return m_loaded; }
    bool sample() const { return m_sample; }
    double nowMs() const;
    QString user() const;
    QStringList busy() const { return m_busy; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE QVariantMap job(const QString &key) const;
    // {ok, error, note, words, cron, calendar: [lines], next: [ms…], schedule}
    Q_INVOKABLE QVariantMap parse(const QString &text, const QString &mode) const;
    // When a job's planned runs fall between the two times (ms)
    Q_INVOKABLE QVariantList runs(const QString &key, double fromMs, double toMs) const;
    Q_INVOKABLE QVariantList scheduleRuns(const QVariantMap &schedule, double fromMs, double toMs) const;
    // A run in plain words: {title, text, short}
    Q_INVOKABLE QVariantMap explainRun(const QString &key, const QVariantMap &run) const;
    Q_INVOKABLE QString duration(double ms) const;

    Q_INVOKABLE void save(const QVariantMap &form);
    Q_INVOKABLE void remove(const QString &key);
    Q_INVOKABLE void pause(const QString &key, bool paused);
    Q_INVOKABLE void runNow(const QString &key);
    Q_INVOKABLE void stop(const QString &key);
    Q_INVOKABLE void setLinger(bool on);
    // The journal's lines of one run (ms; until 0: up to now) → logReady
    Q_INVOKABLE void log(const QString &key, double fromMs, double untilMs);

    // A pasted or opened crontab: what each line becomes
    Q_INVOKABLE QVariantList importText(const QString &text) const;
    Q_INVOKABLE void importApply(const QVariantList &rows, const QString &where, const QString &target);
    Q_INVOKABLE QString readFile(const QString &path) const;
    Q_INVOKABLE void copy(const QString &text) const;
    Q_INVOKABLE void openConsole() const;
    Q_INVOKABLE void openWorkflow(const QString &workflowId) const;
    // Ferrix's file picker (the desktop portal) → fileChosen(purpose, path)
    Q_INVOKABLE void chooseFile(const QString &purpose, const QString &title);
    void setBusy(const QString &key, bool on);

  signals:
    void changed();
    void tick();
    void busyChanged();
    // kind: save, delete, pause, run, stop, linger, import; key of the job
    void done(const QString &kind, bool ok, const QString &text, const QString &key);
    void logReady(const QString &key, double fromMs, const QVariantList &lines);
    void fileChosen(const QString &purpose, const QString &path);

  private slots:
    void onPortalResponse(uint response, const QVariantMap &results);

  private:
    void loadSample();
    QString m_choosing;
    void helper(const QString &key, const QString &kind, const QStringList &args, const QByteArray &input);
    QVariantList m_list;
    QVariantMap m_counts;
    QVariantList m_boxes;
    bool m_linger = false;
    bool m_loaded = false;
    bool m_sample = false;
    QVariantMap m_sampleLogs;
    QStringList m_busy;
    bool m_refreshing = false, m_again = false;
    int m_refreshes = 0;
};
