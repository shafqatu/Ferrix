#pragma once
// Ferrix's AI service (org.ferrix.AI on the system bus, src/ai/aid) for QML,
// as the singleton Ai: Control Panel › AI Assistant, Security Center, Welcome,
// the shell's AI light, panel and Explain this request, and Ask Professor.
//
//   status (the service's Status(), see docs/design.md "Built-in AI"):
//     {present, on, level: standard|strict, model (id in use), recommended,
//      state: off|nomodel|asleep|starting|ready|working|paused|broken, brokenWhy,
//      pausedUntil (epoch s, -1 until resumed), working: {source, kind, purpose, ms, handed[]},
//      wallsChecked (epoch s), idleMinutes, sees: {selection, files, explain}, gpu: auto|off,
//      engine: {unit, usesGpu, memMB}, hardware: {memGB, cores, gpu: {name, driver, usable, vramGB, vulkan}},
//      models: [{id, name, by, tier, license, what, repo, revision, file, bytes, sha256, needGB, memText,
//                speed, smart, installed, inUse, since, fits, recommended}],
//      download: {id, state: downloading|waiting|checking|failed, done, total, rate, error},
//      metered, disk: {modelsBytes, freeBytes, totalBytes}, today: {date, answers, ms, hours[24]}, queue}
//
// Asking: ask({source, kind: typed|text|file|security, purpose: chat|explain,
//              handed: [{kind, label, size}], messages: [{role, content}],
//              suggest: suggestCatalog()}) returns an id at once; the answer
// streams back through token(id, text), then done(id, {text, ms, model,
// modelName, suggestions: [{do: page|app|copy|set, id, key, value}], stopped})
// or failed(id, why). Only this program hears its answers.
//
// FERRIX_AI_SAMPLE=file.json (ai-sample.json) shows that status instead of
// asking the service, and answers with a made-up reply, for pictures.
#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class AiClient : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Ai)
    QML_SINGLETON
    Q_PROPERTY(bool present READ present NOTIFY changed)
    // The service has answered (or failed to) at least once: until then
    // present is false only because nothing is known yet
    Q_PROPERTY(bool checked READ checked NOTIFY changed)
    Q_PROPERTY(QVariantMap status READ status NOTIFY changed)
    Q_PROPERTY(bool on READ on NOTIFY changed)
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString busy READ busy NOTIFY busyChanged)        // what is being done now, "" if nothing
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)     // the last refusal or failure, plain words
    Q_PROPERTY(bool sample READ sample CONSTANT)

public:
    explicit AiClient(QObject *parent = nullptr);
    static AiClient *instance();

    bool present() const { return m_status.value(QStringLiteral("present")).toBool(); }
    bool checked() const { return m_checked; }
    QVariantMap status() const { return m_status; }
    bool on() const { return m_status.value(QStringLiteral("on")).toBool(); }
    QString state() const { return m_status.value(QStringLiteral("state")).toString(); }
    QString busy() const { return m_busy; }
    QString error() const { return m_error; }
    bool sample() const { return !m_sample.isEmpty(); }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setOn(bool on);
    Q_INVOKABLE void download(const QString &id);
    Q_INVOKABLE void cancelDownload();
    Q_INVOKABLE void use(const QString &id);
    Q_INVOKABLE void remove(const QString &id);
    Q_INVOKABLE void setIdle(int minutes);
    Q_INVOKABLE void setSee(const QString &key, bool on);
    // Ferrix AI in Ferrix Office: draftFirst, calc, impress (its on switch is setSee("office", on))
    Q_INVOKABLE void setOffice(const QString &key, bool on);
    Q_INVOKABLE void setGpu(const QString &mode);
    Q_INVOKABLE void pause(int minutes);
    Q_INVOKABLE void resume();
    Q_INVOKABLE void sleep();
    Q_INVOKABLE void clearError();

    Q_INVOKABLE QString ask(const QVariantMap &request);
    Q_INVOKABLE void stop(const QString &id);
    Q_INVOKABLE void used(const QString &id, const QString &what);
    // The log: the caller's own entries and the computer's events (everyone's
    // asks for an administrator's password); arrives through logLoaded
    Q_INVOKABLE void loadLog(bool everyone);

    // What a suggestion may be: Control Panel pages, installed apps, and the
    // few settings the assistant may offer to change (each after a confirm box)
    Q_INVOKABLE QVariantMap suggestCatalog() const;
    // Words for a suggestion ({do, id, key, value}) as a button says them:
    // {label, does, icon (FxIcon id or ""), confirm (for settings: what changes)}
    Q_INVOKABLE QVariantMap describe(const QVariantMap &suggestion) const;

    // Sizes and times in words
    Q_INVOKABLE QString bytes(double n) const;

signals:
    void changed();
    void busyChanged();
    void errorChanged();
    void token(const QString &id, const QString &text);
    void done(const QString &id, const QVariantMap &result);
    void failed(const QString &id, const QString &why);
    // Before the answer: what the person asked to have done ({do: [actions]}),
    // for the professor to carry out at once (src/shell/professoracts.h)
    void chose(const QString &id, const QVariantMap &picks);
    void logLoaded(const QVariantList &entries, bool everyone);

private slots:
    void onToken(const QString &id, const QString &text);
    void onDone(const QString &id, const QString &result);
    void onFailed(const QString &id, const QString &why);
    void onChose(const QString &id, const QString &json);
    void serviceRestarted();

private:
    void call(const QString &method, const QVariantList &args, const QString &doing);
    void setStatus(const QVariantMap &s);
    void setError(const QString &e);
    void sampleAnswer(const QString &id, const QVariantMap &request);

    QVariantMap m_status;
    bool m_checked = false;
    QString m_busy, m_error;
    QString m_sample;
    QTimer m_refreshSoon;
    QHash<QString, QString> m_ids;        // service id → local id
    QHash<QString, QStringList> m_early;  // signals for ids not yet mapped
    QSet<QString> m_asking;               // local ids asked, the service's id not back yet
    QSet<QString> m_stopEarly;            // local ids stopped before the service's id came back
    int m_next = 1;
};
