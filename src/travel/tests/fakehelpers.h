#pragma once
// SPDX-License-Identifier: GPL-3.0-or-later
// A stand-in for the engine's helpers: a keyring, accounts and traces that are
// plain files in a folder, so a test can compare them byte for byte too.
#include "trip.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

#include <unistd.h>

struct FakeHelpers : travel::Helpers
{
    QByteArray world;                                    // keyring.json {"id": "secret"…}, traces.json
    explicit FakeHelpers(QByteArray w) : world(std::move(w)) {}
    QJsonObject read(const char *n) const { return QJsonDocument::fromJson(travel::readFile(world + '/' + n)).object(); }
    // As most programs save: the old file or the new one, and nobody waits for the disk
    void write(const char *n, const QJsonObject &o) const
    {
        const QString path = QString::fromLocal8Bit(world + '/' + n);
        QFile f(path + QStringLiteral(".new"));
        if (!f.open(QIODevice::WriteOnly)) return;
        f.write(QJsonDocument(o).toJson());
        f.close();
        ::rename(f.fileName().toLocal8Bit().constData(), path.toLocal8Bit().constData());
    }

    travel::Outcome passwordsOut(const QByteArray &file, const QByteArray &password, travel::Job *job) override
    {
        QJsonObject all = read("keyring.json"), out;
        for (auto it = all.begin(); it != all.end(); ++it) if (!job->come.contains(it.key())) out.insert(it.key(), it.value());
        job->passwordsHome = int(out.size());
        job->passwordsHere = int(all.size() - out.size());
        write("handed.json", {{"ids", QJsonArray::fromStringList(out.keys())}});
        travel::writeFile(file, QJsonDocument(QJsonObject{{"pw", QString::fromUtf8(password)}, {"items", out}}).toJson());
        return travel::Outcome::good();
    }
    travel::Outcome passwordsForget(const travel::Job &) override
    {
        QJsonObject all = read("keyring.json");
        for (const QJsonValue &v : read("handed.json").value("ids").toArray()) all.remove(v.toString());
        write("keyring.json", all);
        travel::checkpoint("forgot");
        return travel::Outcome::good();
    }
    travel::Outcome passwordsBack(const QByteArray &file, const QByteArray &password, QJsonObject *report) override
    {
        const QJsonObject o = QJsonDocument::fromJson(travel::readFile(file)).object();
        if (o.value("pw").toString().toUtf8() != password) return travel::Outcome::bad("password", "no");
        QJsonObject all = read("keyring.json");
        const QJsonObject in = o.value("items").toObject();
        for (auto it = in.begin(); it != in.end(); ++it) if (!all.contains(it.key())) all.insert(it.key(), it.value());
        write("keyring.json", all);
        travel::checkpoint("remembered");
        report->insert("passwords", int(in.size()));
        return travel::Outcome::good();
    }
    travel::Outcome collect(const QByteArray &parcel, travel::Job *) override
    {
        travel::writeFile(parcel + "/traces.json", QJsonDocument(read("traces.json")).toJson());
        return travel::Outcome::good();
    }
    travel::Outcome clear(const QByteArray &parcel, const travel::Job &) override
    {
        if (travel::readFile(parcel + "/traces.json").isEmpty()) return travel::Outcome::bad("other", "the parcel went too early");
        ::unlink((world + "/traces.json").constData());
        travel::checkpoint("cleared");
        return travel::Outcome::good();
    }
    travel::Outcome putBack(const QByteArray &parcel, const travel::Job &, QJsonObject *) override
    {
        write("traces.json", QJsonDocument::fromJson(travel::readFile(parcel + "/traces.json")).object());
        travel::checkpoint("put-back");
        return travel::Outcome::good();
    }
    QList<QByteArray> places() const override { return {world}; }
    bool sweep(const std::function<void(qint64, qint64)> &progress, const std::function<bool()> &) override { progress(1, 1); return true; }
};
