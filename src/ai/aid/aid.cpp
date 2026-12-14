// SPDX-License-Identifier: GPL-3.0-or-later
// ferrix-aid: Ferrix's AI service (see aid.h).
#include "aid.h"
#include "engine.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocale>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStorageInfo>
#include <QThread>

#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

// One of a unit's properties for systemd's SetUnitProperties, a(sv)
struct UnitProperty
{
    QString name;
    QDBusVariant value;
};
Q_DECLARE_METATYPE(UnitProperty)
QDBusArgument &operator<<(QDBusArgument &a, const UnitProperty &p)
{
    a.beginStructure();
    a << p.name << p.value;
    a.endStructure();
    return a;
}
const QDBusArgument &operator>>(const QDBusArgument &a, UnitProperty &p)
{
    a.beginStructure();
    a >> p.name >> p.value;
    a.endStructure();
    return a;
}

namespace {
const QString kList = QStringLiteral("/usr/share/ferrix/ai/models.json");
const QString kState = QStringLiteral("/var/lib/ferrix-ai");
const QString kModels = QStringLiteral("/var/lib/ferrix-ai/models");
const QString kLog = QStringLiteral("/var/lib/ferrix-ai/log");
const QString kRun = QStringLiteral("/run/ferrix-ai");
const QString kSock = QStringLiteral("/run/ferrix-ai-engine/engine.sock");
const QString kUnitCpu = QStringLiteral("ferrix-ai-engine.service");
const QString kUnitGpu = QStringLiteral("ferrix-ai-engine-gpu.service");
constexpr qint64 kMaxRequest = 160 * 1024;     // characters in one question, all messages together
const QString kOutOfMemory = QStringLiteral("The AI ran out of memory on this computer and was stopped; try a smaller model or a shorter piece.");
constexpr int kLogDays = 30;

qint64 now() { return QDateTime::currentSecsSinceEpoch(); }
QString today() { return QDate::currentDate().toString(Qt::ISODate); }

QJsonObject readJson(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

bool writeFile(const QString &path, const QByteArray &data, int mode)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(data);
    if (!f.commit()) return false;
    ::chmod(QFile::encodeName(path).constData(), mode);
    return true;
}

QString userName(uint uid)
{
    const passwd *pw = ::getpwuid(uid);
    if (!pw) return QString::number(uid);
    const QString gecos = QString::fromLocal8Bit(pw->pw_gecos).section(QLatin1Char(','), 0, 0);
    return gecos.isEmpty() ? QString::fromLocal8Bit(pw->pw_name) : gecos;
}

QDBusInterface systemd(const QString &path = QStringLiteral("/org/freedesktop/systemd1"),
                       const QString &iface = QStringLiteral("org.freedesktop.systemd1.Manager"))
{
    return QDBusInterface(QStringLiteral("org.freedesktop.systemd1"), path, iface, QDBusConnection::systemBus());
}

// A unit's property (ActiveState, MemoryCurrent…), "" or invalid if it isn't loaded
QVariant unitProperty(const QString &unit, const QString &iface, const QString &name)
{
    QDBusInterface mgr = systemd();
    QDBusReply<QDBusObjectPath> path = mgr.call(QStringLiteral("GetUnit"), unit);
    if (!path.isValid()) return {};
    QDBusInterface props(QStringLiteral("org.freedesktop.systemd1"), path.value().path(), QStringLiteral("org.freedesktop.DBus.Properties"),
                         QDBusConnection::systemBus());
    QDBusReply<QDBusVariant> v = props.call(QStringLiteral("Get"), iface, name);
    return v.isValid() ? v.value().variant() : QVariant();
}

QString firstLine(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll().split('\n').value(0)).trimmed();   // sysfs and /proc: read whole
}

QString chars(qint64 n) { return n == 1 ? QStringLiteral("1 character") : QStringLiteral("%1 characters").arg(n); }
}   // namespace

AiService::AiService(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<UnitProperty>();
    qDBusRegisterMetaType<QList<UnitProperty>>();
    m_engine = new Engine(kSock, this);
    m_idle.setSingleShot(true);
    // Idle long enough: give the memory back
    connect(&m_idle, &QTimer::timeout, this, [this] {
        if (m_queue.isEmpty() && !m_engineUnit.isEmpty()) { stopEngine(); emit Changed(); }
    });
    m_pauseTimer.setSingleShot(true);
    connect(&m_pauseTimer, &QTimer::timeout, this, [this] { Resume(); });
    m_changedSoon.setSingleShot(true);
    m_changedSoon.setInterval(500);
    connect(&m_changedSoon, &QTimer::timeout, this, &AiService::Changed);
    m_meteredTimer.setInterval(30 * 1000);
    connect(&m_meteredTimer, &QTimer::timeout, this, &AiService::checkMetered);
}

bool AiService::start()
{
    QDir().mkpath(kModels);
    QDir().mkpath(kLog);
    ::chmod(QFile::encodeName(kState).constData(), 0755);
    ::chmod(QFile::encodeName(kModels).constData(), 0755);
    ::chmod(QFile::encodeName(kLog).constData(), 0700);
    load();
    scanInstalled();
    prune();
    auto *daily = new QTimer(this);
    daily->setInterval(6 * 3600 * 1000);
    connect(daily, &QTimer::timeout, this, &AiService::prune);
    daily->start();

    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.registerObject(QStringLiteral("/org/ferrix/AI"), this, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals)
        || !bus.registerService(QStringLiteral("org.ferrix.AI"))) {
        qCritical("ferrix-aid: can't take org.ferrix.AI on the system bus: %s", qPrintable(bus.lastError().message()));
        return false;
    }
    // An engine left running by an earlier run of this service: stop it, so
    // what's running always matches what's shown
    stopEngine();
    // A download stopped by a restart goes on
    const QString pending = m_state.value(QLatin1String("downloading")).toString();
    if (!pending.isEmpty()) QTimer::singleShot(5000, this, [this, pending] { startDownload(pending); });
    // Paused for a while: resume when the time comes
    const qint64 until = qint64(m_state.value(QLatin1String("pausedUntil")).toDouble());
    if (until > now()) m_pauseTimer.start(int(qMin<qint64>(until - now(), 24 * 3600) * 1000));
    else if (until > 0) m_state.remove(QStringLiteral("pausedUntil"));
    return true;
}

void AiService::stop()
{
    if (m_reply) m_reply->abort();
    save();
}

// ---- the list, the files and the state ---------------------------------------------------

QJsonArray AiService::catalog() const
{
    static const QJsonArray list = readJson(kList).value(QLatin1String("models")).toArray();
    return list;
}

QJsonObject AiService::model(const QString &id) const
{
    for (const QJsonValue &v : catalog())
        if (v.toObject().value(QLatin1String("id")).toString() == id) return v.toObject();
    return {};
}

bool AiService::installed(const QString &id) const
{
    return m_state.value(QLatin1String("installed")).toObject().contains(id);
}

void AiService::scanInstalled()
{
    // What's really in the folder (a file of the right size; its fingerprint was
    // checked when it arrived, and the folder is root's)
    QJsonObject inst = m_state.value(QLatin1String("installed")).toObject();
    for (const QJsonValue &v : catalog()) {
        const QJsonObject m = v.toObject();
        const QString id = m.value(QLatin1String("id")).toString();
        const QFileInfo fi(kModels + QLatin1Char('/') + m.value(QLatin1String("file")).toString());
        const bool there = fi.isFile() && fi.size() == qint64(m.value(QLatin1String("bytes")).toDouble());
        if (!there) inst.remove(id);
        else if (!inst.contains(id)) inst.insert(id, QJsonObject{{"since", fi.lastModified().date().toString(Qt::ISODate)}});
    }
    m_state.insert(QStringLiteral("installed"), inst);
    if (!inst.contains(m_state.value(QLatin1String("model")).toString())) {
        m_state.remove(QStringLiteral("model"));
        for (const QJsonValue &v : catalog()) {
            const QString id = v.toObject().value(QLatin1String("id")).toString();
            if (inst.contains(id) && fits(v.toObject(), hardware())) m_state.insert(QStringLiteral("model"), id);
        }
        if (m_state.value(QLatin1String("model")).toString().isEmpty() && !inst.isEmpty())
            m_state.insert(QStringLiteral("model"), inst.keys().first());
    }
}

QJsonObject AiService::hardware() const
{
    QJsonObject hw;
    // Memory
    QFile mi(QStringLiteral("/proc/meminfo"));
    // /proc files report a size of 0, so read them whole (atEnd() is true at once)
    if (mi.open(QIODevice::ReadOnly))
        for (const QByteArray &l : mi.readAll().split('\n'))
            if (l.startsWith("MemTotal:")) hw.insert(QStringLiteral("memGB"), qRound(l.simplified().split(' ').value(1).toDouble() / 1024 / 1024 * 10) / 10.0);
    hw.insert(QStringLiteral("cores"), QThread::idealThreadCount());
    // The graphics chip: a real one Vulkan can use (not a virtual machine's)
    QJsonObject gpu{{"name", QString()}, {"driver", QString()}, {"usable", false}};
    const QStringList cards = QDir(QStringLiteral("/sys/class/drm")).entryList({QStringLiteral("card?")}, QDir::Dirs | QDir::System);
    for (const QString &c : cards) {
        const QString dev = QStringLiteral("/sys/class/drm/%1/device").arg(c);
        const QString driver = QFileInfo(dev + QStringLiteral("/driver")).symLinkTarget().section(QLatin1Char('/'), -1);
        if (driver.isEmpty()) continue;
        static const QHash<QString, QString> names{{"amdgpu", "AMD Radeon graphics"}, {"i915", "Intel graphics"}, {"xe", "Intel Arc graphics"},
                                                   {"nouveau", "NVIDIA graphics"}, {"nvidia", "NVIDIA graphics"}, {"msm", "Adreno graphics"},
                                                   {"panfrost", "Mali graphics"}, {"panthor", "Mali graphics"}, {"v3d", "VideoCore graphics"},
                                                   {"asahi", "Apple graphics"}};
        if (!names.contains(driver)) {
            if (gpu.value(QLatin1String("driver")).toString().isEmpty()) {
                gpu.insert(QStringLiteral("driver"), driver);
                gpu.insert(QStringLiteral("name"), driver == QLatin1String("virtio_gpu") || driver == QLatin1String("virtio-pci")
                                                      ? QStringLiteral("Virtual graphics") : driver);
            }
            continue;
        }
        gpu.insert(QStringLiteral("driver"), driver);
        gpu.insert(QStringLiteral("name"), names.value(driver));
        gpu.insert(QStringLiteral("usable"), true);
        const QString vram = firstLine(dev + QStringLiteral("/mem_info_vram_total"));
        if (!vram.isEmpty()) gpu.insert(QStringLiteral("vramGB"), qRound(vram.toDouble() / 1024 / 1024 / 1024 * 10) / 10.0);
        break;
    }
    // The engine can only use it with ggml's Vulkan part in the image
    bool vulkan = false;
    for (const QString &dir : QDir(QStringLiteral("/usr/lib")).entryList({QStringLiteral("*-linux-gnu")}, QDir::Dirs))
        if (QFileInfo::exists(QStringLiteral("/usr/lib/%1/ggml/backends1/libggml-vulkan.so").arg(dir))) vulkan = true;
    if (!vulkan) gpu.insert(QStringLiteral("usable"), false);
    gpu.insert(QStringLiteral("vulkan"), vulkan);
    hw.insert(QStringLiteral("gpu"), gpu);
    return hw;
}

// A model fits when it takes at most half the memory and 1 GB (the rest is
// for Ferrix and the apps), or fits in a graphics card's own memory
bool AiService::fits(const QJsonObject &m, const QJsonObject &hw) const
{
    const double need = m.value(QLatin1String("needGB")).toDouble();
    const double mem = hw.value(QLatin1String("memGB")).toDouble();
    const double vram = hw.value(QLatin1String("gpu")).toObject().value(QLatin1String("vramGB")).toDouble();
    return need <= mem / 2 + 1 || (vram > 0 && need <= vram);
}

// The cleverest model that fits
QString AiService::recommended(const QJsonObject &hw) const
{
    QString best;
    int smart = -1;
    for (const QJsonValue &v : catalog()) {
        const QJsonObject m = v.toObject();
        if (!fits(m, hw)) continue;
        if (m.value(QLatin1String("smart")).toInt() > smart) {
            smart = m.value(QLatin1String("smart")).toInt();
            best = m.value(QLatin1String("id")).toString();
        }
    }
    return best;
}

QString AiService::level() const
{
    return readJson(QStringLiteral("/var/lib/ferrix-security/state.json")).value(QLatin1String("level")).toString(QStringLiteral("standard"));
}

bool AiService::metered() const
{
    return readJson(QStringLiteral("/run/ferrix-net/network.json")).value(QLatin1String("metered")).toBool();
}

void AiService::load()
{
    m_state = readJson(kState + QStringLiteral("/state.json"));
    if (!m_state.contains(QLatin1String("idleMinutes"))) m_state.insert(QStringLiteral("idleMinutes"), 5);
    if (!m_state.contains(QLatin1String("sees")))
        m_state.insert(QStringLiteral("sees"), QJsonObject{{"selection", true}, {"files", true}, {"explain", true}});
    // Ferrix AI inside Ferrix Office (src/office/ai): on whenever the
    // assistant is on, with its own switch; at Strict off until an
    // administrator turns it on there (strictOn)
    QJsonObject sees = m_state.value(QLatin1String("sees")).toObject();
    if (!sees.contains(QLatin1String("office"))) sees.insert(QStringLiteral("office"), true);
    m_state.insert(QStringLiteral("sees"), sees);
    QJsonObject office = m_state.value(QLatin1String("office")).toObject();
    for (const char *k : {"calc", "impress"})
        if (!office.contains(QLatin1String(k))) office.insert(QLatin1String(k), true);
    for (const char *k : {"draftFirst", "strictOn"})
        if (!office.contains(QLatin1String(k))) office.insert(QLatin1String(k), false);
    m_state.insert(QStringLiteral("office"), office);
    if (!m_state.contains(QLatin1String("gpu"))) m_state.insert(QStringLiteral("gpu"), QStringLiteral("auto"));
    m_today = m_state.value(QLatin1String("today")).toObject();
}

void AiService::save()
{
    m_state.insert(QStringLiteral("today"), m_today);
    writeFile(kState + QStringLiteral("/state.json"), QJsonDocument(m_state).toJson(QJsonDocument::Indented), 0644);
    // The start-up unit (ferrix-aid-resume.service) wakes the service when a download waits
    if (m_state.value(QLatin1String("downloading")).toString().isEmpty()) QFile::remove(kState + QStringLiteral("/resume"));
    else writeFile(kState + QStringLiteral("/resume"), QByteArray(), 0644);
}

QString AiService::Status()
{
    const QJsonObject hw = hardware();
    const QString rec = recommended(hw);
    const QString active = m_state.value(QLatin1String("model")).toString();
    const QJsonObject inst = m_state.value(QLatin1String("installed")).toObject();
    QJsonArray models;
    qint64 modelBytes = 0;
    for (const QJsonValue &v : catalog()) {
        QJsonObject m = v.toObject();
        const QString id = m.value(QLatin1String("id")).toString();
        const bool have = inst.contains(id);
        if (have) modelBytes += qint64(m.value(QLatin1String("bytes")).toDouble());
        m.insert(QStringLiteral("installed"), have);
        m.insert(QStringLiteral("inUse"), have && id == active);
        m.insert(QStringLiteral("since"), inst.value(id).toObject().value(QLatin1String("since")).toString());
        m.insert(QStringLiteral("fits"), fits(m, hw));
        m.insert(QStringLiteral("recommended"), id == rec);
        models.append(m);
    }
    const qint64 paused = qint64(m_state.value(QLatin1String("pausedUntil")).toDouble());
    const bool on = m_state.value(QLatin1String("on")).toBool();
    QString state = !on ? QStringLiteral("off") : (paused != 0 ? QStringLiteral("paused") : m_phase);
    if (on && active.isEmpty()) state = QStringLiteral("nomodel");
    QJsonObject working;
    if (!m_queue.isEmpty() && m_phase == QLatin1String("working")) {
        const Request &r = m_queue.first();
        working = {{"source", r.req.value(QLatin1String("source")).toString()}, {"kind", r.req.value(QLatin1String("kind")).toString()},
                   {"purpose", r.req.value(QLatin1String("purpose")).toString()}, {"ms", r.clock.elapsed()},
                   {"handed", r.req.value(QLatin1String("handed")).toArray()}, {"task", r.req.value(QLatin1String("task")).toString().left(40)}};
        // Only the asker sees what was handed (Status is for anyone)
        if (calledFromDBus() && callerUid() != r.uid) working.remove(QStringLiteral("handed"));
    }
    QJsonObject engine{{"unit", m_engineUnit}, {"usesGpu", m_engineUnit == kUnitGpu}};
    if (!m_engineUnit.isEmpty()) {
        const qulonglong mem = unitProperty(m_engineUnit, QStringLiteral("org.freedesktop.systemd1.Service"), QStringLiteral("MemoryCurrent")).toULongLong();
        if (mem > 0 && mem < (qulonglong(1) << 50)) engine.insert(QStringLiteral("memMB"), qint64(mem / 1024 / 1024));
    }
    const QStorageInfo disk(kModels);
    QJsonObject dl;
    if (!m_dlState.isEmpty())
        dl = {{"id", m_dlId}, {"state", m_dlState}, {"done", m_dlDone}, {"total", m_dlTotal}, {"rate", m_dlRate}, {"error", m_dlError}};
    QJsonObject today = m_today;
    if (today.value(QLatin1String("date")).toString() != ::today()) today = {{"date", ::today()}, {"answers", 0}, {"ms", 0}, {"hours", QJsonArray()}};
    const QJsonObject o{
        {"present", true}, {"on", on}, {"level", level()}, {"model", active}, {"recommended", rec}, {"state", state},
        {"brokenWhy", m_brokenWhy}, {"pausedUntil", paused}, {"working", working}, {"wallsChecked", m_wallsChecked},
        {"idleMinutes", m_state.value(QLatin1String("idleMinutes")).toInt()}, {"sees", m_state.value(QLatin1String("sees")).toObject()},
        {"gpu", m_state.value(QLatin1String("gpu")).toString()}, {"engine", engine}, {"hardware", hw}, {"models", models},
        {"download", dl}, {"metered", metered()}, {"office", officeStatus()},
        {"disk", QJsonObject{{"modelsBytes", modelBytes}, {"freeBytes", disk.bytesAvailable()}, {"totalBytes", disk.bytesTotal()}}},
        {"today", today}, {"queue", m_queue.size()}};
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

// Ferrix AI in Ferrix Office: its switch and choices, and whether it may
// work now (on, and at Strict only after an administrator turned it on there)
QJsonObject AiService::officeStatus() const
{
    const QJsonObject o = m_state.value(QLatin1String("office")).toObject();
    const bool sw = m_state.value(QLatin1String("sees")).toObject().value(QLatin1String("office")).toBool(true);
    const bool strict = level() == QLatin1String("strict");
    const bool strictOn = o.value(QLatin1String("strictOn")).toBool();
    return {{"switch", sw}, {"on", sw && (!strict || strictOn)}, {"needsAdmin", sw && strict && !strictOn},
            {"draftFirst", strict || o.value(QLatin1String("draftFirst")).toBool()}, {"calc", o.value(QLatin1String("calc")).toBool(true)},
            {"impress", o.value(QLatin1String("impress")).toBool(true)}, {"strictOn", strictOn}};
}

void AiService::SetOffice(const QString &key, bool on)
{
    authorize(QStringLiteral("org.ferrix.ai.use"), [this, key, on] {
        if (key != QLatin1String("draftFirst") && key != QLatin1String("calc") && key != QLatin1String("impress")) return QStringLiteral("Unknown switch.");
        QJsonObject o = m_state.value(QLatin1String("office")).toObject();
        o.insert(key, on);
        m_state.insert(QStringLiteral("office"), o);
        save();
        emit Changed();
        return QString();
    });
}

void AiService::SetOn(bool on)
{
    const QString action = on && level() == QLatin1String("strict") ? QStringLiteral("org.ferrix.ai.admin") : QStringLiteral("org.ferrix.ai.use");
    authorize(action, [this, on] {
        m_state.insert(QStringLiteral("on"), on);
        if (!on) {
            for (const Request &r : std::as_const(m_queue)) fail(r.id, QStringLiteral("The assistant was turned off."));
            m_queue.clear();
            stopEngine();
        }
        logEntry({{"event", on ? QStringLiteral("on") : QStringLiteral("off")}});
        save();
        emit Changed();
        return QString();
    });
}

void AiService::Use(const QString &id)
{
    authorize(QStringLiteral("org.ferrix.ai.use"), [this, id] {
        if (!installed(id)) return QStringLiteral("That model isn't on this computer.");
        if (m_state.value(QLatin1String("model")).toString() == id) return QString();
        m_state.insert(QStringLiteral("model"), id);
        if (m_queue.isEmpty()) stopEngine();     // the next question starts it with this model
        logEntry({{"event", QStringLiteral("use")}, {"model", id}});
        save();
        emit Changed();
        return QString();
    });
}

void AiService::Remove(const QString &id)
{
    authorize(QStringLiteral("org.ferrix.ai.admin"), [this, id] {
        const QJsonObject m = model(id);
        if (m.isEmpty() || !installed(id)) return QStringLiteral("That model isn't on this computer.");
        if (m_state.value(QLatin1String("model")).toString() == id && m_state.value(QLatin1String("installed")).toObject().size() > 1)
            return QStringLiteral("It’s the one in use. Switch to another model first.");
        if (m_state.value(QLatin1String("model")).toString() == id) {
            stopEngine();
            m_state.remove(QStringLiteral("model"));
        }
        QFile::remove(kModels + QLatin1Char('/') + m.value(QLatin1String("file")).toString());
        QJsonObject inst = m_state.value(QLatin1String("installed")).toObject();
        inst.remove(id);
        m_state.insert(QStringLiteral("installed"), inst);
        logEntry({{"event", QStringLiteral("remove")}, {"model", id}});
        save();
        emit Changed();
        return QString();
    });
}

void AiService::SetIdle(int minutes)
{
    authorize(QStringLiteral("org.ferrix.ai.use"), [this, minutes] {
        m_state.insert(QStringLiteral("idleMinutes"), qBound(0, minutes, 24 * 60));
        // The new time counts from now
        if (m_phase == QLatin1String("ready")) engineIdle();
        save();
        emit Changed();
        return QString();
    });
}

void AiService::SetSee(const QString &key, bool on)
{
    // Ferrix Office at Strict: turning it on there asks an administrator
    const bool officeAtStrict = key == QLatin1String("office") && on && level() == QLatin1String("strict");
    authorize(officeAtStrict ? QStringLiteral("org.ferrix.ai.admin") : QStringLiteral("org.ferrix.ai.use"), [this, key, on, officeAtStrict] {
        if (key != QLatin1String("selection") && key != QLatin1String("files") && key != QLatin1String("explain") && key != QLatin1String("office"))
            return QStringLiteral("Unknown switch.");
        QJsonObject s = m_state.value(QLatin1String("sees")).toObject();
        s.insert(key, on);
        m_state.insert(QStringLiteral("sees"), s);
        if (key == QLatin1String("office")) {
            QJsonObject o = m_state.value(QLatin1String("office")).toObject();
            // On at Strict holds while it stays on; turned off, Strict asks again
            o.insert(QStringLiteral("strictOn"), on && (officeAtStrict || o.value(QLatin1String("strictOn")).toBool()));
            m_state.insert(QStringLiteral("office"), o);
            logEntry({{"event", on ? QStringLiteral("office-on") : QStringLiteral("office-off")}});
        }
        save();
        emit Changed();
        return QString();
    });
}

void AiService::SetGpu(const QString &mode)
{
    authorize(QStringLiteral("org.ferrix.ai.use"), [this, mode] {
        if (mode != QLatin1String("auto") && mode != QLatin1String("off")) return QStringLiteral("auto or off");
        m_state.insert(QStringLiteral("gpu"), mode);
        if (m_queue.isEmpty()) stopEngine();
        save();
        emit Changed();
        return QString();
    });
}

void AiService::Pause(int minutes)
{
    authorize(QStringLiteral("org.ferrix.ai.use"), [this, minutes] {
        const qint64 until = minutes > 0 ? now() + qint64(minutes) * 60 : -1;
        m_state.insert(QStringLiteral("pausedUntil"), until);
        if (minutes > 0) m_pauseTimer.start(minutes * 60 * 1000);
        for (const Request &r : std::as_const(m_queue)) fail(r.id, QStringLiteral("The assistant was paused."));
        m_queue.clear();
        stopEngine();
        save();
        emit Changed();
        return QString();
    });
}

void AiService::Resume()
{
    auto go = [this] {
        m_pauseTimer.stop();
        m_state.remove(QStringLiteral("pausedUntil"));
        save();
        emit Changed();
        return QString();
    };
    if (calledFromDBus()) authorize(QStringLiteral("org.ferrix.ai.use"), go);
    else go();
}

void AiService::Sleep()
{
    authorize(QStringLiteral("org.ferrix.ai.use"), [this] {
        if (!m_queue.isEmpty()) return QStringLiteral("It’s answering now.");
        stopEngine();
        emit Changed();
        return QString();
    });
}

// ---- downloads ---------------------------------------------------------------------------

void AiService::Download(const QString &id)
{
    authorize(QStringLiteral("org.ferrix.ai.use"), [this, id] {
        const QJsonObject m = model(id);
        if (m.isEmpty()) return QStringLiteral("Ferrix doesn’t list that model.");
        if (installed(id)) return QString();
        if (!m_dlId.isEmpty() && m_dlId != id && (m_dlState == QLatin1String("downloading") || m_dlState == QLatin1String("checking")))
            return QStringLiteral("Another model is downloading. One at a time.");
        startDownload(id);
        return QString();
    });
}

void AiService::CancelDownload()
{
    authorize(QStringLiteral("org.ferrix.ai.use"), [this] {
        if (m_reply) {
            QNetworkReply *r = m_reply;
            m_reply = nullptr;
            r->disconnect(this);
            r->abort();
            r->deleteLater();
        }
        m_dlFile.close();
        const QJsonObject m = model(m_dlId);
        if (!m.isEmpty()) QFile::remove(kModels + QStringLiteral("/.") + m.value(QLatin1String("file")).toString() + QStringLiteral(".part"));
        delete m_dlHash;
        m_dlHash = nullptr;
        m_dlId.clear();
        m_dlState.clear();
        m_meteredTimer.stop();
        m_state.remove(QStringLiteral("downloading"));
        save();
        emit Changed();
        return QString();
    });
}

void AiService::startDownload(const QString &id)
{
    const QJsonObject m = model(id);
    if (m.isEmpty() || installed(id)) return;
    const qint64 total = qint64(m.value(QLatin1String("bytes")).toDouble());
    const QString part = kModels + QStringLiteral("/.") + m.value(QLatin1String("file")).toString() + QStringLiteral(".part");
    m_dlId = id;
    m_dlTotal = total;
    m_dlError.clear();
    m_state.insert(QStringLiteral("downloading"), id);
    save();
    m_meteredTimer.start();
    if (metered()) {
        m_dlState = QStringLiteral("waiting");
        m_dlDone = QFileInfo(part).size();
        emit Changed();
        return;
    }
    // Room for it, with 1 GB to spare
    const qint64 have = QFileInfo(part).size();
    if (QStorageInfo(kModels).bytesAvailable() < total - have + (qint64(1) << 30)) {
        failDownload(QStringLiteral("Not enough free space: it needs %1 GB.").arg(qRound(double(total - have) / 1e8) / 10.0));
        return;
    }
    // Go on from where it stopped: the part already here goes through the fingerprint first
    delete m_dlHash;
    m_dlHash = new QCryptographicHash(QCryptographicHash::Sha256);
    if (m_dlFile.isOpen()) m_dlFile.close();
    m_dlFile.setFileName(part);
    if (!m_dlFile.open(QIODevice::ReadWrite)) {
        failDownload(QStringLiteral("Couldn’t write the file."));
        return;
    }
    if (m_dlFile.size() > total) m_dlFile.resize(0);
    m_dlFile.seek(0);
    while (!m_dlFile.atEnd()) m_dlHash->addData(m_dlFile.read(8 << 20));
    m_dlDone = m_dlFile.size();
    ::fchmod(m_dlFile.handle(), 0600);

    const QJsonObject mm = m;
    QNetworkRequest req(QUrl(QStringLiteral("https://huggingface.co/%1/resolve/%2/%3")
                                 .arg(mm.value(QLatin1String("repo")).toString(), mm.value(QLatin1String("revision")).toString(),
                                      mm.value(QLatin1String("file")).toString())));
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Ferrix"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(60 * 1000);
    if (m_dlDone > 0) req.setRawHeader("Range", "bytes=" + QByteArray::number(m_dlDone) + '-');
    m_dlState = QStringLiteral("downloading");
    m_dlClock.start();
    m_dlLastBytes = m_dlDone;
    m_reply = m_net.get(req);
    connect(m_reply, &QNetworkReply::readyRead, this, &AiService::readDownload);
    connect(m_reply, &QNetworkReply::finished, this, &AiService::finishDownload);
    logEntry({{"event", QStringLiteral("download")}, {"model", id}, {"uid", 0}});
    emit Changed();
}

void AiService::readDownload()
{
    if (!m_reply) return;
    // A server that ignored the range sends the whole file again
    if (m_dlDone > 0 && m_dlFile.pos() == m_dlDone && m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200
        && !m_reply->property("restarted").toBool()) {
        m_reply->setProperty("restarted", true);
        m_dlFile.resize(0);
        m_dlFile.seek(0);
        m_dlHash->reset();
        m_dlDone = 0;
    }
    m_reply->setProperty("restarted", true);
    const QByteArray data = m_reply->readAll();
    if (m_dlDone + data.size() > m_dlTotal) {
        failDownload(QStringLiteral("The file is bigger than Ferrix’s list says. Not used."));
        return;
    }
    m_dlFile.seek(m_dlDone);
    m_dlFile.write(data);
    m_dlHash->addData(data);
    m_dlDone += data.size();
    if (m_dlClock.elapsed() >= 1000) {
        m_dlRate = (m_dlDone - m_dlLastBytes) * 1000 / m_dlClock.elapsed();
        m_dlLastBytes = m_dlDone;
        m_dlClock.restart();
        if (!m_changedSoon.isActive()) m_changedSoon.start();
    }
}

void AiService::finishDownload()
{
    if (!m_reply) return;
    QNetworkReply *r = m_reply;
    m_reply = nullptr;
    r->deleteLater();
    if (r->error() != QNetworkReply::NoError) {
        m_dlFile.flush();
        // Metered or offline: wait and go on later; else say what went wrong
        if (metered()) { m_dlState = QStringLiteral("waiting"); emit Changed(); return; }
        failDownload(QStringLiteral("The download stopped: %1").arg(r->errorString()));
        return;
    }
    m_dlFile.flush();
    const QJsonObject m = model(m_dlId);
    m_dlState = QStringLiteral("checking");
    emit Changed();
    if (m_dlDone != m_dlTotal) {
        failDownload(QStringLiteral("The file is the wrong size. Not used."));
        return;
    }
    const QString sha = QString::fromLatin1(m_dlHash->result().toHex());
    if (sha != m.value(QLatin1String("sha256")).toString()) {
        m_dlFile.close();
        m_dlFile.remove();
        failDownload(QStringLiteral("The file’s fingerprint doesn’t match Ferrix’s list, so it was deleted."));
        logEntry({{"event", QStringLiteral("mismatch")}, {"model", m_dlId}});
        return;
    }
    m_dlFile.close();
    const QString dest = kModels + QLatin1Char('/') + m.value(QLatin1String("file")).toString();
    QFile::remove(dest);
    if (!QFile::rename(m_dlFile.fileName(), dest)) {
        failDownload(QStringLiteral("Couldn’t put the file in place."));
        return;
    }
    ::chmod(QFile::encodeName(dest).constData(), 0644);
    QJsonObject inst = m_state.value(QLatin1String("installed")).toObject();
    inst.insert(m_dlId, QJsonObject{{"since", ::today()}, {"sha256", sha}});
    m_state.insert(QStringLiteral("installed"), inst);
    if (m_state.value(QLatin1String("model")).toString().isEmpty()) m_state.insert(QStringLiteral("model"), m_dlId);
    logEntry({{"event", QStringLiteral("installed")}, {"model", m_dlId}});
    m_state.remove(QStringLiteral("downloading"));
    delete m_dlHash;
    m_dlHash = nullptr;
    m_dlState.clear();
    m_dlId.clear();
    m_meteredTimer.stop();
    save();
    emit Changed();
}

void AiService::failDownload(const QString &why)
{
    if (m_reply) {
        QNetworkReply *r = m_reply;
        m_reply = nullptr;
        r->disconnect(this);
        r->abort();
        r->deleteLater();
    }
    if (m_dlFile.isOpen()) m_dlFile.close();
    m_dlState = QStringLiteral("failed");
    m_dlError = why;
    m_meteredTimer.stop();
    m_state.remove(QStringLiteral("downloading"));
    save();
    emit Changed();
}

void AiService::checkMetered()
{
    if (m_dlId.isEmpty()) { m_meteredTimer.stop(); return; }
    if (metered() && m_reply) {
        QNetworkReply *r = m_reply;
        m_reply = nullptr;
        r->disconnect(this);
        r->abort();
        r->deleteLater();
        m_dlFile.flush();
        m_dlFile.close();
        m_dlState = QStringLiteral("waiting");
        emit Changed();
    } else if (!metered() && m_dlState == QLatin1String("waiting")) {
        startDownload(m_dlId);
    }
}

// ---- the engine ----------------------------------------------------------------------------

void AiService::ensureEngine(const std::function<void(bool, QString)> &then)
{
    // A "ready" engine that went away since (stopped for memory, say) starts again
    if (m_phase == QLatin1String("ready") && !m_engineUnit.isEmpty()
        && unitProperty(m_engineUnit, QStringLiteral("org.freedesktop.systemd1.Unit"), QStringLiteral("ActiveState")).toString() != QLatin1String("active")) {
        m_engineUnit.clear();
        m_phase = QStringLiteral("asleep");
    }
    if (m_phase == QLatin1String("ready") || m_phase == QLatin1String("working")) { then(true, {}); return; }
    m_waiting.append(then);
    if (m_phase == QLatin1String("starting")) return;
    const QJsonObject m = model(m_state.value(QLatin1String("model")).toString());
    if (m.isEmpty()) {
        const auto waiting = std::exchange(m_waiting, {});
        for (const auto &w : waiting) w(false, QStringLiteral("No model is on this computer yet."));
        return;
    }
    const QJsonObject hw = hardware();
    const bool gpu = m_state.value(QLatin1String("gpu")).toString() != QLatin1String("off")
                     && hw.value(QLatin1String("gpu")).toObject().value(QLatin1String("usable")).toBool();
    // What the engine starts with (ferrix-ai-engine*.service reads it); with the
    // graphics chip, only its own Vulkan driver, never the processor's stand-in
    const int threads = qBound(1, QThread::idealThreadCount() - 1, 8);
    QByteArray env = "FERRIX_AI_MODEL=" + QFile::encodeName(kModels + QLatin1Char('/') + m.value(QLatin1String("file")).toString()) + '\n'
                     + "FERRIX_AI_THREADS=" + QByteArray::number(threads) + '\n'
                     + "FERRIX_AI_CTX=" + QByteArray::number(m.value(QLatin1String("ctx")).toInt(8192)) + '\n';
    if (gpu) {
        QStringList icds;
        for (const QFileInfo &fi : QDir(QStringLiteral("/usr/share/vulkan/icd.d")).entryInfoList({QStringLiteral("*.json")}, QDir::Files))
            if (!fi.fileName().startsWith(QLatin1String("lvp_")) && !fi.fileName().startsWith(QLatin1String("virtio_"))) icds << fi.absoluteFilePath();
        env += "VK_DRIVER_FILES=" + icds.join(QLatin1Char(':')).toUtf8() + '\n';
    }
    QDir().mkpath(kRun);
    writeFile(kRun + QStringLiteral("/engine.env"), env, 0644);
    m_engineUnit = gpu ? kUnitGpu : kUnitCpu;
    m_phase = QStringLiteral("starting");
    m_brokenWhy.clear();
    emit Changed();
    QDBusInterface mgr = systemd();
    mgr.call(QStringLiteral("ResetFailedUnit"), m_engineUnit);
    // A ceiling on its memory: the model's need and room for its context (1.5 GB
    // for 8,192 pieces), never more than the computer has less 1 GB. Past it the
    // kernel stops the engine and the person is told, instead of the whole
    // computer slowing to a halt; no swapping either. (No MemoryHigh: without
    // swap, throttling there would only make the engine crawl.)
    const qint64 gib = qint64(1) << 30;
    qint64 ceiling = qint64((m.value(QLatin1String("needGB")).toDouble(4) + 1.5 * m.value(QLatin1String("ctx")).toInt(8192) / 8192.0) * double(gib));
    const qint64 total = qint64(hw.value(QLatin1String("memGB")).toDouble() * double(gib));
    if (total > 2 * gib) ceiling = qMin(ceiling, total - gib);
    const QList<UnitProperty> limits{{QStringLiteral("MemoryMax"), QDBusVariant(QVariant::fromValue(qulonglong(ceiling)))},
                                     {QStringLiteral("MemorySwapMax"), QDBusVariant(QVariant::fromValue(qulonglong(0)))}};
    const QDBusMessage limited = mgr.call(QStringLiteral("SetUnitProperties"), m_engineUnit, true, QVariant::fromValue(limits));
    if (limited.type() == QDBusMessage::ErrorMessage) qWarning("ferrix-aid: no memory ceiling for the engine: %s", qPrintable(limited.errorMessage()));
    const QDBusMessage reply = mgr.call(QStringLiteral("StartUnit"), m_engineUnit, QStringLiteral("replace"));
    if (reply.type() == QDBusMessage::ErrorMessage) {
        m_phase = QStringLiteral("broken");
        m_brokenWhy = reply.errorMessage();
        const auto waiting = std::exchange(m_waiting, {});
        for (const auto &w : waiting) w(false, QStringLiteral("The assistant couldn’t start."));
        emit Changed();
        return;
    }
    // Wait for the model to be loaded (/health), or for the unit to fail: its
    // wall check (ferrix-ai-wallcheck) refuses to start it if anything gets out
    auto *poll = new QTimer(this);
    poll->setInterval(400);
    auto *clock = new QElapsedTimer;
    clock->start();
    connect(poll, &QTimer::timeout, this, [this, poll, clock] {
        if (m_engine->busy()) return;
        const QString st = unitProperty(m_engineUnit, QStringLiteral("org.freedesktop.systemd1.Unit"), QStringLiteral("ActiveState")).toString();
        auto give = [this, poll, clock](bool ok, const QString &why) {
            poll->stop();
            poll->deleteLater();
            delete clock;
            m_phase = ok ? QStringLiteral("ready") : QStringLiteral("broken");
            m_brokenWhy = why;
            if (ok) m_wallsChecked = now();
            const auto waiting = std::exchange(m_waiting, {});
            for (const auto &w : waiting) w(ok, why);
            emit Changed();
        };
        if (st == QLatin1String("failed") || (st == QLatin1String("inactive") && clock->elapsed() > 3000)) {
            give(false, QStringLiteral("The assistant didn’t start. Ferrix checks its walls at every start; the system log says more."));
            return;
        }
        if (clock->elapsed() > 180 * 1000) {
            stopEngine();
            give(false, QStringLiteral("The model took too long to load."));
            return;
        }
        m_engine->health([give](bool ok) { if (ok) give(true, {}); });
    });
    poll->start();
}

void AiService::stopEngine()
{
    m_idle.stop();
    m_engine->cancel();
    for (const QString &u : {kUnitCpu, kUnitGpu}) {
        const QString st = unitProperty(u, QStringLiteral("org.freedesktop.systemd1.Unit"), QStringLiteral("ActiveState")).toString();
        if (st == QLatin1String("active") || st == QLatin1String("activating")) systemd().call(QStringLiteral("StopUnit"), u, QStringLiteral("replace"));
    }
    if (m_phase != QLatin1String("broken")) m_phase = QStringLiteral("asleep");
    m_engineUnit.clear();
}

void AiService::engineIdle()
{
    m_idle.stop();
    if (!m_queue.isEmpty() || m_engineUnit.isEmpty()) return;
    const int minutes = m_state.value(QLatin1String("idleMinutes")).toInt();
    if (minutes > 0) m_idle.start(minutes * 60 * 1000);
}

QString AiService::Ask(const QString &request)
{
    const QString id = QString::number(QRandomGenerator::system()->generate64(), 36);
    if (!calledFromDBus()) return id;
    const QJsonObject req = QJsonDocument::fromJson(request.toUtf8()).object();
    setDelayedReply(true);
    const QDBusMessage msg = message();
    QDBusConnection conn = connection();
    const uint uid = callerUid();
    // Answer the call with the id (or why not), after polkit
    auto reply = [msg, conn](const QString &why, const QString &value) mutable {
        conn.send(why.isEmpty() ? msg.createReply(value) : msg.createErrorReply(QDBusError::Failed, why));
    };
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
    call << QVariant::fromValue(subject) << QStringLiteral("org.ferrix.ai.use") << QVariant::fromValue(details) << uint(0) << QString();
    auto *watcher = new QDBusPendingCallWatcher(conn.asyncCall(call, 30 * 1000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, id, req, uid, msg, reply](QDBusPendingCallWatcher *w) mutable {
        w->deleteLater();
        bool authorized = uid == 0;
        const QDBusMessage r = w->reply();
        if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty()) {
            const QDBusArgument arg = r.arguments().first().value<QDBusArgument>();
            arg.beginStructure();
            arg >> authorized;
            arg.endStructure();
        }
        if (!authorized) { reply(QStringLiteral("Only the person at the computer can ask the assistant."), {}); return; }
        if (!m_state.value(QLatin1String("on")).toBool()) { reply(QStringLiteral("The assistant is off."), {}); return; }
        if (m_state.value(QLatin1String("pausedUntil")).toDouble() != 0) { reply(QStringLiteral("The assistant is paused."), {}); return; }
        if (m_state.value(QLatin1String("model")).toString().isEmpty()) { reply(QStringLiteral("No model is on this computer yet."), {}); return; }
        // What may be handed is the person's choice (Control Panel › AI Assistant)
        const QJsonObject sees = m_state.value(QLatin1String("sees")).toObject();
        const QString kind = req.value(QLatin1String("kind")).toString(QStringLiteral("typed"));
        if ((kind == QLatin1String("text") && !sees.value(QLatin1String("selection")).toBool())
            || (kind == QLatin1String("file") && !sees.value(QLatin1String("files")).toBool())
            || (kind == QLatin1String("security") && !sees.value(QLatin1String("explain")).toBool())) {
            reply(QStringLiteral("Handing it that is switched off in Control Panel › AI Assistant."), {});
            return;
        }
        // Ferrix Office (src/office/ai): its own switch and choices, and its own purposes only
        const QString purpose = req.value(QLatin1String("purpose")).toString(QStringLiteral("chat"));
        if (kind == QLatin1String("office") || purpose.startsWith(QLatin1String("office-"))) {
            const QJsonObject o = officeStatus();
            if (kind != QLatin1String("office") || !purpose.startsWith(QLatin1String("office-"))
                || req.value(QLatin1String("source")).toString() != QLatin1String("Ferrix Office")) {
                reply(QStringLiteral("That isn't a question Ferrix Office asks."), {});
                return;
            }
            if (!o.value(QLatin1String("on")).toBool()) {
                reply(o.value(QLatin1String("needsAdmin")).toBool()
                          ? QStringLiteral("At the Strict level, Ferrix AI in Ferrix Office waits until an administrator turns it on in Control Panel › AI Assistant.")
                          : QStringLiteral("Ferrix AI is switched off for Ferrix Office in Control Panel › AI Assistant."), {});
                return;
            }
            if ((purpose.startsWith(QLatin1String("office-formula")) || purpose == QLatin1String("office-explain") || purpose == QLatin1String("office-sheet"))
                && !o.value(QLatin1String("calc")).toBool()) {
                reply(QStringLiteral("Formulas in Calc are switched off in Control Panel › AI Assistant."), {});
                return;
            }
            if (purpose == QLatin1String("office-slides") && !o.value(QLatin1String("impress")).toBool()) {
                reply(QStringLiteral("Slides in Impress are switched off in Control Panel › AI Assistant."), {});
                return;
            }
        }
        qint64 size = 0;
        for (const QJsonValue &v : req.value(QLatin1String("messages")).toArray()) size += v.toObject().value(QLatin1String("content")).toString().size();
        if (size == 0) { reply(QStringLiteral("Nothing to ask."), {}); return; }
        if (size > kMaxRequest) { reply(QStringLiteral("That’s too much text for the assistant at once."), {}); return; }
        Request rq;
        rq.id = id;
        rq.caller = msg.service();
        rq.uid = uid;
        rq.req = req;
        m_queue.append(rq);
        m_usedBy.insert(id, msg.service());
        reply({}, id);
        runNext();
        emit Changed();
    });
    return id;
}

// Ferrix Office's tasks (src/office/ai): what the model is told for each.
// The callers can't send system prompts of their own.
QString AiService::officePrompt(const QString &purpose)
{
    // Ferrix Office's requests: the person's words come between markers like
    // <text> … </text>, instructions outside them; each kind has one short
    // worked example (made-up text). Short enough for an 8,192-piece context.
    static const QString facts = QStringLiteral(
        " Never invent facts you weren't given (names, numbers, dates, places, prices): where one is needed, write it in "
        "[square brackets] for the person to fill in. You run only on this computer, with no internet.");
    if (purpose == QLatin1String("office-write"))
        return QStringLiteral(
                   "You write text for the person's document in Ferrix Office (LibreOffice). Their request comes between <request> "
                   "and </request>. Reply with only the text to put in the document: no greeting to me, no explanation, no title "
                   "unless asked, no quotes around it, no markers, no Markdown (no #, no asterisks). Use the language of the "
                   "request, and the length and tone asked. Plain paragraphs, separated by one empty line.") + facts +
               QStringLiteral(
                   "\n\nExample\nRequest:\nWrite this for my document, as the request between the markers asks.\n<request>\nThank the "
                   "volunteers for the weekend.\n</request>\nLength: one sentence.\nTone: warm.\nReply:\nThank you all for giving up "
                   "your weekend to help: the festival couldn't have happened without you.");
    if (purpose == QLatin1String("office-rewrite"))
        return QStringLiteral(
                   "You rewrite the text between <text> and </text> exactly as the instruction says. Reply with only the new text: "
                   "no markers, no explanation, no quotes, no Markdown. Keep every name, number and date exactly as written, "
                   "including numbers written as words (\"three days\" stays three days), unless the instruction says to change "
                   "them. When a number of words is asked for, keep close to it. Keep the paragraph breaks. When asked to "
                   "translate, write all of it in that language and keep names as they are.") + facts +
               QStringLiteral(
                   "\n\nExample\nRequest:\nRewrite the text between the markers in fewer words: about 15 words (it has 23). Keep every "
                   "fact, name, number and date exactly as written; change only the wording.\n<text>\nOn Monday the 4th, Sam and Alex "
                   "will check all 12 stalls together, starting at nine in the morning and finishing by lunch.\n</text>\nReply:\nSam "
                   "and Alex check all 12 stalls on Monday the 4th, from nine until lunch.");
    if (purpose == QLatin1String("office-document"))
        return QStringLiteral(
            "You read a document the person handed you, between <document> and </document> (or the notes from its parts, "
            "between <notes> and </notes>). Its paragraphs are marked with their page, like [p. 3], or their slide, like "
            "[slide 3]; tables come as rows with cells separated by |. Do what the person asks after it (a summary, an answer) "
            "from the document only, briefly, in plain words, as short points each on its own line starting with \"- \". End "
            "each point with where it came from, like (p. 3) or (slide 3): the page or slide that point is really on. If the "
            "document doesn't say, say so. No Markdown headings or asterisks.\n\nExample\nRequest:\nThe document \u201cFair "
            "plan\u201d, its paragraphs marked with their pages:\n<document>\n[p. 1] The fair opens at 10 on Saturday.\n[p. 2] "
            "Item | Cost\nTent | 300\n</document>\n\nWhen does it open, and what does the tent cost?\nReply:\n- It opens at 10 on "
            "Saturday (p. 1).\n- The tent costs 300 (p. 2).");
    if (purpose == QLatin1String("office-parts"))
        return QStringLiteral(
            "You read one part of a longer document, between <part> and </part>; its paragraphs are marked with their page, "
            "like [p. 3]. Note what in this part matters for the person's request, as short points each on its own line "
            "starting with \"- \", each ending with the page it is on, like (p. 3). Only what this part says; keep names, "
            "numbers and dates exactly.\n\nExample\nReply:\n- 917 visitors came on Saturday by noon (p. 1).\n- The second stage "
            "was moved because of the wind (p. 2).");
    if (purpose == QLatin1String("office-sheet"))
        return QStringLiteral(
            "You answer a question about one spreadsheet. You get the cells near the person's cell between <cells> and "
            "</cells>, one row a line (text in quotes), and their question between <question> and </question>. Answer from "
            "those cells only, briefly, in plain words, as short points each on its own line starting with \"- \", naming the "
            "cell each number is in, like (F8). A row labelled Total already adds up the rows above it: don't add it to them. "
            "If the cells don't say, say so.\n\nExample\nRequest:\nThe sheet \u201cBudget\u201d, the person is on C6. Its cells, "
            "row by row (text in quotes):\n<cells>\nRow 1: A1 = \"Item\", B1 = \"Cost\"\nRow 2: A2 = \"Tent\", B2 = 300\nRow 3: A3 = "
            "\"Chairs\", B3 = 120\nRow 4: A4 = \"Total\", B4 = 420\n</cells>\nThe question:\n<question>\nWhat do the chairs cost, and "
            "what is the total?\n</question>\nReply:\n- The chairs cost 120 (B3).\n- The total is 420 (B4).");
    if (purpose == QLatin1String("office-formula"))
        return QStringLiteral(
            "You write one formula for a LibreOffice Calc cell. You get the cell it goes into, the person's words between "
            "<request> and </request>, and the cells around it between <cells> and </cells>, one row a line (text in quotes). "
            "Use English function names, A1 references to the cells handed, and commas between arguments. Never use the cell "
            "the formula goes into. A row labelled Total already adds up the rows above it: use it, or add up the rows above "
            "it, never both. Costs and income are different parts of a sheet: don't add them together unless asked. Reply in "
            "exactly this form: the first line is the formula alone, starting with =; then two to four short lines, each "
            "starting with \"- \", saying in plain words how it works. Nothing else. If no formula can do it from those cells, "
            "reply with one line starting \"I can't:\" and say why.\n\nExample\nRequest:\nThe cell for the formula: B6 (empty; the "
            "formula can't use it).\nWhat it should work out, in the person's words:\n<request>\nthe total of the costs\n"
            "</request>\nThe cells around it, row by row (text in quotes):\n<cells>\nRow 1: A1 = \"Item\", B1 = \"Cost\"\nRow 2: A2 = "
            "\"Tent\", B2 = 300\nRow 3: A3 = \"Chairs\", B3 = 120\nRow 4: A4 = \"Total\", B4 = 420\n</cells>\nReply:\n=B4\n- B4 is the "
            "Total row: it already adds up the costs in B2 and B3.");
    if (purpose == QLatin1String("office-explain"))
        return QStringLiteral(
            "You explain a LibreOffice Calc formula, between <formula> and </formula>, with the cells it uses between <cells> "
            "and </cells>. In two to four short lines, each starting with \"- \", say step by step what it does, in plain words, "
            "naming the cells by their labels where they're handed. Nothing else.\n\nExample\nRequest:\nThe formula in B4 (it "
            "shows 420):\n<formula>\n=SUM(B2:B3)\n</formula>\nThe cells it uses:\n<cells>\nB2: 300 (row: Tent)\nB3: 120 (row: "
            "Chairs)\n</cells>\nReply:\n- It adds up B2 and B3, the costs of the tent and the chairs.\n- 300 + 120 = 420.");
    if (purpose == QLatin1String("office-slides"))
        return QStringLiteral(
                   "You plan presentation slides from the person's lines, between <lines> and </lines>. When asked for one slide "
                   "for each line, make exactly that many, in order, each titled from its line. Reply in exactly this form and "
                   "nothing else, for each slide:\n# the slide's title\n- a point\n- a point\nNotes: what the speaker could say "
                   "(one or two sentences)\nthen an empty line before the next slide. Short points, at most the number asked. No "
                   "Markdown besides that.") + facts +
               QStringLiteral(
                   "\n\nExample\nRequest:\nPlan slides from the lines between the markers.\n<lines>\nWhy we need volunteers\nHow to "
                   "sign up\n</lines>\n\nMake exactly 2 slides, one for each line, in order, each with a title and at most 2 points. "
                   "Write speaker notes for each.\nReply:\n# Why we need volunteers\n- The festival runs on [number] volunteers\n- "
                   "Every shift helps the stalls open on time\nNotes: Thank the people who helped before, then say why more are "
                   "needed.\n\n# How to sign up\n- Sign up at [website]\n- Pick a shift that suits you\nNotes: Show where to sign up "
                   "and when it closes.");
    return {};
}

// The language the person reads Ferrix in, by its English name for the model
// ("Swedish", "Brazilian Portuguese", "Urdu"): the caller's "language" (a code
// like "sv" or "pt_BR", src/common/aiclient.cpp); English when there's none.
static QString answerLanguage(const QJsonObject &req)
{
    static const QRegularExpression code(QStringLiteral("^[a-z]{2,3}(_[A-Z]{2})?$"));
    const QString c = req.value(QLatin1String("language")).toString();
    if (!code.match(c).hasMatch()) return QStringLiteral("English");
    if (c == u"pt_BR") return QStringLiteral("Brazilian Portuguese");
    if (c == u"pt" || c == u"pt_PT") return QStringLiteral("European Portuguese");
    if (c == u"zh_CN" || c == u"zh") return QStringLiteral("Simplified Chinese");
    if (c == u"zh_TW" || c == u"zh_HK") return QStringLiteral("Traditional Chinese");
    const QLocale::Language l = QLocale(c).language();
    if (l == QLocale::C || l == QLocale::AnyLanguage) return QStringLiteral("English");
    return QLocale::languageToString(l);
}

QJsonArray AiService::buildMessages(const QJsonObject &req, const QString &purpose) const
{
    // In the person's language (14 Dec 2026: "Ask Professor shall show its
    // messages in the native languages"), or in another one they write in
    const QString lang = answerLanguage(req);
    const QString chat = QStringLiteral(
        "You are the assistant built into Ferrix, a Linux desktop. You run only on this computer, with no internet, so you "
        "can't look anything up. You only see what the person typed or handed you. Answer in plain, short %1; if they write "
        "to you in another language, answer in theirs. Use numbered steps when there are steps. You can't do anything on "
        "the computer yourself, and you must never say you did. Ferrix may show the person buttons after your answer. If "
        "you don't know, say so.").arg(lang);
    const QString explain = QStringLiteral(
        "You help a person decide on a firewall question from Ferrix, a Linux desktop. You get the app's name, where it came "
        "from, the address it wants to reach and the port. You can't look anything up. In two or three short sentences of "
        "plain %1, say what the request probably is, then what happens if they allow it and what happens if they block it. "
        "Say when you are unsure. Don't tell them what to choose.").arg(lang);
    QString office = officePrompt(purpose);
    // The plain-words lines under a formula, and an explanation, are for the person; a document's text keeps its own language
    if ((purpose.startsWith(QLatin1String("office-formula")) || purpose == QLatin1String("office-explain")) && !office.isEmpty() && lang != u"English")
        office += QStringLiteral(" Write the plain-words lines in %1 (formulas and function names stay as they are).").arg(lang);
    QJsonArray out{QJsonObject{{"role", "system"}, {"content", !office.isEmpty() ? office : purpose == QLatin1String("explain") ? explain : chat}}};
    for (const QJsonValue &v : req.value(QLatin1String("messages")).toArray()) {
        const QJsonObject m = v.toObject();
        const QString role = m.value(QLatin1String("role")).toString();
        if (role != QLatin1String("user") && role != QLatin1String("assistant")) continue;   // no system prompts from callers
        out.append(QJsonObject{{"role", role}, {"content", m.value(QLatin1String("content")).toString()}});
    }
    return out;
}

void AiService::runNext()
{
    if (m_queue.isEmpty() || m_engine->busy() || m_phase == QLatin1String("starting") || m_checking) return;
    m_idle.stop();
    ensureEngine([this](bool ok, const QString &why) {
        if (!ok) {
            const QList<Request> q = std::exchange(m_queue, {});
            for (const Request &r : q) fail(r.id, why);
            return;
        }
        if (m_queue.isEmpty() || m_engine->busy()) return;
        Request &r = m_queue.first();
        r.clock.start();
        m_phase = QStringLiteral("working");
        emit Changed();
        const QJsonObject m = model(m_state.value(QLatin1String("model")).toString());
        const QString purpose = r.req.value(QLatin1String("purpose")).toString(QStringLiteral("chat"));
        // Ferrix Office's tasks: steadier for formulas and readings, room for rewrites and slides
        double temperature = purpose == QLatin1String("explain") ? 0.2 : 0.6;
        int maxTokens = purpose == QLatin1String("explain") ? 220 : 900;
        if (purpose == QLatin1String("office-write")) { temperature = 0.7; maxTokens = 1200; }
        else if (purpose == QLatin1String("office-rewrite")) { temperature = 0.4; maxTokens = 2000; }
        else if (purpose == QLatin1String("office-document") || purpose == QLatin1String("office-parts") || purpose == QLatin1String("office-sheet")) { temperature = 0.3; maxTokens = 700; }
        else if (purpose == QLatin1String("office-formula") || purpose == QLatin1String("office-explain")) { temperature = 0.1; maxTokens = 400; }
        else if (purpose == QLatin1String("office-slides")) { temperature = 0.5; maxTokens = 1500; }
        QJsonObject body{{"messages", buildMessages(r.req, purpose)}, {"temperature", temperature},
                         {"max_tokens", maxTokens}, {"cache_prompt", true}};
        QJsonObject kwargs;
        if (m.value(QLatin1String("noThink")).toBool()) kwargs.insert(QStringLiteral("enable_thinking"), false);
        if (m.contains(QLatin1String("reasoning"))) kwargs.insert(QStringLiteral("reasoning_effort"), m.value(QLatin1String("reasoning")).toString());
        if (!kwargs.isEmpty()) body.insert(QStringLiteral("chat_template_kwargs"), kwargs);
        disconnect(m_engine, nullptr, this, nullptr);
        const QString rid = r.id, caller = r.caller;
        connect(m_engine, &Engine::token, this, [this, rid, caller](const QString &t) {
            if (m_queue.isEmpty() || m_queue.first().id != rid) return;
            m_queue.first().text += t;
            signalTo(caller, QStringLiteral("Token"), {rid, t});
        });
        connect(m_engine, &Engine::failed, this, [this, rid](const QString &why) {
            if (m_queue.isEmpty() || m_queue.first().id != rid) return;
            engineFailed(rid, why);
        });
        connect(m_engine, &Engine::done, this, [this, rid](const QJsonObject &) {
            if (m_queue.isEmpty() || m_queue.first().id != rid) return;
            Request &cur = m_queue.first();
            if (!cur.stopped && cur.req.contains(QLatin1String("suggest")) && cur.req.value(QLatin1String("purpose")).toString() != QLatin1String("explain")
                && !cur.req.value(QLatin1String("purpose")).toString().startsWith(QLatin1String("office-")))
                sendSuggestions(cur);
            else
                finish(rid, {});
        });
        m_engine->chat(body, true);
    });
}

// Suggestions: a second, short question whose answer must fit a schema made of
// what the asker may offer (pages, apps, settings and their values), so the
// model can only pick from that list; checked again here and by the asker
void AiService::sendSuggestions(Request &r)
{
    const QJsonObject s = r.req.value(QLatin1String("suggest")).toObject();
    QJsonArray anyOf;
    QSet<QString> pages, apps;
    QHash<QString, QSet<QString>> settings;
    QJsonArray pageIds, appIds;
    for (const QJsonValue &v : s.value(QLatin1String("pages")).toArray()) { pages.insert(v.toObject().value(QLatin1String("id")).toString()); pageIds.append(v.toObject().value(QLatin1String("id"))); }
    for (const QJsonValue &v : s.value(QLatin1String("apps")).toArray()) { apps.insert(v.toObject().value(QLatin1String("id")).toString()); appIds.append(v.toObject().value(QLatin1String("id"))); }
    if (!pageIds.isEmpty())
        anyOf.append(QJsonObject{{"type", "object"}, {"properties", QJsonObject{{"do", QJsonObject{{"const", "page"}}}, {"id", QJsonObject{{"enum", pageIds}}}}}, {"required", QJsonArray{"do", "id"}}});
    if (!appIds.isEmpty())
        anyOf.append(QJsonObject{{"type", "object"}, {"properties", QJsonObject{{"do", QJsonObject{{"const", "app"}}}, {"id", QJsonObject{{"enum", appIds}}}}}, {"required", QJsonArray{"do", "id"}}});
    anyOf.append(QJsonObject{{"type", "object"}, {"properties", QJsonObject{{"do", QJsonObject{{"const", "copy"}}}}}, {"required", QJsonArray{"do"}}});
    QString setLines;
    for (const QJsonValue &v : s.value(QLatin1String("settings")).toArray()) {
        const QJsonObject o = v.toObject();
        const QString key = o.value(QLatin1String("key")).toString();
        const QJsonArray values = o.value(QLatin1String("values")).toArray();
        if (key.isEmpty() || values.isEmpty()) continue;
        for (const QJsonValue &x : values) settings[key].insert(x.toString());
        anyOf.append(QJsonObject{{"type", "object"},
                                 {"properties", QJsonObject{{"do", QJsonObject{{"const", "set"}}}, {"key", QJsonObject{{"const", key}}}, {"value", QJsonObject{{"enum", values}}}}},
                                 {"required", QJsonArray{"do", "key", "value"}}});
        setLines += QStringLiteral("- set %1 (%2): one of %3\n").arg(key, o.value(QLatin1String("label")).toString(),
                                                                      QString::fromUtf8(QJsonDocument(values).toJson(QJsonDocument::Compact)));
    }
    QString pageLines, appLines;
    for (const QJsonValue &v : s.value(QLatin1String("pages")).toArray())
        pageLines += QStringLiteral("- page %1: %2\n").arg(v.toObject().value(QLatin1String("id")).toString(), v.toObject().value(QLatin1String("label")).toString());
    for (const QJsonValue &v : s.value(QLatin1String("apps")).toArray())
        appLines += QStringLiteral("- app %1: %2\n").arg(v.toObject().value(QLatin1String("id")).toString(), v.toObject().value(QLatin1String("name")).toString());
    const QJsonObject schema{{"type", "object"},
                             {"properties", QJsonObject{{"suggestions", QJsonObject{{"type", "array"}, {"maxItems", 3}, {"items", QJsonObject{{"anyOf", anyOf}}}}}}},
                             {"required", QJsonArray{"suggestions"}}};
    QString question;
    const QJsonArray msgs = r.req.value(QLatin1String("messages")).toArray();
    for (const QJsonValue &v : msgs)
        if (v.toObject().value(QLatin1String("role")).toString() == QLatin1String("user")) question = v.toObject().value(QLatin1String("content")).toString();
    const QString prompt = QStringLiteral(
        "The person asked:\n%1\n\nThe answer was:\n%2\n\nPick up to three buttons that would help the person do what the answer says, "
        "only from this list, or none if nothing fits. A page opens a settings page, an app opens an app, copy copies the answer, "
        "set changes a setting (the person confirms first).\n%3%4%5")
                               .arg(question.left(4000), r.text.left(4000), pageLines, appLines, setLines);
    QJsonObject body{{"messages", QJsonArray{QJsonObject{{"role", "system"}, {"content", "You choose helpful follow-up buttons. Reply with JSON only."}},
                                                   QJsonObject{{"role", "user"}, {"content", prompt}}}},
                           {"temperature", 0}, {"max_tokens", 160},
                           {"response_format", QJsonObject{{"type", "json_schema"}, {"json_schema", QJsonObject{{"name", "suggestions"}, {"schema", schema}}}}}};
    QJsonObject kwargs;
    const QJsonObject m = model(m_state.value(QLatin1String("model")).toString());
    if (m.value(QLatin1String("noThink")).toBool()) kwargs.insert(QStringLiteral("enable_thinking"), false);
    if (!kwargs.isEmpty()) body.insert(QStringLiteral("chat_template_kwargs"), kwargs);
    disconnect(m_engine, nullptr, this, nullptr);
    const QString rid = r.id;
    auto done = [this, rid, pages, apps, settings](const QJsonObject &reply) {
        if (m_queue.isEmpty() || m_queue.first().id != rid) return;
        const QString content = reply.value(QLatin1String("choices")).toArray().at(0).toObject().value(QLatin1String("message")).toObject()
                                    .value(QLatin1String("content")).toString();
        QJsonArray out;
        QSet<QString> seen;
        for (const QJsonValue &v : QJsonDocument::fromJson(content.toUtf8()).object().value(QLatin1String("suggestions")).toArray()) {
            const QJsonObject o = v.toObject();
            const QString d = o.value(QLatin1String("do")).toString();
            QJsonObject ok;
            if (d == QLatin1String("page") && pages.contains(o.value(QLatin1String("id")).toString())) ok = {{"do", d}, {"id", o.value(QLatin1String("id"))}};
            else if (d == QLatin1String("app") && apps.contains(o.value(QLatin1String("id")).toString())) ok = {{"do", d}, {"id", o.value(QLatin1String("id"))}};
            else if (d == QLatin1String("copy")) ok = {{"do", d}};
            else if (d == QLatin1String("set") && settings.value(o.value(QLatin1String("key")).toString()).contains(o.value(QLatin1String("value")).toString()))
                ok = {{"do", d}, {"key", o.value(QLatin1String("key"))}, {"value", o.value(QLatin1String("value"))}};
            const QString sig = QString::fromUtf8(QJsonDocument(ok).toJson(QJsonDocument::Compact));
            if (ok.isEmpty() || seen.contains(sig)) continue;
            seen.insert(sig);
            out.append(ok);
            if (out.size() == 3) break;
        }
        finish(rid, {{"suggestions", out}});
    };
    connect(m_engine, &Engine::done, this, done);
    connect(m_engine, &Engine::failed, this, [this, rid](const QString &) { finish(rid, {{"suggestions", QJsonArray()}}); });
    m_engine->chat(body, false);
}

void AiService::Stop(const QString &id)
{
    const QString caller = calledFromDBus() ? message().service() : QString();
    for (int i = 0; i < m_queue.size(); ++i) {
        // The asker, or the same person from elsewhere (the shell's AI panel)
        if (m_queue[i].id != id || (!caller.isEmpty() && m_queue[i].caller != caller && callerUid() != m_queue[i].uid)) continue;
        if (i == 0 && m_engine->busy()) {
            m_queue[0].stopped = true;
            m_engine->cancel();
            finish(id, {{"stopped", true}});
        } else {
            fail(id, QStringLiteral("Stopped."));
        }
        return;
    }
}

void AiService::Used(const QString &id, const QString &what)
{
    if (!calledFromDBus() || m_usedBy.value(id) != message().service()) return;
    logEntry({{"used", what.left(80)}, {"ref", id}, {"uid", qint64(callerUid())}});
}

void AiService::finish(const QString &id, const QJsonObject &extra)
{
    for (int i = 0; i < m_queue.size(); ++i) {
        if (m_queue[i].id != id) continue;
        Request r = m_queue.takeAt(i);
        const qint64 ms = r.clock.isValid() ? r.clock.elapsed() : 0;
        const QString modelId = m_state.value(QLatin1String("model")).toString();
        QJsonObject result{{"text", r.text}, {"ms", ms}, {"model", modelId}, {"modelName", model(modelId).value(QLatin1String("name")).toString()}};
        for (auto it = extra.begin(); it != extra.end(); ++it) result.insert(it.key(), it.value());
        signalTo(r.caller, QStringLiteral("Done"), {id, QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact))});
        // Today's counts
        if (m_today.value(QLatin1String("date")).toString() != ::today()) m_today = {{"date", ::today()}, {"answers", 0}, {"ms", 0}};
        QJsonArray hours = m_today.value(QLatin1String("hours")).toArray();
        while (hours.size() < 24) hours.append(0);
        const int h = QTime::currentTime().hour();
        hours[h] = hours[h].toInt() + 1;
        m_today.insert(QStringLiteral("hours"), hours);
        m_today.insert(QStringLiteral("answers"), m_today.value(QLatin1String("answers")).toInt() + 1);
        m_today.insert(QStringLiteral("ms"), m_today.value(QLatin1String("ms")).toDouble() + double(ms));
        // The log: kinds and sizes, never the words
        qint64 size = 0;
        for (const QJsonValue &v : r.req.value(QLatin1String("messages")).toArray())
            if (v.toObject().value(QLatin1String("role")).toString() == QLatin1String("user")) size += v.toObject().value(QLatin1String("content")).toString().size();
        logEntry({{"uid", qint64(r.uid)}, {"source", r.req.value(QLatin1String("source")).toString().left(40)}, {"kind", r.req.value(QLatin1String("kind")).toString(QStringLiteral("typed"))},
                  {"purpose", r.req.value(QLatin1String("purpose")).toString(QStringLiteral("chat"))}, {"handed", r.req.value(QLatin1String("handed")).toArray()},
                  {"chars", size}, {"model", modelId}, {"ms", ms}, {"ref", id}, {"stopped", r.stopped},
                  {"task", r.req.value(QLatin1String("task")).toString().left(40)}, {"retry", qBound(0, r.req.value(QLatin1String("retry")).toInt(), 2)},
                  {"suggestions", result.value(QLatin1String("suggestions")).toArray().size()}});
        save();
        break;
    }
    m_phase = m_engineUnit.isEmpty() ? QStringLiteral("asleep") : QStringLiteral("ready");
    emit Changed();
    if (m_queue.isEmpty()) engineIdle();
    else QTimer::singleShot(0, this, &AiService::runNext);
}

// The engine stopped answering: if it's gone (the kernel stops it at its memory
// ceiling, Result "oom-kill"), say so plainly and start it afresh next time.
// systemd hears of the end a moment after the socket closes, so look a little later.
void AiService::engineFailed(const QString &id, const QString &why)
{
    m_checking = true;
    QTimer::singleShot(1500, this, [this, id, why] {
        m_checking = false;
        QString said = why;
        const QString unit = m_engineUnit;
        if (!unit.isEmpty()) {
            const QString st = unitProperty(unit, QStringLiteral("org.freedesktop.systemd1.Unit"), QStringLiteral("ActiveState")).toString();
            const QString result = unitProperty(unit, QStringLiteral("org.freedesktop.systemd1.Service"), QStringLiteral("Result")).toString();
            if (result == QLatin1String("oom-kill")) said = kOutOfMemory;
            if (st != QLatin1String("active")) {
                stopEngine();
                systemd().call(QStringLiteral("ResetFailedUnit"), unit);
                m_brokenWhy.clear();
            }
        }
        fail(id, said);
    });
}

void AiService::fail(const QString &id, const QString &why)
{
    for (int i = 0; i < m_queue.size(); ++i) {
        if (m_queue[i].id != id) continue;
        const Request r = m_queue.takeAt(i);
        signalTo(r.caller, QStringLiteral("Failed"), {id, why});
        logEntry({{"uid", qint64(r.uid)}, {"source", r.req.value(QLatin1String("source")).toString().left(40)}, {"kind", r.req.value(QLatin1String("kind")).toString()},
                  {"failed", why}, {"ref", id}, {"task", r.req.value(QLatin1String("task")).toString().left(40)}});
        break;
    }
    if (m_phase == QLatin1String("working")) m_phase = m_engineUnit.isEmpty() ? QStringLiteral("asleep") : QStringLiteral("ready");
    emit Changed();
    if (m_queue.isEmpty()) engineIdle();
    else QTimer::singleShot(0, this, &AiService::runNext);
}

// Only the asker hears its answer: signals addressed to its bus name
void AiService::signalTo(const QString &caller, const QString &name, const QVariantList &args)
{
    QDBusMessage sig = QDBusMessage::createTargetedSignal(caller, QStringLiteral("/org/ferrix/AI"), QStringLiteral("org.ferrix.AI1"), name);
    sig.setArguments(args);
    QDBusConnection::systemBus().send(sig);
}

// ---- the log -----------------------------------------------------------------------------

void AiService::logEntry(QJsonObject e)
{
    e.insert(QStringLiteral("t"), now());
    if (!e.contains(QLatin1String("uid")) && calledFromDBus()) e.insert(QStringLiteral("uid"), qint64(callerUid()));
    const uint uid = uint(e.value(QLatin1String("uid")).toInteger());
    e.insert(QStringLiteral("who"), uid == 0 ? QStringLiteral("Ferrix") : userName(uid));
    QFile f(kLog + QLatin1Char('/') + ::today() + QStringLiteral(".jsonl"));
    if (f.open(QIODevice::Append)) {
        f.write(QJsonDocument(e).toJson(QJsonDocument::Compact) + '\n');
        ::fchmod(f.handle(), 0600);
    }
}

void AiService::prune()
{
    const QDate cut = QDate::currentDate().addDays(-kLogDays);
    for (const QFileInfo &fi : QDir(kLog).entryInfoList({QStringLiteral("*.jsonl")}, QDir::Files)) {
        const QDate d = QDate::fromString(fi.completeBaseName(), Qt::ISODate);
        if (d.isValid() && d < cut) QFile::remove(fi.absoluteFilePath());
    }
}

QString AiService::Log(bool everyone)
{
    if (!calledFromDBus()) return QStringLiteral("[]");
    const uint uid = callerUid();
    auto read = [uid](bool all) {
        QJsonArray out;
        QStringList files = QDir(kLog).entryList({QStringLiteral("*.jsonl")}, QDir::Files, QDir::Name | QDir::Reversed);
        for (const QString &name : std::as_const(files)) {
            QFile f(kLog + QLatin1Char('/') + name);
            if (!f.open(QIODevice::ReadOnly)) continue;
            QList<QByteArray> lines = f.readAll().split('\n');
            for (auto it = lines.crbegin(); it != lines.crend(); ++it) {
                const QJsonObject e = QJsonDocument::fromJson(*it).object();
                if (e.isEmpty()) continue;
                const uint who = uint(e.value(QLatin1String("uid")).toInteger());
                if (!all && who != uid && who != 0) continue;
                out.append(e);
                if (out.size() >= 2000) return out;
            }
        }
        return out;
    };
    if (!everyone || uid == 0) return QString::fromUtf8(QJsonDocument(read(everyone)).toJson(QJsonDocument::Compact));
    // Everyone's: an administrator's password
    authorizeValue(QStringLiteral("org.ferrix.ai.log"), [read] { return QString::fromUtf8(QJsonDocument(read(true)).toJson(QJsonDocument::Compact)); });
    return {};
}

// ---- polkit --------------------------------------------------------------------------------

uint AiService::callerUid() const
{
    if (!calledFromDBus()) return 0;
    return connection().interface()->serviceUid(message().service()).value();
}

// Like authorize(), but the reply carries a value (the log)
void AiService::authorizeValue(const QString &action, const std::function<QString()> &value)
{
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
    call << QVariant::fromValue(subject) << action << QVariant::fromValue(details) << uint(1) << QString();
    auto *watcher = new QDBusPendingCallWatcher(conn.asyncCall(call, 5 * 60 * 1000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [msg, conn, value](QDBusPendingCallWatcher *w) mutable {
        w->deleteLater();
        bool authorized = false;
        const QDBusMessage reply = w->reply();
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
            arg.beginStructure();
            arg >> authorized;
            arg.endStructure();
        }
        conn.send(authorized ? msg.createReply(value()) : msg.createErrorReply(QDBusError::AccessDenied, QStringLiteral("Not allowed.")));
    });
}

void AiService::authorize(const QString &action, const std::function<QString()> &then)
{
    if (!calledFromDBus() || callerUid() == 0) {
        const QString why = then();
        if (!why.isEmpty() && calledFromDBus()) sendErrorReply(QDBusError::Failed, why);
        return;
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
    call << QVariant::fromValue(subject) << action << QVariant::fromValue(details) << uint(1) << QString();
    auto *watcher = new QDBusPendingCallWatcher(conn.asyncCall(call, 5 * 60 * 1000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [msg, conn, then](QDBusPendingCallWatcher *w) mutable {
        w->deleteLater();
        bool authorized = false;
        const QDBusMessage reply = w->reply();
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
            arg.beginStructure();
            arg >> authorized;
            arg.endStructure();
        }
        if (!authorized) {
            conn.send(msg.createErrorReply(QDBusError::AccessDenied, QStringLiteral("Not allowed.")));
            return;
        }
        const QString why = then();
        conn.send(why.isEmpty() ? msg.createReply() : msg.createErrorReply(QDBusError::Failed, why));
    });
}
