// ferrix-vm-usb: Lockers' small system helper, for the two things about USB
// devices the person can't do alone.
//
// 1. Opens a USB device for a virtual machine, after the person at this
//    computer pressed Give. USB device files belong to root, and QEMU runs
//    as the person, so this opens the one device asked for and hands the
//    open file back (D-Bus, type h); Lockers passes it on to QEMU (add-fd,
//    usb-host hostdevice=/dev/fdset/N). Only USB device files
//    (/dev/bus/usb/BBB/DDD, character devices), only for a caller polkit
//    allows (org.ferrix.lockers.usb: the person at the computer).
// 2. Turns hardware access for Linux boxes on or off for the computer
//    (SetBoxDevices): the flag /etc/ferrix/devboards, without which
//    70-ferrix-devboards.rules gives nobody debug probes, JTAG cables or USB
//    serial ports. polkit org.ferrix.lockers.devboards (the person at the
//    computer), or org.ferrix.lockers.devboards-admin (an administrator)
//    to turn it on at the Strict level. The flag's path unit then runs
//    `ferrix-vm-usb --apply-devboards` (ferrix-devboards-apply.service):
//    devices plugged in now get their access again or lose it.
//
// Nothing else. Started by D-Bus when asked; quits after a minute idle.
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
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>

#include <fcntl.h>
#include <functional>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/xattr.h>
#include <unistd.h>

namespace
{
const QString kFlag = QStringLiteral("/etc/ferrix/devboards");

// Asks polkit whether the caller of msg may do action (interaction allowed:
// the shell's own password card), then runs done(allowed)
void checkAuthorization(QObject *ctx, const QDBusConnection &conn, const QDBusMessage &msg, const QString &action, std::function<void(bool)> done)
{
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
    call << QVariant::fromValue(subject) << action << QVariant::fromValue(details) << uint(1) << QString();
    auto *w = new QDBusPendingCallWatcher(conn.asyncCall(call, 2 * 60 * 1000), ctx);
    QObject::connect(w, &QDBusPendingCallWatcher::finished, ctx, [done](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        bool ok = false;
        const QDBusMessage reply = w->reply();
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
            arg.beginStructure();
            arg >> ok;
            arg.endStructure();
        }
        done(ok);
    });
}

QString securityLevel()
{
    QFile f(QStringLiteral("/var/lib/ferrix-security/state.json"));
    if (!f.open(QIODevice::ReadOnly)) return QStringLiteral("standard");
    return QJsonDocument::fromJson(f.readAll()).object().value(QLatin1String("level")).toString(QStringLiteral("standard"));
}

// The udev database's properties of a device file ("E:KEY=VALUE" lines)
QHash<QString, QString> udevProperties(const QString &devNumbers)
{
    QHash<QString, QString> props;
    QFile f(QStringLiteral("/run/udev/data/c") + devNumbers);
    if (!f.open(QIODevice::ReadOnly)) return props;
    for (const QByteArray &l : f.readAll().split('\n'))
        if (l.startsWith("E:")) {
            const int eq = l.indexOf('=');
            if (eq > 2) props.insert(QString::fromUtf8(l.mid(2, eq - 2)), QString::fromUtf8(l.mid(eq + 1)));
        }
    return props;
}

// --apply-devboards (ferrix-devboards-apply.service, after the flag changed):
// without the flag, the ACLs the person got on Ferrix's devices go at once;
// then udev looks at those devices again, so with the flag they get theirs
int applyDevboards()
{
    const bool on = QFile::exists(kFlag);
    int stripped = 0;
    if (!on) {
        for (const QString &cls : {QStringLiteral("/sys/class/tty"), QStringLiteral("/sys/class/hidraw"), QStringLiteral("/sys/bus/usb/devices")}) {
            for (const QFileInfo &fi : QDir(cls).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                QFile dev(fi.filePath() + QStringLiteral("/dev")), uevent(fi.filePath() + QStringLiteral("/uevent"));
                if (!dev.open(QIODevice::ReadOnly) || !uevent.open(QIODevice::ReadOnly)) continue;
                const QString numbers = QString::fromLatin1(dev.readAll()).trimmed();
                if (udevProperties(numbers).value(QStringLiteral("FERRIX_BOX_DEVICE")).isEmpty()) continue;
                QString name;
                for (const QByteArray &l : uevent.readAll().split('\n'))
                    if (l.startsWith("DEVNAME=")) name = QString::fromUtf8(l.mid(8));
                if (name.isEmpty() || name.contains(QLatin1String(".."))) continue;
                const QString path = QStringLiteral("/dev/") + name;
                struct stat st {};
                if (lstat(path.toLocal8Bit().constData(), &st) != 0 || !S_ISCHR(st.st_mode)) continue;
                // Removing the access list leaves the file's own mode (root's)
                if (removexattr(path.toLocal8Bit().constData(), "system.posix_acl_access") == 0) ++stripped;
            }
        }
    }
    QProcess p;
    p.start(QStringLiteral("udevadm"), {QStringLiteral("trigger"), QStringLiteral("--action=change"), QStringLiteral("--property-match=FERRIX_BOX_DEVICE=?*")});
    p.waitForFinished(30000);
    qInfo("Hardware access for Linux boxes is %s%s", on ? "on" : "off",
          on ? "" : qPrintable(QStringLiteral(" (access taken from %1 device file(s) plugged in now)").arg(stripped)));
    return p.exitCode();
}
}   // namespace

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
        checkAuthorization(this, conn, msg, QStringLiteral("org.ferrix.lockers.usb"), [msg, conn, path](bool ok) mutable {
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

    // Hardware access for Linux boxes on this computer (the flag the udev
    // rules test). Turning it on at Strict takes an administrator.
    void SetBoxDevices(bool on)
    {
        idle.start();
        setDelayedReply(true);
        const QDBusMessage msg = message();
        QDBusConnection conn = connection();
        const QString action = on && securityLevel() == QLatin1String("strict") ? QStringLiteral("org.ferrix.lockers.devboards-admin")
                                                                               : QStringLiteral("org.ferrix.lockers.devboards");
        checkAuthorization(this, conn, msg, action, [msg, conn, on](bool ok) mutable {
            if (!ok) {
                conn.send(msg.createErrorReply(QDBusError::AccessDenied, on ? QStringLiteral("Hardware access for Linux boxes wasn't turned on.")
                                                                            : QStringLiteral("Only the person at this computer can turn it off.")));
                return;
            }
            bool done = true;
            if (on) {
                QSaveFile f(kFlag);
                done = f.open(QIODevice::WriteOnly);
                if (done) {
                    f.write(QStringLiteral("# Ferrix: the person at the computer may use debug probes, JTAG cables and USB serial ports\n"
                                           "# (70-ferrix-devboards.rules), and Lockers passes them into Linux boxes that have\n"
                                           "# the \"USB and serial devices\" switch on. Delete this file to turn it off for everyone.\n"
                                           "since=%1\n").arg(QDateTime::currentDateTimeUtc().toString(Qt::ISODate)).toUtf8());
                    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther);
                    done = f.commit();
                }
            } else if (QFile::exists(kFlag)) {
                done = QFile::remove(kFlag);
            }
            conn.send(done ? msg.createReply() : msg.createErrorReply(QDBusError::Failed, QStringLiteral("Couldn't change %1.").arg(kFlag)));
        });
    }

    bool BoxDevices() const { return QFile::exists(kFlag); }
};

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    if (app.arguments().contains(QStringLiteral("--apply-devboards"))) return applyDevboards();
    QDBusConnection bus = QDBusConnection::systemBus();
    VmUsb object;
    if (!bus.registerObject(QStringLiteral("/org/ferrix/VmUsb"), &object, QDBusConnection::ExportAllSlots)
        || !bus.registerService(QStringLiteral("org.ferrix.VmUsb")))
        return 1;
    return app.exec();
}

#include "vmusb.moc"
