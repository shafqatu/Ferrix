#pragma once
// ferrix-aid: Ferrix's AI service, on the system bus as org.ferrix.AI
// (/org/ferrix/AI, interface org.ferrix.AI1). docs/design.md, "Built-in AI".
//
// It keeps the assistant's switches, Ferrix's list of models
// (/usr/share/ferrix/ai/models.json, sealed), downloads and checks model files
// into /var/lib/ferrix-ai/models, starts and stops the engine (Debian's
// llama-server in ferrix-ai-engine.service or ferrix-ai-engine-gpu.service,
// walled off: no network, a throwaway user, only its model to read), and
// passes people's questions to it over its unix socket. It never runs model
// code itself, and the engine never sees anything but what is asked here.
//
// Who may do what is polkit's (org.ferrix.ai.policy): the person at the
// computer turns it on (an administrator at Strict), downloads listed models,
// switches and asks; removing a model and reading everyone's log ask for an
// administrator's password.
//
// Answers stream back to the asker only (targeted signals Token, Done,
// Failed), never to everyone on the bus. The log (/var/lib/ferrix-ai/log,
// 30 days, root only) keeps who asked from where, what kind of thing was
// handed and how big, which model answered, and which suggestion was used:
// never the words.
#include <QDBusContext>
#include <QDBusMessage>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <functional>

class Engine;
class QCryptographicHash;
class QNetworkReply;

class AiService : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ferrix.AI1")

public:
    explicit AiService(QObject *parent = nullptr);
    bool start();
    void stop();

public slots:
    // Everything Control Panel, Welcome, the shell and Ask Professor show, as one
    // JSON object (keys in docs/design.md); anyone may read it
    QString Status();
    // On or off for this computer (off stops the engine and keeps the models)
    void SetOn(bool on);
    // A listed model: download it (resumes a stopped download), or stop
    void Download(const QString &id);
    void CancelDownload();
    // The model everyone's questions go to
    void Use(const QString &id);
    // An administrator's password; not the one in use
    void Remove(const QString &id);
    // Minutes without questions before the engine gives its memory back (0: never)
    void SetIdle(int minutes);
    // What people may hand it: selection, files, explain, office (Ferrix AI in
    // Ferrix Office; at Strict turning it on asks an administrator)
    void SetSee(const QString &key, bool on);
    // Ferrix AI in Ferrix Office: draftFirst (a draft in the panel before
    // anything goes into the document), calc (formulas), impress (slides)
    void SetOffice(const QString &key, bool on);
    // Use the graphics chip when there is a real one: auto | off
    void SetGpu(const QString &mode);
    // Pause for some minutes (0: until resumed); Resume; Sleep frees the memory now
    void Pause(int minutes);
    void Resume();
    void Sleep();

    // A question (JSON: source, kind, handed[], messages[], purpose, suggest{});
    // returns its id. The answer streams back to the caller only.
    QString Ask(const QString &request);
    void Stop(const QString &id);
    // Which suggestion of an answer was used (for the log)
    void Used(const QString &id, const QString &what);
    // The log of the last 30 days: the caller's own entries and the
    // computer's events; everyone's with an administrator's password
    QString Log(bool everyone);

signals:
    void Changed();

private:
    struct Request {
        QString id;
        QString caller;     // unique bus name
        uint uid = 0;
        QJsonObject req;
        QElapsedTimer clock;
        QString text;       // answer so far
        bool stopped = false;
        qint64 logAt = 0;
        // The professor (16 Dec 2026): what Ferrix does for the person before
        // the answer, chosen from the asker's list, and the buttons it offers
        bool chose = false;
        QJsonArray did;     // [{do, …}] the asker carries out at once (signal Chose)
        QJsonArray buttons; // [{do, …}] offered under the answer
    };

    // ---- the list, the files and the state
    QJsonArray catalog() const;
    QJsonObject model(const QString &id) const;
    bool installed(const QString &id) const;
    QJsonObject hardware() const;
    bool fits(const QJsonObject &m, const QJsonObject &hw) const;
    QString recommended(const QJsonObject &hw) const;
    QString level() const;
    bool metered() const;
    void load();
    void save();
    void scanInstalled();

    // ---- downloads
    void startDownload(const QString &id);
    void readDownload();
    void finishDownload();
    void failDownload(const QString &why);
    void checkMetered();

    // ---- the engine
    void ensureEngine(const std::function<void(bool, QString)> &then);
    void startEngine();
    void pollStart();
    void startEnded(bool ok, const QString &why);
    void stopEngine();
    void engineIdle();
    void unbreak();
    void runNext();
    void choose(Request &r);
    void answer(Request &r);
    void afterAnswer(Request &r);
    QString known(const Request &r) const;
    QJsonArray buildMessages(const QJsonObject &req, const QString &purpose) const;
    static QString officePrompt(const QString &purpose);
    QJsonObject officeStatus() const;
    void finish(const QString &id, const QJsonObject &result);
    void fail(const QString &id, const QString &why);
    void failAll(const QString &why);
    void engineFailed(const QString &id, const QString &why);
    void callerGone(const QString &caller);
    void signalTo(const QString &caller, const QString &name, const QVariantList &args);

    // ---- the log
    void logEntry(QJsonObject e);
    void prune();

    // ---- polkit
    uint callerUid() const;
    void authorize(const QString &action, const std::function<QString()> &then);
    void authorizeValue(const QString &action, const std::function<QString()> &value);

    QJsonObject m_state;           // /var/lib/ferrix-ai/state.json
    QJsonObject m_today;           // today's counts
    QString m_phase = QStringLiteral("asleep");   // asleep, starting, ready, working, broken
    QString m_brokenWhy;
    qint64 m_wallsChecked = 0;     // when the engine last started (its wall check passed)
    QString m_engineUnit;
    bool m_checking = false;       // an answer failed: looking whether the engine is gone
    bool m_answering = false;      // a question is with the engine (not a start-up health check)
    bool m_gpuFailed = false;      // the graphics chip failed the engine since this service started: the processor only
    Engine *m_engine = nullptr;
    QTimer m_idle;
    QTimer m_startPoll;            // while the engine starts: loaded yet, or failed?
    QElapsedTimer m_startClock;
    quint64 m_startGen = 0;        // which start a health answer belongs to
    class QDBusServiceWatcher *m_callers = nullptr;   // the askers' bus names: one that goes, its questions go
    QTimer m_meteredTimer;
    QTimer m_pauseTimer;
    QList<std::function<void(bool, QString)>> m_waiting;   // for the engine to be ready

    QList<Request> m_queue;        // the first one is running
    QHash<QString, QString> m_usedBy;   // request id → caller (for Used)

    // the download in progress
    QNetworkAccessManager m_net;
    QPointer<QNetworkReply> m_reply;
    QString m_dlId;
    QFile m_dlFile;
    QCryptographicHash *m_dlHash = nullptr;
    qint64 m_dlDone = 0, m_dlTotal = 0, m_dlRate = 0, m_dlLastBytes = 0;
    QElapsedTimer m_dlClock;
    QString m_dlState;             // "", downloading, waiting (metered), checking, failed
    QString m_dlError;
    QTimer m_changedSoon;
};
