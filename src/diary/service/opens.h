#pragma once
// Every file opened in a person's home, with the program that opened it, as
// the kernel tells it afterwards (fanotify, notifications only). Nobody waits
// for this: the opening is over when it's heard of. It keeps no queue without
// end either: when it falls behind, the kernel drops the rest and says so, and
// if this service ends, the kernel forgets about it.
//
// (The older versions' gate, src/versions/service/gate.h, does hold openings
// up for a moment, to copy what's about to change. The diary stays out of it:
// it works with older versions turned off, and nothing it does can hold up an
// opening.)
#include "who.h"

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QSocketNotifier>
#include <QTimer>

#include <functional>

namespace diary
{
class Opens : public QObject
{
    Q_OBJECT
  public:
    /** `who` is asked about each process. */
    explicit Opens(WhoIs *who, QObject *parent = nullptr);
    ~Opens() override;
    bool start(QString *why);
    void watchPerson(uint uid, const QString &home);
    void leavePerson(uint uid);
    /** Times the kernel dropped some, since the start. */
    int missed() const { return m_missed; }
    qint64 heard() const { return m_heard; }

    /** Worth a line in a diary: in the home, nothing hidden on the way, not a program's working file. */
    static bool counts(const QString &path, const QString &home);
    static bool fileCounts(QStringView name);

  signals:
    void opened(const diary::Who &who, const QString &path, bool changed, const QDateTime &at);

  private:
    struct Disk { int mount = -1; quint64 dev = 0; int people = 0; QByteArray id; };
    void read();
    QString folderOf(const QByteArray &fsid, const QByteArray &handle);

    WhoIs *m_who;
    int m_fd = -1, m_missed = 0;
    qint64 m_heard = 0;
    QSocketNotifier *m_notifier = nullptr;
    QTimer m_again;
    QHash<QByteArray, Disk> m_disks;            // by the file system's id, as events carry it
    QHash<uint, QPair<QString, QByteArray>> m_people;
    QHash<QByteArray, QPair<qint64, QString>> m_folders;   // a folder's handle → where it is, for a moment
};
}
