#include "pwwatch.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QStandardPaths>

#include <sys/prctl.h>
#include <csignal>

namespace {
// pw-dump's picture of a busy desktop is a few hundred KB; a stream that runs
// far past that without an end is not pw-dump any more
constexpr qsizetype kMaxArray = 32 << 20;

bool counts(const QJsonObject &o)
{
    const QString type = o.value(QLatin1String("type")).toString();
    return type == QLatin1String("PipeWire:Interface:Node") || type == QLatin1String("PipeWire:Interface:Link")
        || type == QLatin1String("PipeWire:Interface:Device") || type == QLatin1String("PipeWire:Interface:Metadata");
}
}

PipeWireWatch *PipeWireWatch::instance()
{
    static PipeWireWatch *watch = new PipeWireWatch(QCoreApplication::instance());
    return watch;
}

PipeWireWatch::PipeWireWatch(QObject *parent) : QObject(parent)
{
    m_soon.setSingleShot(true);
    m_soon.setInterval(150);
    connect(&m_soon, &QTimer::timeout, this, &PipeWireWatch::changed);
    start();
}

void PipeWireWatch::start()
{
    static const QString pwDump = QStandardPaths::findExecutable(QStringLiteral("pw-dump"));
    if (pwDump.isEmpty()) return;   // readers keep looking for themselves
    m_buffer.clear();
    m_first = true;
    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    // Goes when the shell goes, even when the shell is killed
    m_proc->setChildProcessModifier([] { ::prctl(PR_SET_PDEATHSIG, SIGTERM); });
    connect(m_proc, &QProcess::readyReadStandardOutput, this, &PipeWireWatch::read);
    connect(m_proc, &QProcess::finished, this, [this] {
        // PipeWire restarted (or isn't up yet): what it had is gone with it
        m_proc->deleteLater();
        m_proc = nullptr;
        m_objects.clear();
        setLive(false);
        emit changed();
        // Again soon, then less often if it keeps ending at once
        QTimer::singleShot(qMin(30000, 2000 * (1 << qMin(m_restarts++, 4))), this, &PipeWireWatch::start);
    });
    m_proc->start(pwDump, {QStringLiteral("-m"), QStringLiteral("-N")});
}

void PipeWireWatch::read()
{
    m_buffer += m_proc->readAllStandardOutput();
    // pw-dump prints one array a change, its brackets alone on their lines at
    // the start (everything inside is indented, and JSON strings hold no newlines)
    qsizetype end;
    while ((end = m_buffer.indexOf("\n]\n")) >= 0) {
        const QByteArray array = m_buffer.left(end + 2);
        m_buffer.remove(0, end + 3);
        take(array, m_first);
        m_first = false;
    }
    if (m_buffer.size() > kMaxArray && m_proc) m_proc->kill();
}

void PipeWireWatch::take(const QByteArray &array, bool first)
{
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(array, &error);
    if (error.error != QJsonParseError::NoError || !doc.isArray()) {
        // Out of step with pw-dump: start again from a whole picture
        if (m_proc) m_proc->kill();
        return;
    }
    bool mattered = first;
    if (first) m_objects.clear();
    for (const QJsonValue &v : doc.array()) {
        const QJsonObject o = v.toObject();
        const int id = o.value(QLatin1String("id")).toInt(-1);
        if (id < 0) continue;
        if (o.contains(QLatin1String("info")) && o.value(QLatin1String("info")).isNull()) {
            // Gone
            const auto it = m_objects.constFind(id);
            if (it != m_objects.cend()) {
                mattered = mattered || counts(*it);
                m_objects.erase(it);
            }
            continue;
        }
        mattered = mattered || counts(o);
        const auto old = m_objects.constFind(id);
        if (!first && old != m_objects.cend() && o.contains(QLatin1String("metadata")))
            m_objects.insert(id, mergeMetadata(*old, o));
        else
            m_objects.insert(id, o);
    }
    if (first) {
        m_restarts = 0;
        setLive(true);
    }
    if (mattered && !m_soon.isActive()) m_soon.start();
}

// A metadata object's update lists only the keys that changed (a value of
// null: taken away), so it is merged into what's known, key by key. A key
// deleted outright shows as an empty list, saying nothing of which: that one
// object is then read again whole (rare: defaults are changed, not deleted).
QJsonObject PipeWireWatch::mergeMetadata(const QJsonObject &old, const QJsonObject &update)
{
    QJsonObject merged = old;
    for (auto it = update.constBegin(); it != update.constEnd(); ++it)
        if (it.key() != QLatin1String("metadata")) merged.insert(it.key(), it.value());
    const QJsonArray changes = update.value(QLatin1String("metadata")).toArray();
    if (changes.isEmpty()) {
        rereadObject(update.value(QLatin1String("id")).toInt(-1));
        return merged;
    }
    QJsonArray entries = old.value(QLatin1String("metadata")).toArray();
    for (const QJsonValue &c : changes) {
        const QJsonObject e = c.toObject();
        const auto sameKey = [&e](const QJsonValue &x) {
            const QJsonObject o = x.toObject();
            return o.value(QLatin1String("subject")) == e.value(QLatin1String("subject"))
                   && o.value(QLatin1String("key")) == e.value(QLatin1String("key"));
        };
        for (qsizetype i = entries.size() - 1; i >= 0; --i)
            if (sameKey(entries.at(i))) entries.removeAt(i);
        if (!e.value(QLatin1String("value")).isNull()) entries.append(e);
    }
    merged.insert(QStringLiteral("metadata"), entries);
    return merged;
}

void PipeWireWatch::rereadObject(int id)
{
    if (id < 0) return;
    auto *p = new QProcess(this);
    p->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    p->setChildProcessModifier([] { ::prctl(PR_SET_PDEATHSIG, SIGTERM); });
    connect(p, &QProcess::finished, this, [this, p, id] {
        p->deleteLater();
        if (!m_live) return;   // a new whole picture is coming anyway
        const QJsonArray all = QJsonDocument::fromJson(p->readAllStandardOutput().left(8 << 20)).array();
        for (const QJsonValue &v : all) {
            const QJsonObject o = v.toObject();
            if (o.value(QLatin1String("id")).toInt(-1) != id) continue;
            m_objects.insert(id, o);
            if (!m_soon.isActive()) m_soon.start();
        }
    });
    p->start(QStringLiteral("pw-dump"), {QStringLiteral("-N"), QString::number(id)});
}

void PipeWireWatch::setLive(bool live)
{
    if (live == m_live) return;
    m_live = live;
    emit liveChanged();
}

QJsonArray PipeWireWatch::objects() const
{
    QJsonArray out;
    for (const QJsonObject &o : m_objects) out.append(o);
    return out;
}

QJsonObject PipeWireWatch::metadata(const QString &name) const
{
    for (const QJsonObject &o : m_objects)
        if (o.value(QLatin1String("type")).toString() == QLatin1String("PipeWire:Interface:Metadata")
            && o.value(QLatin1String("props")).toObject().value(QLatin1String("metadata.name")).toString() == name)
            return o;
    return {};
}
