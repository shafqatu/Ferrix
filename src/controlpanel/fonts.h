#pragma once
// Control Panel › Fonts: the fonts installed on this computer (as
// fontconfig sees them), installing font files for this person, and
// removing the ones they installed.
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

class FontCatalog : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Fonts)
    QML_SINGLETON
    Q_PROPERTY(QVariantList families READ families NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString userFolder READ userFolder CONSTANT)

  public:
    explicit FontCatalog(QObject *parent = nullptr);
    QVariantList families() const { return m_families; }
    bool busy() const { return m_busy; }
    QString userFolder() const;

    Q_INVOKABLE void reload();
    /** Check and install font files (paths or file: URLs). Reports through installed(). */
    Q_INVOKABLE void install(const QVariantList &files);
    /** Remove a family this person installed. Returns "" or why not. */
    Q_INVOKABLE QString remove(const QString &family);
    /** Font files lying in Downloads, Desktop and Documents, to offer for installing. */
    Q_INVOKABLE QVariantList findFontFiles() const;
    /** Monospaced families only, or all; names for the pickers. */
    Q_INVOKABLE QStringList names(bool monospaceOnly) const;

  signals:
    void changed();
    void busyChanged();
    void installed(const QString &message);

  private:
    QString check(const QString &path) const;   // "" when the file is a real font
    void refreshCache(const QString &message);
    QVariantList m_families;
    bool m_busy = false;
};
