// The engine's side of the bridge's frames (frames.h), and the iPhone: ANCS
// notifications from their bytes, texts from the bMessages obexd saved, names
// from PBAP's vCards. Nothing here trusts what the phone wrote.
#include "bmessage.h"
#include "engine.h"
#include "frames.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>

namespace phone
{
namespace
{
qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }

// Only files in the phone link's obex folder, read once and removed
QByteArray takeFile(const QString &dir, const QString &path, qint64 max)
{
    const QFileInfo fi(path);
    if (fi.isSymLink() || !fi.isFile() || fi.absolutePath() != QFileInfo(dir).absoluteFilePath() || fi.size() > max) return {};
    QFile f(path);
    QByteArray b;
    if (f.open(QIODevice::ReadOnly)) b = f.read(max);
    f.close();
    QFile::remove(path);
    return b;
}
}

void Engine::bridgeFrame(const QJsonObject &f)
{
    const QString t = f.value(QLatin1String("t")).toString();
    if (t == QLatin1String("call")) {
        QString error;
        const QJsonValue r = call(f.value(QLatin1String("m")).toString(), f.value(QLatin1String("a")).toArray(), f.value(QLatin1String("who")).toString(), &error);
        if (!m_bridge) return;
        if (!error.isEmpty()) { m_bridge->send({{"t", "err"}, {"id", f.value(QLatin1String("id"))}, {"msg", error}}); return; }
        // Replies are text for D-Bus: JSON for objects and lists
        QString text;
        if (r.isObject()) text = QString::fromUtf8(QJsonDocument(r.toObject()).toJson(QJsonDocument::Compact));
        else if (r.isArray()) text = QString::fromUtf8(QJsonDocument(r.toArray()).toJson(QJsonDocument::Compact));
        else text = r.toString();
        m_bridge->send({{"t", "reply"}, {"id", f.value(QLatin1String("id"))}, {"r", text}});
        return;
    }
    if (t == QLatin1String("net")) {
        const bool wasOpen = m_net.value(QLatin1String("open")).toBool();
        const QString wasId = m_net.value(QLatin1String("id")).toString();
        m_net = f;
        m_net.remove(QStringLiteral("t"));
        const bool open = m_net.value(QLatin1String("open")).toBool();
        if (open && (!wasOpen || wasId != m_net.value(QLatin1String("id")).toString())) m_lan.announce();
        hotspotCheck();
        m_changed.start();
        return;
    }
    if (t == QLatin1String("bt") && f.value(QLatin1String("e")).toString() == QLatin1String("devices")) {
        QJsonObject all;
        for (const QJsonValue &v : f.value(QLatin1String("list")).toArray()) {
            const QJsonObject d = v.toObject();
            const QString addr = d.value(QLatin1String("address")).toString().toUpper();
            if (addr.size() != 17) continue;
            all.insert(addr, QJsonObject{{"name", d.value(QLatin1String("name")).toString().left(64)}, {"paired", d.value(QLatin1String("paired")).toBool()},
                                         {"connected", d.value(QLatin1String("connected")).toBool()}, {"apple", d.value(QLatin1String("apple")).toBool()}});
        }
        m_btDevices = all;
        // The adapter: {} until BlueZ answered. The two minutes asked for count
        // only while the computer really is visible, and end with it
        const QJsonObject a = f.value(QLatin1String("adapter")).toObject();
        const bool wasVisible = m_bt.value(QLatin1String("visible")).toBool(), visible = a.value(QLatin1String("visible")).toBool();
        m_bt = {};
        if (a.contains(QLatin1String("present"))) {
            m_bt = {{"present", a.value(QLatin1String("present")).toBool()}, {"on", a.value(QLatin1String("on")).toBool()}, {"visible", visible},
                    {"notes", a.value(QLatin1String("notes")).toBool()}};
        }
        if (wasVisible && !visible) m_visibleUntil = 0;
        m_btName = a.value(QLatin1String("name")).toString().left(64);
        for (Phone &p : m_phones) {
            if (p.kind != QLatin1String("iphone")) continue;
            const QJsonObject d = all.value(p.address).toObject();
            p.iphone.insert(QStringLiteral("bt"), d.value(QLatin1String("connected")).toBool());
            p.iphone.insert(QStringLiteral("paired"), d.value(QLatin1String("paired")).toBool());
        }
        m_changed.start();
        return;
    }
    const QString dev = f.value(QLatin1String("dev")).toString().toUpper();
    Phone *p = find(QStringLiteral("bt:") + dev);
    if (!p) return;
    if (t == QLatin1String("gatt")) {
        if (share(*p, "notifications") || share(*p, "calls"))
            gatt(*p, f.value(QLatin1String("ch")).toString(), QByteArray::fromBase64(f.value(QLatin1String("b")).toString().toLatin1()));
    } else if (t == QLatin1String("ancs")) {
        const bool ready = f.value(QLatin1String("e")).toString() == QLatin1String("ready");
        p->iphone.insert(QStringLiteral("ancs"), ready);
        if (!ready) {
            p->notes = {};
            m_ancs.remove(p->id);
            m_ancsQueue.remove(p->id);
            m_ancsAsking.remove(p->id);
            dropCards(p->id, QStringLiteral("call"), QString());
        }
        m_changed.start();
    } else if (t == QLatin1String("map")) {
        const QString e = f.value(QLatin1String("e")).toString();
        if (e == QLatin1String("ready")) {
            p->iphone.insert(QStringLiteral("map"), true);
            p->iphone.insert(QStringLiteral("mapSince"), nowMs());
            p->iphone.remove(QStringLiteral("gone"));
            p->since = nowMs();
        } else if (e == QLatin1String("gone")) {
            p->iphone.insert(QStringLiteral("map"), false);
            p->iphone.insert(QStringLiteral("gone"), nowMs());
            p->lastSeen = nowMs();
        } else if (e == QLatin1String("message") && share(*p, "texts")) {
            mapMessage(*p, f.value(QLatin1String("file")).toString());
        } else if (e == QLatin1String("pushed") || e == QLatin1String("failed")) {
            mapPushed(f.value(QLatin1String("id")).toString(), e == QLatin1String("pushed"));
        } else if (e == QLatin1String("names") && share(*p, "names")) {
            pbapNames(*p, f.value(QLatin1String("file")).toString());
        }
        m_changed.start();
    }
}

void Engine::tellBridgePhones()
{
    if (!m_bridge) return;
    QJsonArray list;
    for (const Phone &p : std::as_const(m_phones))
        if (p.kind == QLatin1String("iphone"))
            list.append(QJsonObject{{"address", p.address}, {"texts", share(p, "texts")}, {"notifications", share(p, "notifications") || share(p, "calls")}, {"names", share(p, "names")}});
    m_bridge->send({{"t", "bt"}, {"e", "phones"}, {"list", list}});
}

void Engine::gatt(Phone &ph, const QString &ch, const QByteArray &bytes)
{
    if (ch == QLatin1String("ns")) {
        ancs::SourceEvent e;
        if (!ancs::parseSource(bytes, &e)) return;
        const QString id = QStringLiteral("ios:%1").arg(e.uid);
        if (e.event == ancs::Removed) {
            for (qsizetype i = 0; i < ph.notes.size(); ++i)
                if (ph.notes.at(i).toObject().value(QLatin1String("id")).toString() == id) { ph.notes.removeAt(i); break; }
            dropCards(ph.id, QString(), id);
            m_changed.start();
            return;
        }
        // Remember how it came; the words are asked for one at a time
        QJsonObject n{{"id", id}, {"category", ancs::categoryName(e.category)}, {"silent", bool(e.flags & ancs::Silent)},
                      {"old", bool(e.flags & ancs::PreExisting)}, {"positive", bool(e.flags & ancs::PositiveAction)},
                      {"negative", bool(e.flags & ancs::NegativeAction)}, {"time", nowMs()}, {"pending", true}};
        for (qsizetype i = 0; i < ph.notes.size(); ++i)
            if (ph.notes.at(i).toObject().value(QLatin1String("id")).toString() == id) { ph.notes.removeAt(i); break; }
        ph.notes.prepend(n);
        while (ph.notes.size() > 100) ph.notes.removeLast();
        QList<quint32> &q = m_ancsQueue[ph.id];
        if (!q.contains(e.uid) && q.size() < 200) q.append(e.uid);
        if (!m_ancsAsking.contains(ph.id)) ancsNext(ph);
        return;
    }
    if (ch != QLatin1String("ds")) return;
    ancs::Reassembler &r = m_ancs[ph.id];
    r.add(bytes);
    for (const auto &app : r.takeApps()) {
        ph.appNames.insert(app.first, app.second.left(80));
        for (qsizetype i = 0; i < ph.notes.size(); ++i) {
            QJsonObject n = ph.notes.at(i).toObject();
            if (n.value(QLatin1String("appId")).toString() == app.first) { n.insert(QStringLiteral("app"), app.second.left(80)); ph.notes[i] = n; }
        }
    }
    for (const ancs::Attributes &a : r.takeNotifications()) {
        const QString id = QStringLiteral("ios:%1").arg(a.uid);
        if (m_ancsAsking.value(ph.id) == a.uid) { m_ancsAsking.remove(ph.id); m_ancsTimer.stop(); }
        for (qsizetype i = 0; i < ph.notes.size(); ++i) {
            QJsonObject n = ph.notes.at(i).toObject();
            if (n.value(QLatin1String("id")).toString() != id) continue;
            n.remove(QStringLiteral("pending"));
            n.insert(QStringLiteral("appId"), a.appId);
            n.insert(QStringLiteral("app"), ph.appNames.value(a.appId, a.appId.section(u'.', -1)));
            n.insert(QStringLiteral("title"), a.title);
            n.insert(QStringLiteral("subtitle"), a.subtitle);
            n.insert(QStringLiteral("text"), a.message);
            if (const qint64 d = ancs::parseDate(a.date)) n.insert(QStringLiteral("time"), d * 1000);
            n.insert(QStringLiteral("positiveLabel"), a.positive);
            n.insert(QStringLiteral("negativeLabel"), a.negative);
            ph.notes[i] = n;
            if (!ph.appNames.contains(a.appId) && m_bridge && !a.appId.isEmpty())
                m_bridge->send({{"t", "gatt-write"}, {"dev", ph.address}, {"b", QString::fromLatin1(ancs::getAppAttributes(a.appId).toBase64())}});
            const QString category = n.value(QLatin1String("category")).toString();
            const QString app = n.value(QLatin1String("app")).toString();
            // Texts and iMessages come over MAP with a reply field: not twice
            const bool messages = a.appId == QLatin1String("com.apple.MobileSMS") && ph.iphone.value(QLatin1String("map")).toBool() && share(ph, "texts");
            if (n.value(QLatin1String("old")).toBool() || messages) break;
            if (category == QLatin1String("call")) {
                if (share(ph, "calls"))
                    addCard({{"kind", "call"}, {"phone", ph.id}, {"ref", id}, {"name", a.title}, {"number", a.subtitle},
                             {"answer", n.value(QLatin1String("positive")).toBool()}, {"decline", n.value(QLatin1String("negative")).toBool()}});
                break;
            }
            if (category == QLatin1String("missed-call")) {
                if (share(ph, "calls")) {
                    addCard({{"kind", "missed"}, {"phone", ph.id}, {"ref", id}, {"name", a.title}});
                    QJsonArray calls = m_store.data(ph.id).value(QLatin1String("calls")).toArray();
                    calls.append(QJsonObject{{"date", nowMs()}, {"event", "missed"}, {"name", a.title}});
                    m_store.data(ph.id).insert(QStringLiteral("calls"), calls);
                    touched(ph.id);
                }
                break;
            }
            if (!share(ph, "notifications") || n.value(QLatin1String("silent")).toBool()) break;
            const bool allowed = ph.apps.value(app).toBool(true);
            count(ph, app, allowed);
            n.insert(QStringLiteral("held"), !allowed);
            ph.notes[i] = n;
            if (allowed)
                addCard({{"kind", "note"}, {"phone", ph.id}, {"ref", id}, {"app", app}, {"title", a.title}, {"text", a.message}, {"canReply", false},
                         {"iphone", true}, {"positiveLabel", a.positive}, {"negativeLabel", a.negative}});
            break;
        }
    }
    m_changed.start();
    if (!m_ancsAsking.contains(ph.id)) ancsNext(ph);
}

// One question at a time on the control point: the answers aren't labelled
// with what was asked beyond the notification's number
void Engine::ancsNext(Phone &ph)
{
    QList<quint32> &q = m_ancsQueue[ph.id];
    if (q.isEmpty() || !m_bridge) return;
    const quint32 uid = q.takeFirst();
    m_ancsAsking.insert(ph.id, uid);
    m_bridge->send({{"t", "gatt-write"}, {"dev", ph.address}, {"b", QString::fromLatin1(ancs::getNotificationAttributes(uid).toBase64())}});
    m_ancsTimer.start();
}

void Engine::mapMessage(Phone &ph, const QString &file)
{
    BMessage b;
    if (!parseBMessage(takeFile(m_paths.run + QStringLiteral("/obex"), file, 1024 * 1024), &b)) return;
    if (!b.folder.isEmpty() && !b.folder.contains(QLatin1String("inbox"), Qt::CaseInsensitive)) return;
    const QString number = b.from.numbers.value(0, b.from.emails.value(0));
    if (number.isEmpty()) return;
    QString key = numberKey(number);
    if (key.isEmpty()) key = number.toLower();
    if (!b.from.name.isEmpty()) {
        QJsonObject &d = m_store.data(ph.id);
        QJsonObject names = d.value(QLatin1String("names")).toObject(), numbers = d.value(QLatin1String("numbers")).toObject();
        names.insert(key, b.from.name);
        numbers.insert(key, number);
        d.insert(QStringLiteral("names"), names);
        d.insert(QStringLiteral("numbers"), numbers);
    }
    const QString thread = QStringLiteral("i") + key;
    bool fresh = false;
    const QJsonObject m{{"id", QStringLiteral("map:%1").arg(nowMs())}, {"out", false}, {"from", number}, {"body", b.body}, {"date", nowMs()},
                        {"read", false}, {"kind", b.type == QLatin1String("IM") ? "imessage" : "sms"}, {"people", QJsonArray{number}}};
    message(ph, thread, m, &fresh);
    addCard({{"kind", "text"}, {"phone", ph.id}, {"ref", thread}, {"thread", thread}, {"from", number}, {"fromName", nameFor(ph.id, number)},
             {"text", b.body}, {"canReply", true}, {"iphone", true}});
}

void Engine::mapPushed(const QString &id, bool ok)
{
    const QJsonObject push = m_pushes.take(id);
    QFile::remove(push.value(QLatin1String("file")).toString());
    Phone *p = find(push.value(QLatin1String("phone")).toString());
    if (!p) return;
    QJsonObject &d = m_store.data(p->id);
    QJsonObject threads = d.value(QLatin1String("threads")).toObject();
    for (auto it = threads.begin(); it != threads.end(); ++it) {
        QJsonObject t = it.value().toObject();
        QJsonArray msgs = t.value(QLatin1String("messages")).toArray();
        for (qsizetype i = 0; i < msgs.size(); ++i) {
            QJsonObject m = msgs.at(i).toObject();
            if (m.value(QLatin1String("id")).toString() != id) continue;
            m.insert(QStringLiteral("status"), ok ? QStringLiteral("sent") : QStringLiteral("failed"));
            m.insert(QStringLiteral("id"), QStringLiteral("map-out:%1").arg(nowMs()));
            msgs[i] = m;
            t.insert(QStringLiteral("messages"), msgs);
            *it = t;
            d.insert(QStringLiteral("threads"), threads);
            touched(p->id);
            return;
        }
    }
}

void Engine::pbapNames(Phone &ph, const QString &file)
{
    const QByteArray b = takeFile(m_paths.run + QStringLiteral("/obex"), file, 32 * 1024 * 1024);
    if (b.isEmpty()) return;
    QJsonObject &d = m_store.data(ph.id);
    QJsonObject names, numbers;
    for (const VCardPerson &person : parseVCards(QString::fromUtf8(b))) {
        if (person.name.isEmpty()) continue;
        for (const QString &n : person.numbers) {
            const QString k = numberKey(n);
            if (k.isEmpty()) continue;
            names.insert(k, person.name);
            numbers.insert(k, n);
        }
        if (names.size() > 20000) break;
    }
    d.insert(QStringLiteral("names"), names);
    d.insert(QStringLiteral("numbers"), numbers);
    touched(ph.id);
}
}
