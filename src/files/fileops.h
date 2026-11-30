#pragma once
// What Files does to files: open them safely, make folders, rename, trash,
// restore, copy and move. Also the sidebar's places and the disk's status.
#include <QFutureWatcher>
#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QVariantList>

class FileOps : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList places READ places CONSTANT)
    Q_PROPERTY(QString homePath READ homePath CONSTANT)
    Q_PROPERTY(QString trashPath READ trashPath CONSTANT)
    Q_PROPERTY(bool diskEncrypted READ diskEncrypted CONSTANT)
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY clipboardChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool trashEmpty READ trashEmpty NOTIFY trashChanged)

  public:
    explicit FileOps(QObject *parent = nullptr);

    QVariantList places() const;
    QString homePath() const;
    QString trashPath() const;
    bool diskEncrypted() const { return m_encrypted; }
    bool canPaste() const;
    bool busy() const { return m_busy; }
    bool trashEmpty() const;

    /** Open a file with its app. Returns a message for the person, or "". */
    Q_INVOKABLE QString open(const QString &path);
    /** Make "New folder" (or "New folder 2"…) in @dir; returns its name, or "" on failure. */
    Q_INVOKABLE QString newFolder(const QString &dir);
    /** Rename; returns an error message, or "". */
    Q_INVOKABLE QString rename(const QString &path, const QString &newName);
    Q_INVOKABLE QString moveToTrash(const QStringList &paths);
    Q_INVOKABLE QString restore(const QStringList &trashedPaths);
    Q_INVOKABLE QString deleteForever(const QStringList &trashedPaths);
    Q_INVOKABLE QString emptyTrash();
    Q_INVOKABLE void copy(const QStringList &paths);
    Q_INVOKABLE void cut(const QStringList &paths);
    /** Paste into @dir. Runs in the background; done() reports the result. */
    Q_INVOKABLE void paste(const QString &dir);

  signals:
    void clipboardChanged();
    void busyChanged();
    void trashChanged();
    void done(const QString &message);

  private:
    void putOnClipboard(const QStringList &paths, bool cut);
    static bool rootIsEncrypted();
    bool m_encrypted = false;
    bool m_busy = false;
    QFutureWatcher<QString> m_job;
};
