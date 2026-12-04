// Runs as records, the run folders, and the small helpers both the runner and
// the app need (folders, names, the files a starter without files uses).
#include "run.h"

#include "catalog.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>

namespace wf
{
QJsonObject NodeResult::toJson() const
{
    QJsonObject o{{"id", id}, {"in", in}, {"out", out}, {"no", no}, {"ms", ms}};
    if (!error.isEmpty()) o.insert("error", error);
    if (!code.isEmpty()) o.insert("code", code);
    if (!notes.isEmpty()) o.insert("notes", QJsonArray::fromStringList(notes));
    if (!samples.isEmpty()) o.insert("samples", QJsonArray::fromVariantList(samples));
    return o;
}

NodeResult NodeResult::fromJson(const QJsonObject &o)
{
    NodeResult r;
    r.id = o.value("id").toString();
    r.in = o.value("in").toInt();
    r.out = o.value("out").toInt();
    r.no = o.value("no").toInt();
    r.ms = qint64(o.value("ms").toDouble());
    r.error = o.value("error").toString();
    r.code = o.value("code").toString();
    for (const QJsonValue &v : o.value("notes").toArray()) r.notes.append(v.toString());
    r.samples = o.value("samples").toArray().toVariantList();
    return r;
}

QJsonObject RunResult::toJson() const
{
    QJsonArray nd;
    for (const NodeResult &n : nodes) nd.append(n.toJson());
    QJsonObject o{{"run", runId}, {"flow", flowId}, {"at", at}, {"ended", ended}, {"by", by}, {"files", files}, {"skipped", skipped},
                  {"ok", ok}, {"tried", tried}, {"nodes", nd}, {"outputs", QJsonArray::fromStringList(outputs)}};
    if (!stoppedAt.isEmpty()) o.insert("stoppedAt", stoppedAt);
    if (!why.isEmpty()) o.insert("why", why);
    if (!keep.isEmpty()) o.insert("keep", keep);
    return o;
}

RunResult RunResult::fromJson(const QJsonObject &o)
{
    RunResult r;
    r.runId = o.value("run").toString();
    r.flowId = o.value("flow").toString();
    r.at = qint64(o.value("at").toDouble());
    r.ended = qint64(o.value("ended").toDouble());
    r.by = o.value("by").toString();
    r.files = o.value("files").toInt();
    r.skipped = o.value("skipped").toInt();
    r.ok = o.value("ok").toBool();
    r.tried = o.value("tried").toBool();
    r.stoppedAt = o.value("stoppedAt").toString();
    r.why = o.value("why").toString();
    r.keep = o.value("keep").toString();
    for (const QJsonValue &v : o.value("nodes").toArray()) r.nodes.append(NodeResult::fromJson(v.toObject()));
    for (const QJsonValue &v : o.value("outputs").toArray()) r.outputs.append(v.toString());
    return r;
}

namespace
{
QString runsFile(const QString &flowId) { return stateDir() + QStringLiteral("/runs/") + flowId + QStringLiteral(".jsonl"); }
}

bool appendRunRecord(const RunResult &run)
{
    if (!validId(run.flowId) || run.tried) return false;
    QDir().mkpath(stateDir() + QStringLiteral("/runs"));
    QFile f(runsFile(run.flowId));
    // Keep the file small: past 400 runs, the oldest half goes
    if (f.size() > 400 * 4096) {
        QList<RunResult> keep = runsOf(run.flowId, 200);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            for (int i = keep.size() - 1; i >= 0; --i) f.write(QJsonDocument(keep.at(i).toJson()).toJson(QJsonDocument::Compact) + '\n');
            f.close();
        }
    }
    if (!f.open(QIODevice::Append)) return false;
    return f.write(QJsonDocument(run.toJson()).toJson(QJsonDocument::Compact) + '\n') > 0;
}

QList<RunResult> runsOf(const QString &flowId, int last)
{
    QList<RunResult> out;
    QFile f(runsFile(flowId));
    if (!validId(flowId) || !f.open(QIODevice::ReadOnly)) return out;
    const QList<QByteArray> lines = f.readAll().split('\n');
    for (int i = lines.size() - 1; i >= 0 && out.size() < last; --i) {
        if (lines.at(i).trimmed().isEmpty()) continue;
        const QJsonDocument d = QJsonDocument::fromJson(lines.at(i));
        if (d.isObject()) out.append(RunResult::fromJson(d.object()));
    }
    return out;
}

void cleanWorkRoot()
{
    const QDateTime old = QDateTime::currentDateTime().addDays(-7), tries = QDateTime::currentDateTime().addDays(-1);
    const QFileInfoList dirs = QDir(workRoot()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &d : dirs) {
        const bool isTry = d.fileName().startsWith(QLatin1String("try-"));
        if (d.lastModified() < (isTry ? tries : old)) QDir(d.absoluteFilePath()).removeRecursively();
    }
}

QString folderPath(const QString &setting)
{
    QString p = setting.trimmed();
    if (p == QLatin1String("~")) return QDir::homePath();
    if (p.startsWith(QLatin1String("~/"))) p = QDir::homePath() + p.mid(1);
    if (!p.startsWith(u'/')) p = QDir::homePath() + u'/' + p;
    return QDir::cleanPath(p);
}

QString patternName(const QString &pattern, const QString &stem, int n, int total)
{
    QString p = pattern.trimmed().isEmpty() ? QStringLiteral("{name}") : pattern;
    const int width = qMax(3, int(QString::number(qMax(total, n)).size()));
    p.replace(QStringLiteral("{name}"), stem);
    p.replace(QStringLiteral("{n}"), QString::number(n).rightJustified(width, u'0'));
    p.replace(QStringLiteral("{date}"), QDate::currentDate().toString(Qt::ISODate));
    // Not a path: slashes and the like become dashes
    for (QChar &c : p)
        if (c == u'/' || c == u'\\' || c.unicode() < 32) c = u'-';
    p = p.trimmed();
    if (p.isEmpty() || p == QLatin1String(".") || p == QLatin1String("..")) p = stem.isEmpty() ? QStringLiteral("file") : stem;
    return p.left(200);
}

QStringList filesToUse(const Flow &flow)
{
    QStringList out;
    const Node *st = flow.start();
    if (!st) return out;
    const QVariantMap s = withDefaults(*st);
    const QString from = s.value("from").toString();
    if (from.trimmed().isEmpty()) return out;
    const QString dir = folderPath(from);
    qint64 since = 0;
    if (s.value("which").toString() != QLatin1String("all")) {
        // New since the last run that went through (or since the workflow was made)
        for (const RunResult &r : runsOf(flow.id, 50))
            if (r.ok) { since = r.at; break; }
        if (!since) since = flow.made;
    }
    QDirIterator it(dir, QDir::Files | QDir::NoDotAndDotDot);
    while (it.hasNext()) {
        const QString path = it.next();
        const QFileInfo fi(path);
        if (fi.fileName().startsWith(u'.')) continue;
        if (since && fi.lastModified().toMSecsSinceEpoch() <= since && fi.birthTime().toMSecsSinceEpoch() <= since) continue;
        out.append(path);
        if (out.size() >= 5000) break;
    }
    out.sort();
    return out;
}
}
