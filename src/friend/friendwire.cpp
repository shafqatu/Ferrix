// SPDX-License-Identifier: GPL-3.0-or-later
#include "friendwire.h"

#include <QHash>
#include <QSet>

#include <cmath>
#include <functional>

namespace friendwire
{
namespace
{
bool unit(const QJsonValue &v) { return v.isDouble() && v.toDouble() >= 0 && v.toDouble() <= 1; }
bool whole(const QJsonValue &v, double least, double most)
{
    return v.isDouble() && v.toDouble() >= least && v.toDouble() <= most && std::floor(v.toDouble()) == v.toDouble();
}
bool units(const QJsonArray &a)
{
    for (const QJsonValue &v : a)
        if (!unit(v)) return false;
    return true;
}
bool at(const QJsonObject &m) { return unit(m[u"x"]) && unit(m[u"y"]); }
bool id(const QJsonObject &m) { return whole(m[u"id"], 0, (1 << 20) - 1); }
bool may(const QJsonValue &v, bool no)
{
    const QString s = v.toString();
    return s == u"see" || s == u"point" || s == u"use" || (no && s == u"no");
}

struct Rule {
    QStringList must, can;
    std::function<bool(const QJsonObject &)> check;
};

const QHash<QString, Rule> &rules(From who)
{
    static const QHash<QString, Rule> helper{
        {"at", {{"x", "y"}, {}, at}},
        {"away", {}},
        {"draw", {{"id", "p"}, {}, [](const QJsonObject &m) {
             const QJsonArray p = m[u"p"].toArray();
             return id(m) && p.size() >= 2 && p.size() % 2 == 0 && p.size() <= 2 * kMaxPoints && units(p);
         }}},
        {"ring", {{"id", "x", "y"}, {}, [](const QJsonObject &m) { return id(m) && at(m); }}},
        {"note", {{"id", "x", "y", "s"}, {}, [](const QJsonObject &m) { return id(m) && at(m) && plainWords(m[u"s"].toString(), kMaxText, true); }}},
        {"clear", {}},
        {"ask", {}},
        {"give", {}},
        {"move", {{"x", "y"}, {}, at}},
        {"button", {{"n", "on"}, {}, [](const QJsonObject &m) { return whole(m[u"n"], 1, 3) && m[u"on"].isBool(); }}},
        {"wheel", {{"x", "y"}, {}, [](const QJsonObject &m) {
             return m[u"x"].isDouble() && m[u"y"].isDouble() && std::abs(m[u"x"].toDouble()) <= 100 && std::abs(m[u"y"].toDouble()) <= 100;
         }}},
        {"key", {{"n", "on"}, {"s"}, [](const QJsonObject &m) {
             return whole(m[u"n"], 1, kMaxKey) && m[u"on"].isBool()
                    && (!m.contains(u"s") || m[u"s"].toString() == u" " || plainWords(m[u"s"].toString(), 1));
         }}},
        {"file", {{"id", "s", "len"}, {}, [](const QJsonObject &m) { return id(m) && goodFileName(m[u"s"].toString()) && whole(m[u"len"], 1, double(kMaxFile)); }}},
        {"file-end", {{"id"}, {}, id}},
        {"file-off", {{"id"}, {}, id}},
    };
    static const QHash<QString, Rule> helped{
        {"hello", {{"s", "may"}, {}, [](const QJsonObject &m) { return goodName(m[u"s"].toString()) && may(m[u"may"], false); }}},
        {"may", {{"may"}, {"len"}, [](const QJsonObject &m) { return may(m[u"may"], true) && (!m.contains(u"len") || whole(m[u"len"], 0, 600)); }}},
        {"paused", {{"on"}, {}, [](const QJsonObject &m) { return m[u"on"].isBool(); }}},
        {"covered", {{"r"}, {}, [](const QJsonObject &m) {
             const QJsonArray r = m[u"r"].toArray();
             return m[u"r"].isArray() && r.size() % 4 == 0 && r.size() <= 4 * kMaxRects && units(r);
         }}},
        {"size", {{"x", "y"}, {}, [](const QJsonObject &m) {
             return m[u"x"].toDouble() >= 16 && m[u"x"].toDouble() <= 16384 && m[u"y"].toDouble() >= 16 && m[u"y"].toDouble() <= 16384;
         }}},
        {"clear", {}},
        {"file-yes", {{"id"}, {}, id}},
        {"file-no", {{"id"}, {}, id}},
        {"file-done", {{"id"}, {}, id}},
    };
    return who == From::Friend ? helper : helped;
}
}

bool plainWords(const QString &text, int most, bool lines)
{
    const QList<uint> all = text.toUcs4();
    if (all.size() > most || text.trimmed().isEmpty()) return false;
    for (uint c : all) {
        if (c == '\n' && lines) continue;
        const QChar::Category cat = QChar::category(c);
        if (cat == QChar::Other_Control || cat == QChar::Other_Surrogate || cat == QChar::Separator_Line || cat == QChar::Separator_Paragraph || c == 0xFFFD) return false;
        if ((c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069) || c == 0x200E || c == 0x200F) return false;
    }
    return true;
}

// (no "<": a name is shown in many places, and never as anything but a name)
bool goodName(const QString &name) { return plainWords(name, kMaxName) && !name.contains(u'<'); }

bool goodFileName(const QString &name)
{
    return plainWords(name, 120) && name == name.trimmed() && !name.contains(u'/') && !name.contains(u'\\') && !name.startsWith(u'.') && !name.startsWith(u'-');
}

bool right(const QJsonObject &m, From who)
{
    if (!m[u"t"].isString()) return false;
    const auto &all = rules(who);
    const auto r = all.constFind(m[u"t"].toString());
    if (r == all.constEnd()) return false;
    int known = 1;
    for (const QString &f : r->must) {
        if (!m.contains(f)) return false;
        ++known;
    }
    for (const QString &f : r->can) known += m.contains(f) ? 1 : 0;
    return known == m.size() && (!r->check || r->check(m));
}
}
