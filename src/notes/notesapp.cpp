#include "notesapp.h"
#include "fullframes.h"
#include "printservice.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QStandardPaths>

namespace
{
QQmlApplicationEngine *s_engine = nullptr;

QString settingsFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/ferrix/notes.conf";
}
}

NotesApp::NotesApp(QObject *parent) : QObject(parent), m_settings(settingsFile(), QSettings::IniFormat) {}

NotesApp *NotesApp::instance()
{
    static NotesApp *app = new NotesApp(qApp);
    return app;
}

NotesApp *NotesApp::create(QQmlEngine *, QJSEngine *)
{
    NotesApp *app = instance();
    QJSEngine::setObjectOwnership(app, QJSEngine::CppOwnership);
    return app;
}

void NotesApp::setEngine(QQmlApplicationEngine *engine) { s_engine = engine; }

bool NotesApp::wrap() const { return m_settings.value("view/wrap", true).toBool(); }
void NotesApp::setWrap(bool on) { m_settings.setValue("view/wrap", on); emit settingsChanged(); }
bool NotesApp::statusBar() const { return m_settings.value("view/statusBar", true).toBool(); }
void NotesApp::setStatusBar(bool on) { m_settings.setValue("view/statusBar", on); emit settingsChanged(); }
bool NotesApp::monospace() const { return m_settings.value("view/monospace", false).toBool(); }
void NotesApp::setMonospace(bool on) { m_settings.setValue("view/monospace", on); emit settingsChanged(); }
int NotesApp::zoom() const { return qBound(50, m_settings.value("view/zoom", 100).toInt(), 300); }
void NotesApp::setZoom(int percent)
{
    m_settings.setValue("view/zoom", qBound(50, percent, 300));
    emit settingsChanged();
}

QString NotesApp::lastFolder() const
{
    const QString f = m_settings.value("files/lastFolder").toString();
    if (QFileInfo(f).isDir()) return f;
    const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return QFileInfo(docs).isDir() ? docs : QDir::homePath();
}
void NotesApp::setLastFolder(const QString &folder)
{
    if (!QFileInfo(folder).isDir()) return;
    m_settings.setValue("files/lastFolder", folder);
    emit settingsChanged();
}

void NotesApp::newWindow(const QString &path, const QString &recoveryId)
{
    if (!s_engine) return;
    s_engine->setInitialProperties({{"startPath", path}, {"recoveryId", recoveryId}});
    s_engine->loadFromModule("Ferrix.Notes", "Main");
    if (s_engine->rootObjects().isEmpty()) return;
    auto *w = qobject_cast<QQuickWindow *>(s_engine->rootObjects().constLast());
    if (!w) return;
    ferrix::paintWholeFrames(w);
    // A closed window is gone for good: free it and its text.
    connect(w, &QWindow::visibleChanged, w, [w](bool visible) { if (!visible) w->deleteLater(); });
}

QString NotesApp::suggestedName(const QString &text) const
{
    QString line;
    for (const QString &l : text.split('\n')) {
        line = l.trimmed();
        if (!line.isEmpty()) break;
    }
    // Keep letters, digits, spaces and simple punctuation; nothing a file
    // system or a shell would trip over.
    line.replace(QRegularExpression(QStringLiteral("[/\\\\:*?\"<>|\\x00-\\x1F]")), QStringLiteral(" "));
    line = line.simplified();
    while (line.startsWith('.') || line.startsWith('-')) line.remove(0, 1);
    if (line.size() > 60) line = line.left(60).trimmed();
    if (line.isEmpty()) line = tr("Untitled");
    return line + ".txt";
}

QString NotesApp::timeDate() const
{
    const QLocale locale;
    const QDateTime now = QDateTime::currentDateTime();
    return locale.toString(now.time(), QLocale::ShortFormat) + " " + locale.toString(now.date(), QLocale::ShortFormat);
}

QString NotesApp::displayPath(const QString &path) const
{
    const QString home = QDir::homePath();
    if (path == home) return QStringLiteral("~");
    if (path.startsWith(home + "/")) return "~" + path.mid(home.size());
    return path;
}

QString NotesApp::folderOf(const QString &path) const { return QFileInfo(path).path(); }

QString NotesApp::printPdf(const QString &text, const QVariantMap &options, const QString &title) const
{
    return PrintService::textPdf(text, options, title, {}, monospace());
}

void NotesApp::showInFiles(const QString &path) const
{
    const QString folder = QFileInfo(path).isDir() ? path : QFileInfo(path).path();
    const QString files = QStandardPaths::findExecutable("ferrix-files");
    if (!files.isEmpty()) QProcess::startDetached(files, {folder});
}
