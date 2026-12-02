#pragma once
// Ferrix Terminal as a whole: its windows and the settings they share.
#include <QObject>
#include <QQmlEngine>
#include <QSettings>

class QQmlApplicationEngine;

class TerminalApp : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(int zoom READ zoom WRITE setZoom NOTIFY settingsChanged)   // percent

  public:
    static TerminalApp *instance();
    static TerminalApp *create(QQmlEngine *, QJSEngine *);
    static void setEngine(QQmlApplicationEngine *engine);

    int zoom() const;
    void setZoom(int percent);

    /** A new window in `directory`, running the shell or `command`. */
    Q_INVOKABLE void newWindow(const QString &directory = QString(), const QStringList &command = {});
    Q_INVOKABLE QString displayPath(const QString &path) const;
    Q_INVOKABLE QString homePath() const;

  signals:
    void settingsChanged();

  private:
    explicit TerminalApp(QObject *parent = nullptr);
    QSettings m_settings;
};
