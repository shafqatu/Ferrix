#include "welcome.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFont>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QPainter>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimeZone>
#include <QTimer>

#include <grp.h>
#include <unistd.h>
#include <pwd.h>

using Interfaces = QMap<QString, QVariantMap>;
using ManagedObjects = QMap<QDBusObjectPath, Interfaces>;
Q_DECLARE_METATYPE(Interfaces)
Q_DECLARE_METATYPE(ManagedObjects)

namespace {
const QString kHelper = QStringLiteral("/usr/libexec/ferrix/ferrix-welcome-helper");
const QString kUDisks = QStringLiteral("org.freedesktop.UDisks2");
// systemd's recovery keys are made of these letters (they read the same on every keyboard layout)
const QString kKeyLetters = QStringLiteral("cbdefghijklnrtuv");
bool s_demo = false;
QString s_step, s_disk;
QSize s_size;

QString stateDir()
{
    const QString run = qEnvironmentVariable("XDG_RUNTIME_DIR");
    return (run.isEmpty() ? QDir::tempPath() : run) + QStringLiteral("/ferrix-welcome");
}

QString readFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly | QIODevice::Text) ? QString::fromUtf8(f.read(65536)).trimmed() : QString();
}

// The last thing a helper said, for the page (pkexec's own exits in words)
QString why(QProcess *p, int code)
{
    const QStringList lines = QString::fromUtf8(p->readAllStandardError()).trimmed().split('\n');
    if (code == 126 || code == 127) return QObject::tr("Welcome isn’t allowed to set up this computer (polkit said no).");
    return lines.isEmpty() || lines.last().isEmpty() ? QObject::tr("Something went wrong (%1).").arg(code) : lines.last();
}

QStringList mountPoints(const QVariant &v)
{
    QStringList out;
    QList<QByteArray> raw;
    if (v.canConvert<QDBusArgument>()) {
        const QDBusArgument arg = v.value<QDBusArgument>();
        arg.beginArray();
        while (!arg.atEnd()) { QByteArray b; arg >> b; raw << b; }
        arg.endArray();
    } else {
        raw = v.value<QList<QByteArray>>();
    }
    for (const QByteArray &b : raw) out << QString::fromLocal8Bit(b.constData());   // NUL-terminated
    return out;
}

QString sizeText(qulonglong bytes)
{
    if (bytes >= 1000000000ULL) return QObject::tr("%1 GB").arg(qRound(bytes / 1e9));
    return QObject::tr("%1 MB").arg(qRound(bytes / 1e6));
}
}   // namespace

void Welcome::configure(bool demo, const QString &step, const QString &disk, const QSize &size)
{
    s_demo = demo;
    s_step = step;
    s_disk = disk;
    s_size = size;
}

Welcome::Welcome(QObject *parent) : QObject(parent)
{
    qDBusRegisterMetaType<Interfaces>();
    qDBusRegisterMetaType<ManagedObjects>();
    readFacts();
    // Ferrix for Mac: the Mac's language, keyboard and time zone, to start from
    if (QFileInfo::exists(QStringLiteral("/run/ferrix-mac"))) {
        m_macWatch = new QFileSystemWatcher({QStringLiteral("/run/ferrix-mac")}, this);
        connect(m_macWatch, &QFileSystemWatcher::directoryChanged, this, &Welcome::readMac);
        readMac();
    }
    // Where Welcome was before it started again with a new keyboard (once)
    QFile saved(stateDir() + QStringLiteral("/state.json"));
    if (session() && saved.open(QIODevice::ReadOnly)) {
        m_resumed = QJsonDocument::fromJson(saved.readAll()).object().toVariantMap();
        saved.remove();
    }
    refreshDisk();
}

bool Welcome::demo() const { return s_demo; }
QString Welcome::startStep() const { return s_step; }
QSize Welcome::size() const { return s_size; }
bool Welcome::session() const { return !s_demo && qEnvironmentVariableIsSet("GREETD_SOCK"); }

QVariantMap Welcome::keyboardNow() const
{
    const QString layout = qEnvironmentVariable("XKB_DEFAULT_LAYOUT");
    return {{"layout", layout.isEmpty() ? QStringLiteral("us") : layout}, {"variant", qEnvironmentVariable("XKB_DEFAULT_VARIANT")}};
}

void Welcome::readMac()
{
    const QVariantMap m = QJsonDocument::fromJson(readFile(QStringLiteral("/run/ferrix-mac/host.json")).toUtf8()).object().toVariantMap();
    if (m == m_mac) return;
    m_mac = m;
    emit macChanged();
}

void Welcome::readFacts()
{
    QString version;
    for (const QString &line : readFile(QStringLiteral("/usr/lib/os-release")).split('\n'))
        if (line.startsWith(QLatin1String("IMAGE_VERSION=")) || (version.isEmpty() && line.startsWith(QLatin1String("VERSION_ID="))))
            version = line.section('=', 1).remove('"');
    QString computer = readFile(QStringLiteral("/sys/class/dmi/id/product_name"));
    const QString vendor = readFile(QStringLiteral("/sys/class/dmi/id/sys_vendor"));
    static const QRegularExpression filler(QStringLiteral("^(To be filled|System Product Name|Default string|None|O\\.E\\.M\\.)"),
                                           QRegularExpression::CaseInsensitiveOption);
    if (computer.isEmpty() || filler.match(computer).hasMatch()) computer.clear();
    else if (!vendor.isEmpty() && !filler.match(vendor).hasMatch() && !computer.startsWith(vendor.section(' ', 0, 0)))
        computer = vendor.section(' ', 0, 0) + ' ' + computer;
    if (s_demo) { computer = QStringLiteral("ThinkPad X1 Carbon"); version = QStringLiteral("1.5"); }
    // A development build (its "dev" test account); a release has none, and
    // its unencrypted disk is the USB stick's
    const bool development = !s_demo && QFileInfo::exists(QStringLiteral("/home/dev"));
    m_facts = {{"computer", computer}, {"version", version}, {"development", development}};
}

QProcess *Welcome::helper(const QStringList &args)
{
    auto *p = new QProcess(this);
    p->setProcessChannelMode(QProcess::SeparateChannels);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.remove(QStringLiteral("SHELL"));   // pkexec refuses a SHELL that isn't in /etc/shells
    p->setProcessEnvironment(env);
    const QString custom = qEnvironmentVariable("FERRIX_WELCOME_HELPER");
    if (!custom.isEmpty()) { p->setProgram(custom); p->setArguments(args); }
    else { p->setProgram(QStringLiteral("pkexec")); p->setArguments(QStringList{kHelper} + args); }
    return p;
}

// ---- the disk ------------------------------------------------------------------

void Welcome::refreshDisk()
{
    if (s_demo) {
        // --disk plain: not encrypted; nochip: encrypted, no security chip (the start-up password)
        const bool plain = s_disk == QLatin1String("plain"), noChip = s_disk == QLatin1String("nochip");
        m_disk = {{"known", true}, {"encrypted", !plain}, {"tpm", !plain && !noChip}, {"chip", !plain && !noChip},
                  {"hasPin", false}, {"hasPassword", false}, {"emptyKey", noChip}, {"hasRecoveryKey", false}, {"error", QString()}};
        emit diskChanged();
        return;
    }
    QProcess *p = helper({QStringLiteral("disk-status")});
    connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus st) {
        const QJsonObject o = QJsonDocument::fromJson(p->readAllStandardOutput()).object();
        if (st == QProcess::NormalExit && code == 0 && !o.isEmpty()) {
            m_disk = o.toVariantMap();
            m_disk.insert("known", true);
            m_disk.insert("error", QString());
        } else {
            // Not known: Welcome goes on as for a disk without encryption, and says so
            m_disk = {{"known", false}, {"encrypted", false}, {"tpm", false}, {"chip", false}, {"hasPin", false}, {"hasRecoveryKey", false},
                      {"error", why(p, st == QProcess::NormalExit ? code : -1)}};
        }
        p->deleteLater();
        emit diskChanged();
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        m_disk = {{"known", false}, {"encrypted", false}, {"tpm", false}, {"chip", false}, {"hasPin", false}, {"hasRecoveryKey", false},
                  {"error", tr("The disk couldn’t be checked: pkexec isn’t there.")}};
        p->deleteLater();
        emit diskChanged();
    });
    p->start();
}

void Welcome::makeRecoveryKey()
{
    if (m_keyBusy) return;
    m_keyBusy = true;
    m_keyError.clear();
    emit keyChanged();
    if (s_demo) {
        // Made up here, in systemd's letters: nothing real is enrolled
        QTimer::singleShot(400, this, [this] {
            QStringList groups;
            auto *rng = QRandomGenerator::global();
            for (int g = 0; g < 8; ++g) {
                QString s;
                for (int i = 0; i < 8; ++i) s += kKeyLetters.at(int(rng->bounded(kKeyLetters.size())));
                groups << s;
            }
            m_key = groups.join('-');
            m_keyBusy = false;
            emit keyChanged();
        });
        return;
    }
    QProcess *p = helper({QStringLiteral("make-recovery-key")});
    connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus st) {
        static const QRegularExpression shape(QStringLiteral("^([cbdefghijklnrtuv]{8}-){7}[cbdefghijklnrtuv]{8}$"));
        const QString out = QString::fromUtf8(p->readAllStandardOutput()).trimmed().section('\n', -1);
        m_keyBusy = false;
        if (st == QProcess::NormalExit && code == 0 && shape.match(out).hasMatch()) m_key = out;
        else m_keyError = why(p, st == QProcess::NormalExit ? code : -1);
        p->deleteLater();
        emit keyChanged();
    });
    p->start();
}

// ---- USB sticks, for the recovery key ---------------------------------------------

void Welcome::refreshSticks()
{
    if (s_demo) {
        m_sticks = {QVariantMap{{"id", "demo"}, {"label", QStringLiteral("SanDisk Ultra")}, {"size", tr("32 GB")}}};
        emit sticksChanged();
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(kUDisks, QStringLiteral("/org/freedesktop/UDisks2"),
                                                       QStringLiteral("org.freedesktop.DBus.ObjectManager"), QStringLiteral("GetManagedObjects"));
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call, 10000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        QDBusPendingReply<ManagedObjects> reply = *w;
        QVariantList out;
        if (!reply.isError()) {
            const ManagedObjects objects = reply.value();
            for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
                const Interfaces &ifs = it.value();
                if (!ifs.contains(kUDisks + ".Filesystem") || !ifs.contains(kUDisks + ".Block")) continue;
                const QVariantMap block = ifs.value(kUDisks + ".Block");
                if (block.value("HintIgnore").toBool() || block.value("HintSystem").toBool()) continue;
                const QDBusObjectPath drivePath = qvariant_cast<QDBusObjectPath>(block.value("Drive"));
                const QVariantMap drive = objects.value(drivePath).value(kUDisks + ".Drive");
                if (!drive.value("Removable").toBool() && drive.value("ConnectionBus").toString() != QLatin1String("usb")) continue;
                QString label = block.value("IdLabel").toString();
                if (label.isEmpty()) label = (drive.value("Vendor").toString() + ' ' + drive.value("Model").toString()).simplified();
                if (label.isEmpty()) label = tr("USB stick");
                out << QVariantMap{{"id", it.key().path()}, {"label", label}, {"size", sizeText(block.value("Size").toULongLong())}};
            }
        }
        m_sticks = out;
        emit sticksChanged();
    });
}

void Welcome::saveKeyToStick(const QString &id)
{
    if (m_key.isEmpty() || m_stickState == QLatin1String("saving")) return;
    m_stickState = QStringLiteral("saving");
    m_stickMessage.clear();
    emit sticksChanged();
    if (s_demo) {
        QTimer::singleShot(700, this, [this] {
            m_stickState = QStringLiteral("saved");
            m_stickMessage = tr("Saved on SanDisk Ultra as “Ferrix recovery key.txt”. You can take the stick out.");
            emit sticksChanged();
        });
        return;
    }
    QString label;
    for (const QVariant &s : std::as_const(m_sticks))
        if (s.toMap().value("id").toString() == id) label = s.toMap().value("label").toString();
    auto fail = [this](const QString &text) {
        m_stickState = QStringLiteral("error");
        m_stickMessage = text;
        emit sticksChanged();
    };
    // Mounted already? Else mount it (UDisks: the person at the computer may)
    QDBusMessage get = QDBusMessage::createMethodCall(kUDisks, id, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    get << kUDisks + ".Filesystem" << QStringLiteral("MountPoints");
    const QDBusMessage got = QDBusConnection::systemBus().call(get, QDBus::Block, 5000);
    QStringList points;
    if (got.type() == QDBusMessage::ReplyMessage && !got.arguments().isEmpty())
        points = mountPoints(got.arguments().first().value<QDBusVariant>().variant());
    const bool mountedHere = points.isEmpty();

    auto write = [this, id, label, mountedHere, fail](const QString &where) {
        const QDate today = QDate::currentDate();
        QString name = QStringLiteral("Ferrix recovery key.txt");
        for (int n = 2; QFile::exists(where + '/' + name) && n < 100; ++n) name = QStringLiteral("Ferrix recovery key (%1).txt").arg(n);
        const QString computer = m_facts.value("computer").toString();
        const QString text = tr("Ferrix recovery key\n%1, made on %2\n\n%3\n\n"
                                "Type it when Ferrix asks for the recovery key: after a repair, when the security chip\n"
                                "can't unlock the disk, or to copy your files off with the USB stick's Repair.\n"
                                "Keep it away from the computer itself.\n")
                                 .arg(computer.isEmpty() ? tr("This computer") : computer, QLocale().toString(today, QLocale::LongFormat), m_key);
        QSaveFile f(where + '/' + name);
        if (!f.open(QIODevice::WriteOnly) || f.write(text.toUtf8()) < 0 || !f.commit()) {
            fail(tr("The stick couldn’t be written to. Try another, or write the key down."));
            return;
        }
        ::sync();
        m_stickState = QStringLiteral("saved");
        m_stickMessage = tr("Saved on %1 as “%2”. You can take the stick out.").arg(label, name);
        emit sticksChanged();
        // Put away again if Welcome got it out
        if (mountedHere) {
            QDBusMessage um = QDBusMessage::createMethodCall(kUDisks, id, kUDisks + ".Filesystem", QStringLiteral("Unmount"));
            um << QVariantMap{};
            QDBusConnection::systemBus().asyncCall(um, 20000);
        }
    };
    if (!points.isEmpty()) { write(points.first()); return; }
    QDBusMessage mount = QDBusMessage::createMethodCall(kUDisks, id, kUDisks + ".Filesystem", QStringLiteral("Mount"));
    mount << QVariantMap{};
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(mount, 30000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, write, fail] {
        w->deleteLater();
        QDBusPendingReply<QString> r = *w;
        if (r.isError()) fail(QObject::tr("The stick couldn’t be opened: %1").arg(r.error().message()));
        else write(r.value());
    });
}

// ---- account names and formats ------------------------------------------------------

QString Welcome::userNameFor(const QString &fullName) const
{
    // The first name, in plain letters: "Zoë" → "zoe"
    QString first = fullName.trimmed().section(' ', 0, 0).normalized(QString::NormalizationForm_KD).toLower();
    QString out;
    for (const QChar ch : std::as_const(first))
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_') out += ch;
    while (!out.isEmpty() && !(out.at(0) >= 'a' && out.at(0) <= 'z')) out.remove(0, 1);
    return out.left(31);
}

QString Welcome::checkUserName(const QString &name) const
{
    static const QRegularExpression shape(QStringLiteral("^[a-z][a-z0-9_-]{0,30}$"));
    if (name.isEmpty()) return tr("An account name is needed.");
    if (!shape.match(name).hasMatch()) return tr("Small letters and digits only, starting with a letter.");
    const QByteArray n = name.toUtf8();
    if (getpwnam(n.constData()) || getgrnam(n.constData())) return tr("“%1” is used by the system. Try another.").arg(name);
    return {};
}

QVariantMap Welcome::samplesFor(const QString &locale, const QString &zone) const
{
    const QLocale loc(locale);
    // The time where the person is (the zone chosen), not where this computer thinks it is yet
    const QTimeZone tz(zone.toUtf8());
    const QDateTime now = tz.isValid() ? QDateTime::currentDateTimeUtc().toTimeZone(tz) : QDateTime::currentDateTime();
    return {{"date", loc.toString(now.date(), QLocale::LongFormat)}, {"shortDate", loc.toString(now.date(), QLocale::ShortFormat)},
            {"time", loc.toString(now.time(), QLocale::ShortFormat)}, {"number", loc.toString(1234567.89, 'f', 2)},
            {"money", loc.toCurrencyString(1234.56)}, {"weekStart", loc.dayName(loc.firstDayOfWeek())}};
}

// ---- a new keyboard: Welcome starts again with it ----------------------------------

void Welcome::restartWithKeyboard(const QString &layout, const QString &variant, const QString &step, const QVariantMap &choices)
{
    static const QRegularExpression ok(QStringLiteral("^[A-Za-z0-9_-]{0,32}$"));
    if (!session() || layout.isEmpty() || !ok.match(layout).hasMatch() || !ok.match(variant).hasMatch()) return;
    QDir().mkpath(stateDir());
    QFile::setPermissions(stateDir(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QSaveFile state(stateDir() + QStringLiteral("/state.json"));
    if (state.open(QIODevice::WriteOnly)) {
        state.write(QJsonDocument(QJsonObject{{"step", step}, {"choices", QJsonObject::fromVariantMap(choices)}}).toJson());
        state.commit();
    }
    QSaveFile kb(stateDir() + QStringLiteral("/keyboard"));
    if (kb.open(QIODevice::WriteOnly)) { kb.write((layout + ' ' + variant).trimmed().toUtf8() + '\n'); kb.commit(); }
    QFile restart(stateDir() + QStringLiteral("/restart"));
    restart.open(QIODevice::WriteOnly);
    restart.close();
    // ferrix-welcome-session sees "restart" and starts cage and Welcome again
    QCoreApplication::exit(0);
}

// ---- finishing --------------------------------------------------------------------

void Welcome::setState(const QString &state, const QString &error)
{
    m_state = state;
    m_error = error;
    emit stateChanged();
}

void Welcome::clearError()
{
    if (m_error.isEmpty()) return;
    m_error.clear();
    emit stateChanged();
}

void Welcome::finish(const QVariantMap &choices, const QString &password, const QString &pin)
{
    if (!m_state.isEmpty() && m_state != QLatin1String("ready")) return;
    m_notes.clear();
    // The disk first: the PIN (Strict, on a disk the security chip unlocks) or,
    // on an encrypted disk without the chip, the start-up password, which
    // replaces the empty key it opened with until now (both come as "pin")
    const bool encrypted = m_disk.value("encrypted").toBool(), chip = m_disk.value("chip").toBool();
    const bool needPassword = encrypted && !chip && !pin.isEmpty();
    const bool needPin = needPassword
                      || (choices.value("level").toString() == QLatin1String("strict") && encrypted && chip && !pin.isEmpty());
    if (s_demo) {
        setState(needPin ? QStringLiteral("pin") : QStringLiteral("account"));
        QTimer::singleShot(needPin ? 900 : 10, this, [this] {
            setState(QStringLiteral("account"));
            QTimer::singleShot(1200, this, [this] { setState(QStringLiteral("ready")); });
        });
        return;
    }
    // Set already (the account didn't take and this is Try again): not again;
    // changed since (Back, a new one typed): the one set opens the disk for it
    if (!needPin || pin == m_diskSecret) { finishAccount(choices, password); return; }
    setState(QStringLiteral("pin"));
    QProcess *p = helper({needPassword ? QStringLiteral("set-password") : QStringLiteral("set-pin")});
    const QByteArray input = pin.toUtf8() + '\n' + (m_diskSecret.isEmpty() ? QByteArray() : m_diskSecret.toUtf8() + '\n');
    connect(p, &QProcess::started, p, [p, input] { p->write(input); p->closeWriteChannel(); });
    connect(p, &QProcess::finished, this, [this, p, choices, password, pin, needPassword](int code, QProcess::ExitStatus st) {
        const QString reason = why(p, st == QProcess::NormalExit ? code : -1);
        p->deleteLater();
        if (st != QProcess::NormalExit || code != 0) {
            setState({}, needPassword ? tr("The start-up password wasn’t set: %1").arg(reason) : tr("The PIN wasn’t set: %1").arg(reason));
            return;
        }
        m_diskSecret = pin;
        finishAccount(choices, password);
    });
    p->start();
}

void Welcome::finishAccount(const QVariantMap &choices, const QString &password)
{
    setState(QStringLiteral("account"));
    const QString picture = drawPicture(choices);
    auto line = [](const QString &key, const QVariant &v) {
        return key + '=' + v.toString().remove('\n').remove('\r') + '\n';
    };
    QString input;
    input += line("user", choices.value("userName"));
    input += line("fullname", choices.value("fullName"));
    input += line("language", choices.value("language"));
    input += line("formats", choices.value("formats"));
    input += line("keyboard", choices.value("keyboard"));
    input += line("variant", choices.value("variant"));
    input += line("timezone", choices.value("timeZone"));
    input += line("level", choices.value("level"));
    input += line("theme", choices.value("theme"));
    input += line("dark", choices.value("dark").toBool() ? "yes" : "no");
    input += line("accent", choices.value("accent"));
    input += line("camera", choices.value("camera").toBool() ? "on" : "off");
    input += line("mic", choices.value("mic").toBool() ? "on" : "off");
    // Firmware updates: daily (picked), manual or never (ferrix-firmware-helper set-check)
    input += line("firmware", choices.value("firmware").toString().isEmpty() ? QStringLiteral("daily") : choices.value("firmware").toString());
    // The assistant: on, and its model downloads after setup (Ferrix's AI service)
    input += line("ai", choices.value("ai").toBool() ? "on" : "off");
    if (choices.value("ai").toBool()) input += line("aimodel", choices.value("aiModel"));
    input += line("picture", picture);
    input += QStringLiteral("password=") + password + '\n';

    QProcess *p = helper({QStringLiteral("finish")});
    const QByteArray bytes = input.toUtf8();
    connect(p, &QProcess::started, p, [p, bytes] { p->write(bytes); p->closeWriteChannel(); });
    connect(p, &QProcess::finished, this, [this, p, picture](int code, QProcess::ExitStatus st) {
        QFile::remove(picture);
        const QString reason = why(p, st == QProcess::NormalExit ? code : -1);
        for (const QString &l : QString::fromUtf8(p->readAllStandardOutput()).split('\n'))
            if (l.startsWith(QLatin1String("note: "))) m_notes << l.mid(6);
        p->deleteLater();
        if (st != QProcess::NormalExit || code != 0) { setState({}, tr("Your account wasn’t made: %1").arg(reason)); return; }
        setState(QStringLiteral("ready"));
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        p->deleteLater();
        setState({}, tr("Your account wasn’t made: pkexec isn’t there."));
    });
    p->start();
}

// The picture on the login screen: the initials on the chosen colour, round,
// 256 px, as Control Panel › Users keeps pictures (/var/lib/ferrix/users)
QString Welcome::drawPicture(const QVariantMap &choices) const
{
    const QString initials = choices.value("initials").toString();
    const QColor colour(choices.value("pictureColor").toString());
    if (initials.isEmpty() || !colour.isValid()) return {};
    QImage img(256, 256, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(colour);
    p.drawEllipse(QRectF(0, 0, 256, 256));
    QFont f(QStringLiteral("Inter"));
    f.setPixelSize(initials.size() > 1 ? 96 : 112);
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    p.setPen(QColor(choices.value("pictureInk", "#FFFFFF").toString()));
    p.drawText(QRectF(0, 0, 256, 256), Qt::AlignCenter, initials);
    p.end();
    QDir().mkpath(stateDir());
    const QString path = stateDir() + QStringLiteral("/picture.png");
    return img.save(path, "PNG") ? path : QString();
}

void Welcome::restart()
{
    if (!s_demo) QProcess::startDetached(QStringLiteral("systemctl"), {QStringLiteral("reboot")});
}

void Welcome::powerOff()
{
    if (!s_demo) QProcess::startDetached(QStringLiteral("systemctl"), {QStringLiteral("poweroff")});
}
