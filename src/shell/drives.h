#pragma once
// Drives you plug in (a USB stick, a disk) are mounted for you, as soon as
// USB control has let them in: udisks2 mounts them under /media/NAME, where
// the desktop (Control Panel › Desktop & Dock › Drives), Files and Backup find
// them. Only drives udisks2 marks as meant for this (removable, not the
// system's own disks).
#include <QDBusMessage>
#include <QObject>

class DriveMounter : public QObject
{
    Q_OBJECT
public:
    explicit DriveMounter(QObject *parent = nullptr);
    /** The drive with this file system's id, if it's plugged in and not open yet (travel mode's, at login). */
    void mountNow(const QString &uuid);

signals:
    /** One you just plugged in is open, at this place. */
    void mounted(const QString &place, const QString &name);

private slots:
    // org.freedesktop.DBus.ObjectManager.InterfacesAdded (o, a{sa{sv}})
    void onInterfacesAdded(const QDBusMessage &message);

private:
    void mountIfWanted(const QString &path);
};
