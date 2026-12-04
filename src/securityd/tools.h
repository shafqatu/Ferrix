// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Small helpers for the network parts (VPN, hotspot, metered networks): run a
// program and wait, read and write small files, JSON in one line.
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QString>
#include <QStringList>

namespace tools {

struct Ran {
    bool ok = false;
    QByteArray out, err;
};

// Runs a program and waits (it never needs a shell)
inline Ran run(const QString &program, const QStringList &args, const QByteArray &input = {}, int ms = 10000)
{
    Ran r;
    QProcess p;
    p.start(program, args);
    if (!p.waitForStarted(3000)) { r.err = "can't start " + program.toUtf8(); return r; }
    if (!input.isEmpty()) p.write(input);
    p.closeWriteChannel();
    if (!p.waitForFinished(ms)) { p.kill(); p.waitForFinished(1000); r.err = "timed out"; return r; }
    r.out = p.readAllStandardOutput();
    r.err = p.readAllStandardError();
    r.ok = p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    return r;
}

inline QByteArray readFile(const QString &path, qint64 max = 1 << 20)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.read(max) : QByteArray();
}

inline QString readLine(const QString &path) { return QString::fromUtf8(readFile(path, 4096)).trimmed(); }

// Written whole or not at all; mode as in chmod (0600, 0640, 0644)
inline bool writeFile(const QString &path, const QByteArray &data, int mode = 0600)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(data);
    if (!f.commit()) return false;
    QFile::Permissions p;
    if (mode & 0400) p |= QFileDevice::ReadOwner;
    if (mode & 0200) p |= QFileDevice::WriteOwner;
    if (mode & 0040) p |= QFileDevice::ReadGroup;
    if (mode & 0004) p |= QFileDevice::ReadOther;
    QFile::setPermissions(path, p);
    return true;
}

inline QString json(const QJsonObject &o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }
inline QJsonObject object(const QString &s) { return QJsonDocument::fromJson(s.toUtf8()).object(); }
inline QJsonObject readJson(const QString &path) { return QJsonDocument::fromJson(readFile(path, 16 << 20)).object(); }
inline qint64 now() { return QDateTime::currentSecsSinceEpoch(); }

// Bytes a network interface has moved since it appeared: received, sent
inline QPair<qint64, qint64> ifaceBytes(const QString &iface)
{
    const QString base = QStringLiteral("/sys/class/net/%1/statistics/").arg(iface);
    return {readLine(base + QStringLiteral("rx_bytes")).toLongLong(), readLine(base + QStringLiteral("tx_bytes")).toLongLong()};
}

}   // namespace tools
