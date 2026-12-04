#pragma once
// Ferrix Notes as a whole: its windows (one text file each), the View
// settings every window shares, and small helpers for the QML side.
#include <QObject>
#include <QQmlEngine>
#include <QSettings>
#include <QVariantMap>

class QQmlApplicationEngine;

class NotesApp : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool wrap READ wrap WRITE setWrap NOTIFY settingsChanged)
    Q_PROPERTY(bool statusBar READ statusBar WRITE setStatusBar NOTIFY settingsChanged)
    Q_PROPERTY(bool monospace READ monospace WRITE setMonospace NOTIFY settingsChanged)
    Q_PROPERTY(int zoom READ zoom WRITE setZoom NOTIFY settingsChanged)
    Q_PROPERTY(QString lastFolder READ lastFolder WRITE setLastFolder NOTIFY settingsChanged)

  public:
    static NotesApp *instance();
    static NotesApp *create(QQmlEngine *, QJSEngine *);
    static void setEngine(QQmlApplicationEngine *engine);

    bool wrap() const;
    void setWrap(bool on);
    bool statusBar() const;
    void setStatusBar(bool on);
    bool monospace() const;
    void setMonospace(bool on);
    int zoom() const;
    void setZoom(int percent);
    QString lastFolder() const;
    void setLastFolder(const QString &folder);

    /** Open a window: a file (or untitled), or a recovery copy of unsaved text. */
    Q_INVOKABLE void newWindow(const QString &path = QString(), const QString &recoveryId = QString());
    /** A file name from the text's first line: "Ideas for Ferrix.txt". */
    Q_INVOKABLE QString suggestedName(const QString &text) const;
    Q_INVOKABLE QString timeDate() const;
    Q_INVOKABLE QString displayPath(const QString &path) const;
    Q_INVOKABLE QString folderOf(const QString &path) const;
    Q_INVOKABLE void showInFiles(const QString &path) const;
    /** The text as a PDF on the print sheet's paper ({paper, landscape}), for Print; its path or "". */
    Q_INVOKABLE QString printPdf(const QString &text, const QVariantMap &options, const QString &title) const;

  signals:
    void settingsChanged();

  private:
    explicit NotesApp(QObject *parent = nullptr);
    QSettings m_settings;
};
