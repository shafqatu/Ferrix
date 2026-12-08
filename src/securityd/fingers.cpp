// SPDX-License-Identifier: GPL-3.0-or-later
#include "fingers.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QSet>

namespace {
const QString kService = QStringLiteral("net.reactivated.Fprint");
const QString kManager = QStringLiteral("/net/reactivated/Fprint/Manager");
const QString kManagerIface = QStringLiteral("net.reactivated.Fprint.Manager");
const QString kDeviceIface = QStringLiteral("net.reactivated.Fprint.Device");
// libfprint's own list of the USB readers it drives, and of known ones it doesn't
const QString kHwdb = QStringLiteral("/usr/lib/udev/hwdb.d/60-autosuspend-libfprint-2.hwdb");

QByteArray readSmall(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll().trimmed() : QByteArray();
}

// "06cb:00f0" → supported (true) or known and unsupported (false), from libfprint's hwdb
QHash<QString, bool> knownReaders()
{
    static QHash<QString, bool> known;
    if (!known.isEmpty()) return known;
    QFile f(kHwdb);
    if (!f.open(QIODevice::ReadOnly)) return known;
    bool supported = true;
    static const QRegularExpression id(QStringLiteral("^usb:v([0-9A-Fa-f]{4})p([0-9A-Fa-f]{4})"));
    for (const QByteArray &raw : f.readAll().split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.startsWith(QLatin1String("# Known unsupported"))) supported = false;
        else if (line.startsWith(QLatin1String("# Supported by"))) supported = true;
        const auto m = id.match(line);
        if (m.hasMatch()) known.insert((m.captured(1) + u':' + m.captured(2)).toLower(), supported);
    }
    return known;
}
}   // namespace

FingerMethod::FingerMethod(QObject *parent) : QuickMethod(parent) {}

const QStringList &FingerMethod::fingerNames()
{
    static const QStringList names{
        QStringLiteral("left-little-finger"), QStringLiteral("left-ring-finger"), QStringLiteral("left-middle-finger"),
        QStringLiteral("left-index-finger"), QStringLiteral("left-thumb"), QStringLiteral("right-thumb"),
        QStringLiteral("right-index-finger"), QStringLiteral("right-middle-finger"), QStringLiteral("right-ring-finger"),
        QStringLiteral("right-little-finger")};
    return names;
}

QString FingerMethod::unavailable(const QString &user) const
{
    // Not "reader": that word means "a different reader than the one used with
    // the password last time" to the login and lock screens and Control Panel
    // (they say so); with no reader at all they say nothing
    if (!m_reader.present) return QStringLiteral("no-reader");
    if (m_enrolling) return QStringLiteral("busy");
    if (m_enrolled.value(user).isEmpty()) return QStringLiteral("none");
    return {};
}

// The USB readers plugged in, by their ids: libfprint's supported ones, and
// known unsupported ones (shown as "Not supported yet" in Hardware)
QString FingerMethod::usbIds() const
{
    const QHash<QString, bool> known = knownReaders();
    QStringList found;
    const QDir usb(QStringLiteral("/sys/bus/usb/devices"));
    for (const QString &d : usb.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString id = QString::fromLatin1(readSmall(usb.filePath(d + QStringLiteral("/idVendor"))) + ':'
                                               + readSmall(usb.filePath(d + QStringLiteral("/idProduct")))).toLower();
        if (id.size() == 9 && known.contains(id)) found << (known.value(id) ? id : id + QStringLiteral(" unsupported"));
    }
    found.sort();
    return found.join(u',');
}

QDBusPendingCall FingerMethod::call(const QString &method, const QVariantList &args)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kService, m_device, kDeviceIface, method);
    m.setArguments(args);
    return QDBusConnection::systemBus().asyncCall(m, 20000);
}

void FingerMethod::after(const QDBusPendingCall &c, std::function<void(bool, const QString &)> then)
{
    auto *w = new QDBusPendingCallWatcher(c, this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [then](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusMessage r = w->reply();
        then(r.type() != QDBusMessage::ErrorMessage, r.errorName());
    });
}

void FingerMethod::connectDevice(const QString &path)
{
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!m_device.isEmpty() && m_device != path) {
        bus.disconnect(kService, m_device, kDeviceIface, QStringLiteral("VerifyStatus"), this, SLOT(verifyStatus(QString,bool)));
        bus.disconnect(kService, m_device, kDeviceIface, QStringLiteral("EnrollStatus"), this, SLOT(enrollStatus(QString,bool)));
    }
    if (path.isEmpty() || path == m_device) { m_device = path; return; }
    m_device = path;
    bus.connect(kService, m_device, kDeviceIface, QStringLiteral("VerifyStatus"), this, SLOT(verifyStatus(QString,bool)));
    bus.connect(kService, m_device, kDeviceIface, QStringLiteral("EnrollStatus"), this, SLOT(enrollStatus(QString,bool)));
}

void FingerMethod::refresh(std::function<void()> done)
{
    // Asking fprintd starts it (D-Bus activation); it quits by itself when idle
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kManager, kManagerIface, QStringLiteral("GetDefaultDevice"));
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 10000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, done](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusMessage r = w->reply();
        const QString before = m_hardware;
        if (r.type() == QDBusMessage::ErrorMessage || r.arguments().isEmpty()) {
            // No reader (net.reactivated.Fprint.Error.NoSuchDevice), or no fprintd
            m_reader = Reader{};
            m_reader.ids = usbIds();
            m_hardware.clear();
            connectDevice({});
            if (before != m_hardware) emit changed({});
            if (done) done();
            return;
        }
        connectDevice(r.arguments().first().value<QDBusObjectPath>().path());
        QDBusMessage get = QDBusMessage::createMethodCall(kService, m_device, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("GetAll"));
        get << kDeviceIface;
        auto *pw = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(get, 10000), this);
        connect(pw, &QDBusPendingCallWatcher::finished, this, [this, done, before](QDBusPendingCallWatcher *pw) {
            pw->deleteLater();
            const QDBusPendingReply<QVariantMap> props = *pw;
            Reader rd;
            rd.present = !props.isError();
            if (rd.present) {
                const QVariantMap p = props.value();
                rd.name = p.value(QStringLiteral("name")).toString();
                rd.scanType = p.value(QStringLiteral("scan-type")).toString();
                rd.stages = p.value(QStringLiteral("num-enroll-stages")).toInt();
            }
            rd.ids = usbIds();
            // Match-on-chip drivers in libfprint 1.94 (synaptics, goodixmoc,
            // elanmoc, fpcmoc, focaltech_moc, egismoc, realtek): fprintd doesn't
            // say which driver, so by the reader's USB maker
            static const QStringList onChipMakers{QStringLiteral("06cb:"), QStringLiteral("27c6:"), QStringLiteral("10a5:"),
                                                  QStringLiteral("2808:"), QStringLiteral("1c7a:"), QStringLiteral("0bda:")};
            for (const QString &maker : onChipMakers)
                if (rd.ids.contains(maker)) rd.onChip = true;
            m_reader = rd;
            // What identifies it: fprintd's name and the USB ids (a virtual
            // reader for tests has a name only)
            m_hardware = rd.present ? rd.name + u'|' + rd.ids : QString();
            if (before != m_hardware) emit changed({});
            if (done) done();
        });
    });
}

void FingerMethod::readEnrolled(const QString &user, std::function<void()> done)
{
    if (m_device.isEmpty()) {
        m_enrolled.remove(user);
        if (done) done();
        return;
    }
    auto *w = new QDBusPendingCallWatcher(call(QStringLiteral("ListEnrolledFingers"), {user}), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, user, done](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<QStringList> r = *w;
        // NoEnrolledPrints is an error in fprintd: none
        if (r.isError()) m_enrolled.remove(user);
        else m_enrolled.insert(user, r.value());
        if (done) done();
    });
}

void FingerMethod::claim(const QString &user, std::function<void(bool, const QString &)> then)
{
    if (m_claimed && m_user == user) { then(true, {}); return; }
    auto go = [this, user, then] {
        after(call(QStringLiteral("Claim"), {user}), [this, user, then](bool ok, const QString &err) {
            m_claimed = ok;
            m_user = ok ? user : QString();
            then(ok, err);
        });
    };
    if (m_claimed) {
        after(call(QStringLiteral("Release")), [this, go](bool, const QString &) { m_claimed = false; go(); });
        return;
    }
    go();
}

void FingerMethod::release()
{
    if (!m_claimed) return;
    m_claimed = false;
    m_user.clear();
    call(QStringLiteral("Release"));
}

void FingerMethod::start(const QString &user)
{
    const quint64 gen = ++m_generation;
    if (m_enrolling) { emit failed(QStringLiteral("busy")); return; }
    m_op = Op::Verify;
    refresh([this, gen, user] {
        if (gen != m_generation) return;
        if (!m_reader.present) { m_op = Op::None; emit failed(QStringLiteral("reader")); return; }
        claim(user, [this, gen](bool ok, const QString &err) {
            if (gen != m_generation) return;
            if (!ok) {
                m_op = Op::None;
                emit failed(err.endsWith(QLatin1String("AlreadyInUse")) ? QStringLiteral("busy") : QStringLiteral("error"));
                return;
            }
            verifyStart();
        });
    });
}

void FingerMethod::verifyStart()
{
    const quint64 gen = m_generation;
    after(call(QStringLiteral("VerifyStart"), {QStringLiteral("any")}), [this, gen](bool ok, const QString &err) {
        if (gen != m_generation) return;
        if (ok) return;
        m_op = Op::None;
        release();
        emit failed(err.endsWith(QLatin1String("NoEnrolledPrints")) ? QStringLiteral("none") : QStringLiteral("error"));
    });
}

void FingerMethod::stop()
{
    ++m_generation;
    if (m_op == Op::Verify && m_claimed) {
        m_op = Op::None;
        after(call(QStringLiteral("VerifyStop")), [this](bool, const QString &) {
            if (m_op == Op::None) release();
        });
        return;
    }
    m_op = Op::None;
    if (!m_enrolling) release();
}

void FingerMethod::verifyStatus(const QString &result, bool done)
{
    if (m_op != Op::Verify) return;
    if (!done) {
        // verify-retry-scan, verify-swipe-too-short, verify-finger-not-centered,
        // verify-remove-and-retry: not an answer, and not a miss
        emit progress(QStringLiteral("retry"));
        return;
    }
    const quint64 gen = ++m_generation;
    m_op = Op::None;
    after(call(QStringLiteral("VerifyStop")), [this, gen, result](bool, const QString &) {
        if (gen == m_generation) release();
        if (result == QLatin1String("verify-match")) emit matched(m_user);
        else if (result == QLatin1String("verify-no-match")) emit missed();
        else if (result == QLatin1String("verify-disconnected")) emit failed(QStringLiteral("reader"));
        else emit failed(QStringLiteral("error"));
    });
}

void FingerMethod::enroll(const QString &user, const QString &finger, Step step)
{
    stop();
    const quint64 gen = ++m_generation;
    m_op = Op::Enroll;
    m_enrolling = true;
    m_step = std::move(step);
    refresh([this, gen, user, finger] {
        if (gen != m_generation) return;
        if (!m_reader.present) { m_enrolling = false; m_op = Op::None; if (m_step) m_step(QStringLiteral("enroll-disconnected"), true); return; }
        claim(user, [this, gen, finger](bool ok, const QString &) {
            if (gen != m_generation) return;
            if (!ok) { m_enrolling = false; m_op = Op::None; if (m_step) m_step(QStringLiteral("enroll-unknown-error"), true); return; }
            after(call(QStringLiteral("EnrollStart"), {finger}), [this, gen](bool ok, const QString &err) {
                if (gen != m_generation || ok) return;
                m_enrolling = false;
                m_op = Op::None;
                release();
                if (m_step) m_step(err.endsWith(QLatin1String("AlreadyInUse")) ? QStringLiteral("enroll-busy") : QStringLiteral("enroll-unknown-error"), true);
            });
        });
    });
}

void FingerMethod::enrollStatus(const QString &result, bool done)
{
    if (m_op != Op::Enroll) return;
    Step step = m_step;
    if (done) {
        const QString user = m_user;
        const quint64 gen = ++m_generation;
        m_op = Op::None;
        after(call(QStringLiteral("EnrollStop")), [this, gen, user, step, result](bool, const QString &) {
            if (gen == m_generation) release();
            m_enrolling = false;
            readEnrolled(user, [this, user, step, result] {
                if (step) step(result, true);
                emit changed(user);
            });
        });
        return;
    }
    if (step) step(result, false);
}

void FingerMethod::enrollStop()
{
    if (m_op != Op::Enroll) { m_enrolling = false; return; }
    ++m_generation;
    m_op = Op::None;
    m_step = nullptr;
    after(call(QStringLiteral("EnrollStop")), [this](bool, const QString &) {
        m_enrolling = false;
        release();
    });
}

void FingerMethod::remove(const QString &user, const QString &finger, std::function<void(bool)> done)
{
    stop();
    const quint64 gen = ++m_generation;
    m_op = Op::Remove;
    refresh([this, gen, user, finger, done] {
        if (gen != m_generation) { done(false); return; }
        if (!m_reader.present) { m_op = Op::None; done(false); return; }
        claim(user, [this, gen, user, finger, done](bool ok, const QString &) {
            if (gen != m_generation || !ok) { m_op = Op::None; done(false); return; }
            const QDBusPendingCall c = finger.isEmpty() ? call(QStringLiteral("DeleteEnrolledFingers2"))
                                                        : call(QStringLiteral("DeleteEnrolledFinger"), {finger});
            after(c, [this, user, done](bool ok, const QString &) {
                m_op = Op::None;
                release();
                readEnrolled(user, [this, user, ok, done] {
                    emit changed(user);
                    done(ok);
                });
            });
        });
    });
}
