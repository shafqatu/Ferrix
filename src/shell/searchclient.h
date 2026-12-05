#pragma once
// The launcher's side of Search: asks Ferrix's search service
// (ferrix-search, org.ferrix.Search on the session bus) while you type, and
// opens what you pick. Every call is asynchronous, and an answer to words
// typed before the last ones is dropped. The service is started by D-Bus
// activation the first time it's asked (a few seconds after logging in).
// It also tells the service when a full-screen app or a call starts and ends,
// so the index waits then (Control Panel › Search › Speed & battery).
#include <QJsonObject>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantMap>

#include <functional>

class SearchClient : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Search)
    QML_SINGLETON
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(QVariantMap results READ results NOTIFY resultsChanged)
    Q_PROPERTY(QVariantMap recent READ recent NOTIFY recentChanged)
    Q_PROPERTY(QVariantMap preview READ preview NOTIFY previewChanged)
    Q_PROPERTY(QVariantMap status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY resultsChanged)

  public:
    explicit SearchClient(QObject *parent = nullptr);

    bool available() const { return m_available; }
    QVariantMap results() const { return m_results; }
    QVariantMap recent() const { return m_recent; }
    QVariantMap preview() const { return m_preview; }
    QVariantMap status() const { return m_status; }
    bool busy() const { return m_waiting > 0; }

    /** Ask for files, inside files, a sum… (options: {kinds:[…], when, where, limit}) */
    Q_INVOKABLE void query(const QString &text, const QVariantMap &options = {});
    Q_INVOKABLE void clear();
    Q_INVOKABLE void loadRecent();
    Q_INVOKABLE void loadPreview(const QString &path, const QString &text);
    Q_INVOKABLE void loadStatus();
    /** Open a file found (a PDF at the words found); Ctrl+Enter shows it in Files instead */
    Q_INVOKABLE void openFile(const QString &path, const QString &text);
    Q_INVOKABLE void showInFiles(const QString &path);
    Q_INVOKABLE void searchMail(const QString &text);
    Q_INVOKABLE void searchWeb(const QString &text);
    Q_INVOKABLE void openCalculator(const QString &expression);
    Q_INVOKABLE void copy(const QString &text);
    Q_INVOKABLE void openSettings(const QString &page);
    Q_INVOKABLE void noteUsed(const QString &kind, const QString &key, const QString &title, const QString &detail = {});
    Q_INVOKABLE void clearRecent();

  signals:
    void availableChanged();
    void resultsChanged();
    void recentChanged();
    void previewChanged();
    void statusChanged();

  private:
    void call(const QString &method, const QVariantList &args, const std::function<void(const QJsonObject &)> &then);
    void setAvailable(bool on);
    // A full-screen app or a call (camera, microphone): search waits (Hold), if the person wants that
    void updateHold();
    bool m_hold = false;
    QTimer m_holdRenew;
    bool m_available = false;
    QVariantMap m_results, m_recent, m_preview, m_status;
    quint64 m_querySerial = 0, m_previewSerial = 0;
    int m_waiting = 0;
    QTimer m_debounce;
    QString m_pendingText;
    QVariantMap m_pendingOptions;
};
