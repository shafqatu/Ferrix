#include "terminalapp.h"
#include "fullframes.h"

#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QStandardPaths>

namespace
{
QQmlApplicationEngine *s_engine = nullptr;
}

TerminalApp::TerminalApp(QObject *parent)
    : QObject(parent),
      m_settings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/ferrix/terminal.conf",
                 QSettings::IniFormat)
{
}

TerminalApp *TerminalApp::instance()
{
    static TerminalApp *app = new TerminalApp(qApp);
    return app;
}

TerminalApp *TerminalApp::create(QQmlEngine *, QJSEngine *)
{
    TerminalApp *app = instance();
    QJSEngine::setObjectOwnership(app, QJSEngine::CppOwnership);
    return app;
}

void TerminalApp::setEngine(QQmlApplicationEngine *engine) { s_engine = engine; }

int TerminalApp::zoom() const { return qBound(50, m_settings.value("view/zoom", 100).toInt(), 300); }
void TerminalApp::setZoom(int percent)
{
    m_settings.setValue("view/zoom", qBound(50, percent, 300));
    emit settingsChanged();
}

void TerminalApp::newWindow(const QString &directory, const QStringList &command)
{
    if (!s_engine) return;
    s_engine->setInitialProperties({{"startDirectory", directory}, {"startCommand", command}});
    s_engine->loadFromModule("Ferrix.Terminal", "Main");
    if (s_engine->rootObjects().isEmpty()) return;
    auto *w = qobject_cast<QQuickWindow *>(s_engine->rootObjects().constLast());
    if (!w) return;
    ferrix::paintWholeFrames(w);
    // A closed window is gone for good (its tabs' programs have stopped)
    connect(w, &QWindow::visibleChanged, w, [w](bool visible) { if (!visible) w->deleteLater(); });
}

QString TerminalApp::displayPath(const QString &path) const
{
    const QString home = QDir::homePath();
    if (path == home) return QStringLiteral("~");
    if (path.startsWith(home + "/")) return "~" + path.mid(home.size());
    return path;
}

QString TerminalApp::homePath() const { return QDir::homePath(); }
