#pragma once
// Control Panel › Software: installed apps, which app opens what
// (~/.config/mimeapps.list) and what starts when you log in (XDG autostart,
// which the shell runs).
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

  public:
    explicit SoftwareCatalog(QObject *parent = nullptr);
    QVariantList apps() const { return m_apps; }
    QVariantList defaults() const { return m_defaults; }
    QVariantList startup() const { return m_startup; }
    bool ready() const { return m_ready; }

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

  private:
    void loadDefaults();
    void loadStartup();
    QVariantList m_apps, m_defaults, m_startup;
    bool m_ready = false;
};
