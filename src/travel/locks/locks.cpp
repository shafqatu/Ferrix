// SPDX-License-Identifier: GPL-3.0-or-later
#include "locks.h"

#include <algorithm>

namespace travel
{
const QStringList &Locks::names()
{
    static const QStringList n{QStringLiteral("usb"), QStringLiteral("finger"), QStringLiteral("idle"), QStringLiteral("vpn"), QStringLiteral("hidden")};
    return n;
}

void Locks::load(const QJsonObject &saved)
{
    m_people.clear();
    for (auto it = saved.begin(); it != saved.end(); ++it) {
        bool number = false;
        const uint uid = it.key().toUInt(&number);
        if (!number || uid < 1000) continue;
        const QJsonObject o = it.value().toObject();
        Person p;
        p.away = o.value(QLatin1String("away")).toBool();
        for (const QString &n : names()) if (!o.value(n).toBool(true)) p.off.insert(n, true);
        m_people.insert(uid, p);
    }
}

QJsonObject Locks::saved() const
{
    QJsonObject out;
    for (auto it = m_people.begin(); it != m_people.end(); ++it) out.insert(QString::number(it.key()), toJson(it.key()));
    return out;
}

bool Locks::anyone(const QString &lock) const
{
    return std::any_of(m_people.begin(), m_people.end(), [&](const Person &p) { return p.has(lock); });
}

bool Locks::setAway(uint uid, bool away)
{
    if (uid < 1000 || m_people.value(uid).away == away) return false;
    m_people[uid].away = away;
    return true;
}

bool Locks::setWanted(uint uid, const QString &lock, bool on)
{
    if (uid < 1000 || !names().contains(lock) || m_people.value(uid).wants(lock) == on) return false;
    if (on) m_people[uid].off.remove(lock);
    else m_people[uid].off.insert(lock, true);
    return true;
}

QJsonObject Locks::toJson(uint uid) const
{
    const Person p = m_people.value(uid);
    QJsonObject o{{"away", p.away}};
    for (const QString &n : names()) o.insert(n, p.wants(n));
    return o;
}
}
