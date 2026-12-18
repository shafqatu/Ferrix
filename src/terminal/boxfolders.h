#pragma once
// The Linux box a folder uses, for the button on Terminal's title bar: which
// boxes there are, whose folder this is, and changing it. The rules and the
// files are Lockers' (src/lockers/boxanswers.h); the prompt reads them too.
#include <QFileSystemWatcher>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>

class BoxFolders : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    /** Every box whose commands work here, the last used first: [{ name, system, letter, hue }] */
    Q_PROPERTY(QVariantList boxes READ boxes NOTIFY changed)

  public:
    explicit BoxFolders(QObject *parent = nullptr);
    static BoxFolders *create(QQmlEngine *, QJSEngine *);

    QVariantList boxes() const { return m_boxes; }
    /** What holds in `directory`: { folder, shown, box, letter, hue, why }. `why`
     *  says in a sentence why no box may see it ("" when one may). */
    Q_INVOKABLE QVariantMap here(const QString &directory) const;
    /** This box from now on, here and in the folders in it; "" is as usual. */
    Q_INVOKABLE void use(const QString &directory, const QString &box);
    /** Lockers, at its Terminal commands. */
    Q_INVOKABLE void openLockers() const;

  signals:
    void changed();

  private:
    void read();
    void watch();
    QFileSystemWatcher m_watcher;
    QTimer m_soon;
    QVariantList m_boxes;
};
