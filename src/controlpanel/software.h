#pragma once
// Control Panel › Software: everything installed, wherever it lives (Ferrix
// Store's apps, the Debian apps box and the Fedora box, signed add-ons,
// Ferrix's own apps), with sizes; which app opens what
// (~/.config/mimeapps.list) and what starts when you log in (XDG autostart,
// which the shell runs).
//
// Where each comes from:
//   Ferrix Store   flatpak list --system/--user (sizes, origin flathub = checked,
//                  flathub-community = Community), metainfo for the publisher and
//                  a proprietary licence
//   boxes          /usr/libexec/ferrix/ferrix-apps-box list (src/lockers/appsbox.cpp)
//   add-ons        ferrix-updated's Addons() on the system bus (Stage C), else
//                  /run/ferrix/addons.json
//   Ferrix's own   the app entries the image came with
// Removing goes through the shell's dialog (the same as dragging to the Trash).
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

class SoftwareCatalog : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Software)
    QML_SINGLETON
    Q_PROPERTY(QVariantList apps READ apps NOTIFY appsChanged)
    Q_PROPERTY(QVariantList defaults READ defaults NOTIFY defaultsChanged)
    Q_PROPERTY(QVariantList startup READ startup NOTIFY startupChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY appsChanged)
    // Where software lives: [{ key, name, where, bytes, count, countText, hue, letter }]
    Q_PROPERTY(QVariantList homes READ homes NOTIFY installedChanged)
    // Everything, one row each: [{ key, home, name, sub, appId, icon, bytes, badge, hue, label,
    //                              part, why, action (remove, drivers, none), removeId }]
    Q_PROPERTY(QVariantList installed READ installed NOTIFY installedChanged)
    // The boxes, by home key: { os, title, letter, hue, made, updated, folders, repos, home, mic }
    Q_PROPERTY(QVariantMap boxes READ boxes NOTIFY installedChanged)
    Q_PROPERTY(bool installedReady READ installedReady NOTIFY installedChanged)
    // For pictures: the filter and order to start with (FERRIX_SOFTWARE_FILTER, FERRIX_SOFTWARE_SORT)
    Q_PROPERTY(QString startFilter READ startFilter CONSTANT)
    Q_PROPERTY(QString startSort READ startSort CONSTANT)

  public:
    explicit SoftwareCatalog(QObject *parent = nullptr);
    QVariantList apps() const { return m_apps; }
    QVariantList defaults() const { return m_defaults; }
    QVariantList startup() const { return m_startup; }
    bool ready() const { return m_ready; }
    QVariantList homes() const { return m_homes; }
    QVariantList installed() const { return m_installed; }
    QVariantMap boxes() const { return m_boxes; }
    bool installedReady() const { return m_installedReady; }
    QString startFilter() const { return qEnvironmentVariable("FERRIX_SOFTWARE_FILTER"); }
    QString startSort() const { return qEnvironmentVariable("FERRIX_SOFTWARE_SORT"); }

    Q_INVOKABLE void refreshInstalled();
    /** A box package with no window of its own (pkg:BOX:PACKAGE): taken out by ferrix-apps-box; removed() says how it went */
    Q_INVOKABLE void removePackage(const QString &removeId);
    Q_INVOKABLE QString openStore();
    Q_INVOKABLE QString openInLockers(const QString &box);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE QString setDefault(const QString &category, const QString &appId);
    Q_INVOKABLE QString setStartup(const QString &file, bool on);
    Q_INVOKABLE QString addStartup(const QString &appId);
    Q_INVOKABLE QString removeStartup(const QString &file);
    /** Apps that can start with the session and aren't listed yet: [{ id, name }] */
    Q_INVOKABLE QVariantList startupCandidates() const;

  signals:
    void appsChanged();
    void defaultsChanged();
    void startupChanged();
    void installedChanged();
    void removed(bool ok, const QString &message);

  private:
    void loadDefaults();
    void loadStartup();
    QVariantList m_apps, m_defaults, m_startup, m_homes, m_installed;
    QVariantMap m_boxes;
    bool m_ready = false, m_installedReady = false, m_collecting = false, m_again = false;
};
