#pragma once
// The installer's side of the window: the package (ferrix::PackageInfo), the
// one question, and the install itself.
//
//   Debian packages   for everyone: pkexec /usr/libexec/ferrix/ferrix-software-helper
//                     install FILE SHA256 (polkit action org.ferrix.software.install;
//                     the shell's agent asks for the administrator's password). The
//                     helper installs only the exact file that was checked here.
//   single-file apps  for you: copied to ~/Applications/NAME.AppImage, with an entry
//                     ~/.local/share/applications/ferrix-app-ID.desktop
//                     (X-Ferrix-Installed=appimage, so uninstalling knows it)
//   Flatpak           for you, with flatpak itself, only when flatpak is installed
//
// Nothing is installed by opening a package: only install() does, after the question.
#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <atomic>

class QProcess;

class Installer : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Installer)
    QML_SINGLETON
    // "package" (the package's window), "ask" (the question), "busy", "done"
    Q_PROPERTY(QString state READ state NOTIFY changed)
    // PackageInfo::toMap(), plus "checked" once the package has been looked at in full
    Q_PROPERTY(QVariantMap info READ info NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString progress READ progress NOTIFY changed)
    Q_PROPERTY(double fraction READ fraction NOTIFY changed)   // < 0: not known
    Q_PROPERTY(bool startedAsking READ startedAsking CONSTANT)   // --install: the question came first
    Q_PROPERTY(QString userName READ userName CONSTANT)
  public:
    explicit Installer(QObject *parent = nullptr);

    /** Before the window: the package, and whether to ask at once. show: a state, for snapshots. */
    static void setStart(const QString &path, bool askNow, const QString &show);

    QString state() const { return m_state; }
    QVariantMap info() const { return m_info; }
    QString error() const { return m_error; }
    QString progress() const { return m_progress; }
    double fraction() const { return m_fraction; }
    bool startedAsking() const;
    QString userName() const;

    /** The app was dragged to Applications (or Install… pressed): the question. */
    Q_INVOKABLE void ask();
    /** Back from the question to the package's window. */
    Q_INVOKABLE void back();
    Q_INVOKABLE void install(bool forEveryone);
    /** Start the installed app. */
    Q_INVOKABLE bool openApp();

  signals:
    void changed();

  private:
    void setState(const QString &s, const QString &error = {});
    void installSystem();
    void installForMe();
    void installFlatpak();
    void finished(bool ok, const QString &message);
    void readHelperOutput();
    QString m_path;
    QString m_state;
    QVariantMap m_info;
    QString m_error, m_progress;
    double m_fraction = -1;
    QString m_doneAppId;
    QProcess *m_process = nullptr;
    QByteArray m_output;
    std::atomic<double> m_copied{-1};
    QTimer m_poll;
};
