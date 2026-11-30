#pragma once
// Shared by the Ferrix apps (Files and those to come): the desktop's look,
// window controls for apps that draw their own title bars, and start-up.
#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <QTimer>

class QWindow;
class QQmlApplicationEngine;

namespace ferrix
{
/** True when a real GPU driver drives the first graphics card. */
bool gpuAccelerated();

/** Call before the QGuiApplication: software rendering without a GPU. */
void prepareRendering();

/**
 * The desktop's look as the shell saved it (~/.config/ferrix/shell.json):
 * theme, accent, effects level and motion. Follows changes live.
 */
class Appearance : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString theme READ theme NOTIFY changed)
    Q_PROPERTY(QString accent READ accent NOTIFY changed)
    Q_PROPERTY(QString level READ level NOTIFY changed)
    Q_PROPERTY(bool reduceMotion READ reduceMotion NOTIFY changed)

  public:
    explicit Appearance(QObject *parent = nullptr);
    QString theme() const { return m_theme; }
    QString accent() const { return m_accent; }
    QString level() const { return m_level; }
    bool reduceMotion() const { return m_reduceMotion; }

  signals:
    void changed();

  private:
    void load();
    void watch();
    QString m_path;
    QString m_theme = "Frosted";
    QString m_accent;
    QString m_level = "Basic";
    bool m_reduceMotion = false;
    bool m_gpu = false;
    QFileSystemWatcher m_watcher;
    QTimer m_reload;
};

/** Window actions for apps that draw their own title bar. */
class WindowControl : public QObject
{
    Q_OBJECT

  public:
    using QObject::QObject;
    Q_INVOKABLE void startMove(QWindow *window);
    Q_INVOKABLE void toggleMaximize(QWindow *window);
    Q_INVOKABLE void minimize(QWindow *window);
};

/** Make Appearance and WindowControl available to QML as module Ferrix.App. */
void registerAppTypes(QQmlApplicationEngine &engine);
}
