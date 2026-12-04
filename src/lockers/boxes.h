#pragma once
// Linux boxes (the singleton "Boxes"): another Linux, for apps made for it,
// with their windows on Ferrix's desktop. Like Distrobox in what it does,
// but walled: a box gets its own home folder (~/Linux files/NAME, mounted as
// its home) and only the folders the person ticks, never the rest of the
// home or the system's files, and runs without extra privileges.
//
// A box is a rootless Podman container (label org.ferrix.box=1) made from a
// toolbox image, with the session's Wayland and sound sockets passed in as
// chosen, the person's own user ID inside (--userns keep-id), and sudo inside
// the box only. Its apps go into search and onto the dock as ordinary
// .desktop files (~/.local/share/applications/ferrix-box-BOX-APP.desktop,
// X-Ferrix-Box=BOX) that start them through ferrix-box; its commands as small
// scripts in ~/.local/bin.
#include "rowsmodel.h"

#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>

namespace lockers
{
class Boxes : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Boxes)
    QML_SINGLETON
    // The Linux systems on offer: [{ key, name, version, image, note, pm }]
    Q_PROPERTY(QVariantList systems READ systems CONSTANT)
    // A box being made: { name, step (1 image, 2 account, 3 apps, 4 ready), text, error, active }
    Q_PROPERTY(QVariantMap making READ making NOTIFY makingChanged)
    // The box whose apps are shown, and its apps (roles: key, name, comment, icon, dock, search, exported, terminal)
    Q_PROPERTY(QString current READ current WRITE setCurrent NOTIFY currentChanged)
    Q_PROPERTY(ferrix::RowsModel *apps READ apps CONSTANT)
    Q_PROPERTY(bool scanning READ scanning NOTIFY appsChanged)
    Q_PROPERTY(QStringList commands READ commands NOTIFY appsChanged)
    Q_PROPERTY(QString packageManager READ packageManager NOTIFY appsChanged)
    // An apps box's walls being changed: { box, on, running }
    Q_PROPERTY(QVariantMap changingWalls READ changingWalls NOTIFY changingWallsChanged)
    // Software being added: { box, name, running, ok, log }
    Q_PROPERTY(QVariantMap installing READ installing NOTIFY installingChanged)
    // Packages found by findPackages: [{ name, summary }]
    Q_PROPERTY(QVariantList found READ found NOTIFY foundChanged)
    Q_PROPERTY(bool finding READ finding NOTIFY foundChanged)

  public:
    // Not default-constructible on purpose: QML would otherwise make a second
    // instance with it (Qt prefers a default constructor to create())
    explicit Boxes(QObject *parent);
    static Boxes *instance();
    static Boxes *create(QQmlEngine *, QJSEngine *) { return instance(); }

    QVariantList systems() const;
    QVariantMap making() const { return m_making; }
    QString current() const { return m_current; }
    void setCurrent(const QString &name);
    ferrix::RowsModel *apps() const { return m_apps; }
    bool scanning() const { return m_scanning; }
    QStringList commands() const { return m_commands; }
    QString packageManager() const { return m_pm; }
    QVariantMap installing() const { return m_installing; }
    QVariantMap changingWalls() const { return m_changingWalls; }
    QVariantList found() const { return m_found; }
    bool finding() const { return m_finding; }

    // spec = { system (key), image (for "other"), name, shares: [{ path, write }],
    //          windows, sound, gpu, network, usb, admin }
    Q_INVOKABLE QString problemWith(const QVariantMap &spec) const;
    Q_INVOKABLE void make(const QVariantMap &spec);
    Q_INVOKABLE QString homeOf(const QString &name) const;
    Q_INVOKABLE void scan();
    Q_INVOKABLE void setApp(const QString &appKey, bool dock, bool search);
    Q_INVOKABLE void addCommand(const QString &command);
    Q_INVOKABLE void removeCommand(const QString &command);
    Q_INVOKABLE void findPackages(const QString &text);
    Q_INVOKABLE void install(const QString &package);
    Q_INVOKABLE void removeBox(const QString &name, bool withHome);
    // An apps box's microphone and cameras (ferrix-apps-box walls): the box is
    // made again from a snapshot of itself, so what's installed stays
    Q_INVOKABLE void setMicAndCamera(const QString &name, bool on);
    Q_INVOKABLE QStringList terminalCommand(const QString &name) const;
    Q_INVOKABLE QString defaultName(const QString &systemKey) const;

  signals:
    void makingChanged();
    void currentChanged();
    void appsChanged();
    void installingChanged();
    void changingWallsChanged();
    void foundChanged();
    void made(const QString &name);
    void message(const QString &text);

  private:
    void setMaking(int step, const QString &text, const QString &error = {});
    void createContainer(const QVariantMap &spec, const QString &image);
    void setUp(const QVariantMap &spec);
    void readExported();
    void exportApp(const QVariantMap &app, bool dock, bool search);
    void setPinned(const QString &desktopId, bool on);
    QString appsDir() const;
    QString desktopIdFor(const QString &box, const QString &appKey) const;

    QVariantMap m_making;
    QString m_current, m_pm;
    ferrix::RowsModel *m_apps;
    bool m_scanning = false;
    QStringList m_commands;
    QVariantMap m_installing, m_changingWalls;
    QVariantList m_found;
    bool m_finding = false;
    int m_scanSerial = 0;
};
}
