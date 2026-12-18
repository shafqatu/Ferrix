// SPDX-License-Identifier: GPL-3.0-or-later
#include "tracestext.h"

#include "files.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUrl>

namespace travel
{
TextTraces::TextTraces(const QStringList &folders) : m_folders(folders)
{
    for (const QString &f : folders) {
        m_plain << f.toUtf8();
        m_links << QUrl::fromLocalFile(f).toEncoded().mid(7);      // after "file://"
        const QByteArray plainer = percent(f.toUtf8());
        if (plainer != m_links.last()) m_links << plainer;
    }
}

bool TextTraces::mentions(const QString &text) const
{
    if (!text.startsWith(u'/') && !text.startsWith(QLatin1String("file:"))) return false;
    const QString path = text.startsWith(QLatin1String("file:")) ? QUrl(text).toLocalFile() : text;
    for (const QString &f : m_folders)
        if (path == f || path.startsWith(f + u'/')) return true;
    return false;
}

bool TextTraces::mentionsIn(const QByteArray &line) const
{
    auto in = [&](const QByteArray &f) {
        for (qsizetype at = line.indexOf(f); at >= 0; at = line.indexOf(f, at + 1)) {
            const qsizetype end = at + f.size();
            if (end == line.size() || QByteArray("/ \t\"'<>&?#\r\n,;)]}").contains(line.at(end))) return true;
        }
        return false;
    };
    for (const QByteArray &f : m_plain) if (in(f)) return true;
    for (const QByteArray &f : m_links) if (in(f)) return true;
    return false;
}

bool TextTraces::mentionsDeep(const QJsonValue &v) const
{
    if (v.isString()) return mentions(v.toString());
    if (v.isArray()) {
        for (const QJsonValue &i : v.toArray()) if (mentionsDeep(i)) return true;
        return false;
    }
    const QJsonObject o = v.toObject();
    for (auto it = o.begin(); it != o.end(); ++it) if (mentions(it.key()) || mentionsDeep(it.value())) return true;
    return false;
}

QJsonValue TextTraces::strip(const QJsonValue &v, const QJsonArray &at, QJsonArray *removed) const
{
    auto below = [&](const QJsonValue &step) { QJsonArray a = at; a.append(step); return a; };
    if (v.isArray()) {
        QJsonArray out;
        const QJsonArray in = v.toArray();
        for (int i = 0; i < in.size(); ++i) {
            if (mentionsDeep(in.at(i))) removed->append(QJsonObject{{"at", at}, {"i", i}, {"value", in.at(i)}});
            else out.append(in.at(i));
        }
        return out;
    }
    if (v.isObject()) {
        QJsonObject out;
        const QJsonObject in = v.toObject();
        for (auto it = in.begin(); it != in.end(); ++it) {
            if (mentions(it.key()) || (it.value().isString() && mentions(it.value().toString())))
                removed->append(QJsonObject{{"at", at}, {"key", it.key()}, {"value", it.value()}});
            else out.insert(it.key(), strip(it.value(), below(it.key()), removed));
        }
        return out;
    }
    return v;
}

QByteArray TextTraces::fromJson(const QByteArray &text, QJsonObject *removed) const
{
    const QJsonDocument doc = QJsonDocument::fromJson(text);
    if (doc.isNull()) return text;
    QJsonArray gone;
    const QJsonValue rest = strip(doc.isArray() ? QJsonValue(doc.array()) : QJsonValue(doc.object()), {}, &gone);
    if (gone.isEmpty()) return text;
    removed->insert("entries", gone);
    return doc.isArray() ? QJsonDocument(rest.toArray()).toJson() : QJsonDocument(rest.toObject()).toJson();
}

namespace
{
QJsonValue putIn(QJsonValue v, const QJsonArray &at, int depth, const QJsonObject &entry)
{
    if (depth < at.size()) {
        QJsonObject o = v.toObject();
        const QString key = at.at(depth).toString();
        o.insert(key, putIn(o.value(key), at, depth + 1, entry));
        return o;
    }
    if (entry.contains("key")) {
        if (!v.isObject() && !v.isUndefined() && !v.isNull()) return v;
        QJsonObject o = v.toObject();
        if (!o.contains(entry.value("key").toString())) o.insert(entry.value("key").toString(), entry.value("value"));
        return o;
    }
    if (!v.isArray() && !v.isUndefined() && !v.isNull()) return v;
    QJsonArray a = v.toArray();
    for (const QJsonValue &have : std::as_const(a)) if (have == entry.value("value")) return a;
    a.insert(std::min<qsizetype>(entry.value("i").toInt(), a.size()), entry.value("value"));
    return a;
}
}

QByteArray TextTraces::intoJson(const QByteArray &text, const QJsonObject &removed) const
{
    const QJsonArray entries = removed.value("entries").toArray();
    if (entries.isEmpty()) return text;
    const QJsonDocument doc = QJsonDocument::fromJson(text);
    QJsonValue v = doc.isArray() ? QJsonValue(doc.array()) : doc.isObject() ? QJsonValue(doc.object()) : QJsonValue();
    for (const QJsonValue &e : entries) v = putIn(v, e.toObject().value("at").toArray(), 0, e.toObject());
    return v.isArray() ? QJsonDocument(v.toArray()).toJson() : QJsonDocument(v.toObject()).toJson();
}

QByteArray TextTraces::fromLines(const QByteArray &text, QByteArray *removed) const
{
    QByteArray out;
    for (qsizetype at = 0; at < text.size();) {
        const qsizetype nl = text.indexOf('\n', at);
        const QByteArray line = text.mid(at, (nl < 0 ? text.size() : nl + 1) - at);
        (mentionsIn(line) ? *removed : out) += line;
        at += line.size();
    }
    return out;
}

QByteArray TextTraces::intoLines(const QByteArray &text, const QByteArray &removed) const
{
    const QList<QByteArray> have = text.split('\n');
    QByteArray back;
    for (const QByteArray &line : removed.split('\n'))
        if (!line.isEmpty() && !have.contains(line)) back += line + '\n';
    return back + text;                                    // what happened before the trip comes before it
}

QByteArray TextTraces::fromXbel(const QByteArray &text, QByteArray *removed) const
{
    static const QRegularExpression one(QStringLiteral("[ \\t]*<bookmark\\b.*?</bookmark>[ \\t]*\\n?"), QRegularExpression::DotMatchesEverythingOption);
    QString in = QString::fromUtf8(text), out;
    qsizetype at = 0;
    for (auto it = one.globalMatch(in); it.hasNext();) {
        const auto m = it.next();
        const QByteArray mark = m.captured().toUtf8();
        out += in.mid(at, m.capturedStart() - at);
        if (mentionsIn(mark)) *removed += mark;
        else out += m.captured();
        at = m.capturedEnd();
    }
    return removed->isEmpty() ? text : (out + in.mid(at)).toUtf8();
}

QByteArray TextTraces::intoXbel(const QByteArray &text, const QByteArray &removed) const
{
    static const QRegularExpression one(QStringLiteral("[ \\t]*<bookmark\\b.*?</bookmark>[ \\t]*\\n?"), QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression href(QStringLiteral("href=\"([^\"]*)\""));
    QByteArray back;
    const QString in = QString::fromUtf8(removed);
    for (auto it = one.globalMatch(in); it.hasNext();) {
        const QString mark = it.next().captured();
        if (!text.contains("\"" + href.match(mark).captured(1).toUtf8() + "\"")) back += mark.toUtf8();
    }
    const qsizetype end = text.lastIndexOf("</xbel>");
    return end < 0 || back.isEmpty() ? text : text.left(end) + back + text.mid(end);
}
}
