#pragma once
#include <QJsonObject>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QRect>

class Apps;
class WayfireIpc;

// Everything the shell's QML needs from the system, in one place.
// Exposed to QML as the singleton "Shell".
class ShellController : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Shell)
    QML_SINGLETON

    // Look
    Q_PROPERTY(QString themeName READ themeName WRITE setThemeName NOTIFY settingsChanged)
    Q_PROPERTY(QString accent READ accent WRITE setAccent NOTIFY settingsChanged)
    Q_PROPERTY(QString effects READ effects WRITE setEffects NOTIFY settingsChanged)
    Q_PROPERTY(QString level READ level NOTIFY settingsChanged)      // Full, Balanced or Basic
    Q_PROPERTY(bool reduceMotion READ reduceMotion WRITE setReduceMotion NOTIFY settingsChanged)
    Q_PROPERTY(QString dockPosition READ dockPosition WRITE setDockPosition NOTIFY settingsChanged)   // bottom, left, right
    Q_PROPERTY(QString gpuName READ gpuName CONSTANT)
    Q_PROPERTY(bool gpuAccelerated READ gpuAccelerated CONSTANT)
    // Apps and windows
    Q_PROPERTY(QVariantList apps READ apps NOTIFY appsChanged)
    Q_PROPERTY(QStringList pinned READ pinned WRITE setPinned NOTIFY settingsChanged)
    Q_PROPERTY(QVariantList windows READ windows NOTIFY windowsChanged)
    Q_PROPERTY(QVariantMap focused READ focused NOTIFY windowsChanged)
    Q_PROPERTY(bool dockCovered READ dockCovered NOTIFY windowsChanged)
    Q_PROPERTY(QStringList launching READ launching NOTIFY launchingChanged)
    Q_PROPERTY(int workspace READ workspace NOTIFY workspaceChanged)
    Q_PROPERTY(int workspaceCount READ workspaceCount NOTIFY workspaceChanged)
    Q_PROPERTY(bool compositorConnected READ compositorConnected NOTIFY compositorChanged)
    // Panels
    Q_PROPERTY(QString openPanel READ openPanel WRITE setOpenPanel NOTIFY openPanelChanged)
    // Facts
    Q_PROPERTY(QString timeText READ timeText NOTIFY clockChanged)
    Q_PROPERTY(QString dateText READ dateText NOTIFY clockChanged)
    Q_PROPERTY(QString longDateText READ longDateText NOTIFY clockChanged)
    Q_PROPERTY(QVariantMap network READ network NOTIFY factsChanged)
    Q_PROPERTY(QVariantMap battery READ battery NOTIFY factsChanged)
    Q_PROPERTY(QVariantMap sound READ sound NOTIFY factsChanged)
    Q_PROPERTY(QVariantMap brightness READ brightness NOTIFY factsChanged)
    Q_PROPERTY(QVariantMap security READ security NOTIFY factsChanged)
    Q_PROPERTY(QString userName READ userName CONSTANT)
    Q_PROPERTY(QString fullName READ fullName CONSTANT)
    Q_PROPERTY(QString hostName READ hostName CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString keyboardLayout READ keyboardLayout CONSTANT)

public:
    explicit ShellController(QObject *parent = nullptr);
    static ShellController *instance();

    QString themeName() const { return m_theme; }
    void setThemeName(const QString &t);
    QString accent() const { return m_accent; }
    void setAccent(const QString &a);
    QString effects() const { return m_effects; }
    void setEffects(const QString &e);
    QString level() const;
    bool reduceMotion() const { return m_reduceMotion; }
    void setReduceMotion(bool r);
    QString dockPosition() const { return m_dockPosition; }
    void setDockPosition(const QString &p);
    QString gpuName() const { return m_gpuName; }
    bool gpuAccelerated() const { return m_gpuAccelerated; }

    QVariantList apps() const;
    QStringList pinned() const { return m_pinned; }
    void setPinned(const QStringList &p);
    QVariantList windows() const { return m_windows; }
    QVariantMap focused() const { return m_focused; }
    bool dockCovered() const { return m_dockCovered; }
    QStringList launching() const { return m_launching.keys(); }
    int workspace() const { return m_workspace; }
    int workspaceCount() const { return m_workspaceCount; }
    bool compositorConnected() const;
    QString openPanel() const { return m_openPanel; }
    void setOpenPanel(const QString &p);

    QString timeText() const { return m_timeText; }
    QString dateText() const { return m_dateText; }
    QString longDateText() const { return m_longDateText; }
    QVariantMap network() const { return m_network; }
    QVariantMap battery() const { return m_battery; }
    QVariantMap sound() const { return m_sound; }
    QVariantMap brightness() const { return m_brightness; }
    QVariantMap security() const { return m_security; }
    QString userName() const;
    QString fullName() const;
    QString hostName() const;
    QString version() const;
    QString keyboardLayout() const;

    // Apps and windows
    Q_INVOKABLE bool launch(const QString &appId);
    Q_INVOKABLE void launchOrFocus(const QString &appId);
    Q_INVOKABLE QVariantMap app(const QString &appId) const;
    Q_INVOKABLE QString appIdForWindow(const QString &waylandAppId) const;
    Q_INVOKABLE void focusWindow(int viewId);
    Q_INVOKABLE void minimizeWindow(int viewId, bool minimized);
    Q_INVOKABLE void closeWindow(int viewId);
    Q_INVOKABLE void toggleMaximize(int viewId);
    Q_INVOKABLE void snapWindow(int viewId, const QString &slot);   // l, r, c, tl, tr, bl, br, restore
    Q_INVOKABLE void toggleOverview();
    Q_INVOKABLE void toggleWindowsOverview();
    Q_INVOKABLE void showDesktop();
    Q_INVOKABLE void setWorkspace(int index);
    Q_INVOKABLE void togglePinned(const QString &appId);
    Q_INVOKABLE void openTrash();
    Q_INVOKABLE void openFolder(const QString &path);
    /** Open a file in its app; refuses programs. Returns why not, or "". */
    Q_INVOKABLE QString openFile(const QString &path);
    Q_INVOKABLE void openSettingsPage(const QString &page);
    Q_INVOKABLE void setDockRect(int x, int y, int w, int h);
    Q_INVOKABLE void togglePanel(const QString &name);
    Q_INVOKABLE void closePanels();
    // System
    Q_INVOKABLE void setVolume(int percent);
    Q_INVOKABLE void toggleMute();
    Q_INVOKABLE void setBrightness(int percent);
    Q_INVOKABLE void lock();
    Q_INVOKABLE void logOut();
    Q_INVOKABLE void restart();
    Q_INVOKABLE void shutDown();
    Q_INVOKABLE void suspend();
    Q_INVOKABLE QString initials(const QString &name) const;
    Q_INVOKABLE QVariantList calendarDays(int year, int month) const;
    void dump() const;

public slots:
    void toggleLauncher();
    // Ask every shell window for one full repaint (see Main.qml).
    void requestRepaint() { emit repaintRequested(); }

signals:
    void settingsChanged();
    void appsChanged();
    void windowsChanged();
    void launchingChanged();
    void workspaceChanged();
    void compositorChanged();
    void openPanelChanged();
    void clockChanged();
    void factsChanged();
    void launcherToggled();
    void repaintRequested();

private:
    void loadSettings();
    void saveSettings();
    void applyThemeToCompositor();
    void detectGpu();
    void refreshViews();
    void refreshWorkspace();
    void onEvent(const QString &name, const QJsonObject &data);
    void tickClock();
    void refreshFacts();
    void refreshSound();
    void runDetached(const QStringList &argv);

    Apps *m_apps;
    WayfireIpc *m_ipc;
    QTimer m_clock, m_facts, m_viewRefresh;

    QString m_theme = "Frosted", m_accent = "#2563EB", m_effects = "Auto";
    bool m_reduceMotion = false;
    QString m_dockPosition = "bottom";
    QStringList m_pinned;
    QString m_gpuName; bool m_gpuAccelerated = false;

    QVariantList m_windows; QVariantMap m_focused; bool m_dockCovered = false;
    QRect m_dockRect; QMap<QString, qint64> m_launching;
    int m_workspace = 0, m_workspaceCount = 1;
    QString m_openPanel;

    QString m_timeText, m_dateText, m_longDateText;
    QVariantMap m_network, m_battery, m_sound, m_brightness, m_security;
};
