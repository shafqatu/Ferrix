// ferrix-vm-usb: opens a USB device for a virtual machine (Lockers), after
// the person at this computer pressed Give. USB device files belong to root,
// and QEMU runs as the person, so this small system service opens the one
// device asked for and hands the open file back (D-Bus, type h); Lockers
// passes it on to QEMU (add-fd, usb-host hostdevice=/dev/fdset/N). Only
// USB device files (/dev/bus/usb/BBB/DDD, character devices), only for a
// caller polkit allows (org.ferrix.lockers.usb: the person at the computer),
// nothing else. Started by D-Bus when asked; quits after a minute idle.
#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusUnixFileDescriptor>
#include <QDBusVariant>
#include <QRegularExpression>
#include <QTimer>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

class VmUsb : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ferrix.VmUsb1")
public:
    QTimer idle;
    VmUsb()
    {
        idle.setInterval(60000);
        idle.setSingleShot(true);
        connect(&idle, &QTimer::timeout, qApp, &QCoreApplication::quit);
        idle.start();
    }

public slots:
    QDBusUnixFileDescriptor Open(const QString &path)
    {
        idle.start();
        static const QRegularExpression re(QStringLiteral("^/dev/bus/usb/[0-9]{3}/[0-9]{3}$"));
        if (!re.match(path).hasMatch()) {
            sendErrorReply(QDBusError::InvalidArgs, QStringLiteral("Not a USB device."));
            return {};
        }
        setDelayedReply(true);
        const QDBusMessage msg = message();
        QDBusConnection conn = connection();
        QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.PolicyKit1"), QStringLiteral("/org/freedesktop/PolicyKit1/Authority"),
                                                           QStringLiteral("org.freedesktop.PolicyKit1.Authority"), QStringLiteral("CheckAuthorization"));
        QDBusArgument subject;
        subject.beginStructure();
        subject << QStringLiteral("system-bus-name");
        subject.beginMap(QMetaType::fromType<QString>(), QMetaType::fromType<QDBusVariant>());
        subject.beginMapEntry();
        subject << QStringLiteral("name") << QDBusVariant(msg.service());
        subject.endMapEntry();
        subject.endMap();
        subject.endStructure();
        QDBusArgument details;
        details.beginMap(QMetaType::fromType<QString>(), QMetaType::fromType<QString>());
        details.endMap();
        call << QVariant::fromValue(subject) << QStringLiteral("org.ferrix.lockers.usb") << QVariant::fromValue(details) << uint(1) << QString();
        auto *w = new QDBusPendingCallWatcher(conn.asyncCall(call, 2 * 60 * 1000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [msg, conn, path](QDBusPendingCallWatcher *w) mutable {
            w->deleteLater();
            bool ok = false;
            const QDBusMessage reply = w->reply();
            if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
                const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
                arg.beginStructure();
                arg >> ok;
                arg.endStructure();
            }
            if (!ok) {
                conn.send(msg.createErrorReply(QDBusError::AccessDenied, QStringLiteral("Only the person at this computer can give USB devices to a virtual machine.")));
                return;
            }
            const int fd = ::open(path.toLocal8Bit().constData(), O_RDWR | O_CLOEXEC | O_NOFOLLOW);
            struct stat st {};
            // USB device files are character devices of major 189
            if (fd < 0 || fstat(fd, &st) != 0 || !S_ISCHR(st.st_mode) || major(st.st_rdev) != 189) {
                if (fd >= 0) ::close(fd);
                conn.send(msg.createErrorReply(QDBusError::Failed, QStringLiteral("That device isn't there any more.")));
                return;
            }
            QDBusMessage r = msg.createReply(QVariant::fromValue(QDBusUnixFileDescriptor(fd)));
            ::close(fd);
            conn.send(r);
        });
        return {};
    }
};

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QDBusConnection bus = QDBusConnection::systemBus();
    VmUsb object;
    if (!bus.registerObject(QStringLiteral("/org/ferrix/VmUsb"), &object, QDBusConnection::ExportAllSlots)
        || !bus.registerService(QStringLiteral("org.ferrix.VmUsb")))
        return 1;
    return app.exec();
}

#include "vmusb.moc"
