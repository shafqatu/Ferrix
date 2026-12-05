#pragma once
// What phones said, kept on this computer: per phone its conversations,
// the names it shared, calls, and today's counts. In memory as JSON; on disk
// only encrypted (vault.h), one file per phone in the phone link's folder,
// messages/<phone>.fxph, and the pictures opened in messages/<phone>/.
//
// How long (Control Panel › Phones › Messages kept): "30days" (the user's
// answer; older ones go every few hours), "linked" (never written; gone when
// the phone is unlinked or the person logs out), "forever".
//
// The folder holds a CACHEDIR.TAG and is on Backup's always-left-out list:
// the phone keeps the real copies.
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <QString>

namespace phone
{
class Vault;

class Store
{
  public:
    Store(Vault *vault, const QString &dir);
    void setKeep(const QString &mode);
    QString keep() const { return m_keep; }
    /** Written to disk at all: a key, and not "only while linked". */
    bool persistent() const;

    /** The phone's data, loaded from disk the first time. */
    QJsonObject &data(const QString &phone);
    bool has(const QString &phone) const { return m_data.contains(phone); }
    void changed(const QString &phone) { m_dirty.insert(phone); }
    /** The key came (after things arrived): what's on disk, with what came meanwhile added. */
    void adoptDisk();
    /** Writes what changed. */
    void flush();
    /** Everything about one phone, here and on disk. */
    void drop(const QString &phone);
    /** Messages and calls older than 30 days (in "30days"); how many went. */
    int prune(qint64 nowMs);

    /** A picture from a message (already made safe by the engine), kept encrypted. */
    bool putPicture(const QString &phone, const QString &key, const QByteArray &bytes);
    QByteArray picture(const QString &phone, const QString &key) const;

    /** {messages, pictures, names, bytes, oldest} for Control Panel. */
    QJsonObject stats() const;
    QString dir() const { return m_dir; }

  private:
    QString path(const QString &phone) const;
    int pruneOne(const QString &phone, QJsonObject &o, qint64 nowMs);
    Vault *m_vault;
    QString m_dir, m_keep = QStringLiteral("30days");
    QHash<QString, QJsonObject> m_data;
    QSet<QString> m_dirty;
    QHash<QString, QHash<QString, QByteArray>> m_pictures;   // "linked": in memory only
};
}
