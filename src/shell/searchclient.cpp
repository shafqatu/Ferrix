#include "searchclient.h"
#include "opener.h"
#include "shell.h"

#include <QClipboard>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QStandardPaths>

namespace
{
const QString kService = QStringLiteral("org.ferrix.Search");
const QString kPath = QStringLiteral("/org/ferrix/Search");
const QString kInterface = QStringLiteral("org.ferrix.Search");
}

SearchClient::SearchClient(QObject *parent) : QObject(parent)
{
    // Typing fast: one question per pause, not one per letter
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(70);
    connect(&m_debounce, &QTimer::timeout, this, [this] {
        const quint64 serial = ++m_querySerial;
        ++m_waiting;
        emit resultsChanged();
        call(QStringLiteral("Query"), {m_pendingText, QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(m_pendingOptions)).toJson(QJsonDocument::Compact))},
             [this, serial](const QJsonObject &o) {
                 --m_waiting;
                 if (serial != m_querySerial) { emit resultsChanged(); return; }   // words typed since
                 m_results = o.toVariantMap();
                 emit resultsChanged();
             });
    });
    QDBusConnection::sessionBus().connect(kService, kPath, kInterface, QStringLiteral("Changed"), this, SLOT(loadStatus()));
    // Wake the service a little after the desktop has started, so the index is
    // ready by the time anyone searches
    QTimer::singleShot(6000, this, &SearchClient::loadStatus);
    // Full-screen apps and calls: the service waits while one is on (its hold
    // lapses by itself after 10 minutes, so it's renewed while it lasts)
    if (ShellController *s = ShellController::instance()) {
        connect(s, &ShellController::windowsChanged, this, &SearchClient::updateHold);
        connect(s, &ShellController::privacyChanged, this, &SearchClient::updateHold);
    }
    m_holdRenew.setInterval(5 * 60 * 1000);
    connect(&m_holdRenew, &QTimer::timeout, this, [this] { call(QStringLiteral("Hold"), {true}, nullptr); });
}

void SearchClient::updateHold()
{
    const ShellController *s = ShellController::instance();
    if (!s) return;
    const QVariantMap p = s->privacy();
    const bool hold = s->focused().value(QStringLiteral("fullscreen")).toBool() || p.value(QStringLiteral("camera")).toBool()
                      || p.value(QStringLiteral("mic")).toBool();
    if (hold == m_hold) return;
    m_hold = hold;
    if (hold) m_holdRenew.start();
    else m_holdRenew.stop();
    call(QStringLiteral("Hold"), {hold}, nullptr);
}

void SearchClient::call(const QString &method, const QVariantList &args, const std::function<void(const QJsonObject &)> &then)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kInterface, method);
    m.setArguments(args);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 4000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, then] {
        w->deleteLater();
        const QDBusPendingCall &r = *w;
        setAvailable(!r.isError());
        const QString answer = r.isError() ? QString() : r.reply().arguments().value(0).toString();
        if (then) then(QJsonDocument::fromJson(answer.toUtf8()).object());
    });
}

void SearchClient::setAvailable(bool on)
{
    if (m_available == on) return;
    m_available = on;
    emit availableChanged();
}

void SearchClient::query(const QString &text, const QVariantMap &options)
{
    m_pendingText = text;
    m_pendingOptions = options;
    m_debounce.start();
}

void SearchClient::clear()
{
    m_debounce.stop();
    ++m_querySerial;
    m_results.clear();
    m_preview.clear();
    emit resultsChanged();
    emit previewChanged();
}

void SearchClient::loadRecent()
{
    call(QStringLiteral("Recent"), {}, [this](const QJsonObject &o) {
        m_recent = o.toVariantMap();
        emit recentChanged();
    });
}

void SearchClient::loadPreview(const QString &path, const QString &text)
{
    const quint64 serial = ++m_previewSerial;
    if (path.isEmpty()) {
        m_preview.clear();
        emit previewChanged();
        return;
    }
    call(QStringLiteral("Preview"), {path, text}, [this, serial](const QJsonObject &o) {
        if (serial != m_previewSerial) return;
        m_preview = o.toVariantMap();
        emit previewChanged();
    });
}

void SearchClient::loadStatus()
{
    call(QStringLiteral("Status"), {}, [this](const QJsonObject &o) {
        if (o.isEmpty()) return;
        m_status = o.toVariantMap();
        emit statusChanged();
    });
}

void SearchClient::openFile(const QString &path, const QString &text)
{
    if (path.isEmpty()) return;
    noteUsed(QStringLiteral("file"), path, QFileInfo(path).fileName());
    // A PDF opens in Ferrix Reader with the words found marked (org.ferrix.PDF:
    // its name before 0.21, still in some people's choices until ferrix-migrate runs)
    const QString reader = ferrix::defaultAppFor(path);
    if (path.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive) && !text.trimmed().isEmpty()
        && (reader == QLatin1String("org.ferrix.Reader") || reader == QLatin1String("org.ferrix.PDF"))) {
        if (ferrix::launchDetached({QStringLiteral("ferrix-reader"), QStringLiteral("--find"), text.trimmed(), path}, QStringLiteral("org.ferrix.Reader"))) return;
    }
    if (QFileInfo(path).isDir()) {
        ferrix::launchDetached({QStringLiteral("ferrix-files"), path}, QStringLiteral("org.ferrix.Files"));
        return;
    }
    ferrix::openDocument(path);
}

void SearchClient::showInFiles(const QString &path)
{
    const QFileInfo fi(path);
    ferrix::launchDetached({QStringLiteral("ferrix-files"), fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath()}, QStringLiteral("org.ferrix.Files"));
}

void SearchClient::searchMail(const QString &text)
{
    // Mail searches its own messages: they're never in search's index
    ferrix::launchDetached({QStringLiteral("ferrix-mail"), QStringLiteral("--search"), text.trimmed()}, QStringLiteral("org.ferrix.Mail"));
}

void SearchClient::searchWeb(const QString &text)
{
    // Only when the person presses it: the words go to Firefox's search engine
    ferrix::launchDetached({QStringLiteral("firefox-esr"), QStringLiteral("--search"), text.trimmed()}, QStringLiteral("firefox-esr"));
}

void SearchClient::openCalculator(const QString &expression)
{
    if (QClipboard *c = QGuiApplication::clipboard()) c->setText(expression);
    ferrix::launchDetached({QStringLiteral("ferrix-calculator")}, QStringLiteral("org.ferrix.Calculator"));
}

void SearchClient::copy(const QString &text)
{
    if (QClipboard *c = QGuiApplication::clipboard()) c->setText(text);
}

void SearchClient::openSettings(const QString &page)
{
    ferrix::launchDetached({QStringLiteral("ferrix-control-panel"), QStringLiteral("--page"), page}, QStringLiteral("org.ferrix.ControlPanel"));
}

void SearchClient::noteUsed(const QString &kind, const QString &key, const QString &title, const QString &detail)
{
    call(QStringLiteral("NoteUsed"), {kind, key, title, detail}, nullptr);
}

void SearchClient::clearRecent()
{
    call(QStringLiteral("ClearRecent"), {}, [this](const QJsonObject &) { loadRecent(); });
}
