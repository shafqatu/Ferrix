#include "displays.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <cmath>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

DisplayConfig::DisplayConfig(QObject *parent) : QObject(parent) { refresh(); }

static QString settingsPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/ferrix/displays.json";
}

void DisplayConfig::refresh()
{
    m_outputs.clear();
    const QString exe = QStandardPaths::findExecutable("wlr-randr");
    if (exe.isEmpty() || qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")) {
        m_available = false;
        m_error = exe.isEmpty() ? tr("wlr-randr isn't installed.") : tr("Screens can only be changed inside a Ferrix session.");
        emit changed();
        return;
    }
    QProcess p;
    p.start(exe, {"--json"});
    p.waitForFinished(4000);
    const QJsonArray list = QJsonDocument::fromJson(p.readAllStandardOutput()).array();
    if (p.exitCode() != 0 || list.isEmpty()) {
        m_available = false;
        m_error = tr("The compositor didn't list any screens.");
        emit changed();
        return;
    }
    for (const QJsonValue &v : list) {
        const QJsonObject o = v.toObject();
        QVariantList modes;
        QVariantMap current;
        for (const QJsonValue &mv : o.value("modes").toArray()) {
            const QJsonObject m = mv.toObject();
            const int w = m.value("width").toInt(), h = m.value("height").toInt();
            const double hz = m.value("refresh").toDouble();
            const QVariantMap mode{{"width", w}, {"height", h}, {"refresh", hz},
                                   {"id", QString("%1x%2@%3").arg(w).arg(h).arg(QString::number(hz, 'f', 3))},
                                   {"preferred", m.value("preferred").toBool()}, {"current", m.value("current").toBool()}};
            modes << mode;
            if (mode.value("current").toBool()) current = mode;
        }
        const QJsonObject pos = o.value("position").toObject();
        const QJsonObject phys = o.value("physical_size").toObject();
        const double inches = std::sqrt(std::pow(phys.value("width").toDouble(), 2) + std::pow(phys.value("height").toDouble(), 2)) / 25.4;
        QString title = (o.value("make").toString() + " " + o.value("model").toString()).trimmed();
        if (title.isEmpty() || title == "Unknown Unknown") title = o.value("name").toString();
        const QString name = o.value("name").toString();
        const bool builtIn = name.startsWith("eDP") || name.startsWith("LVDS") || name.startsWith("DSI");
        m_outputs << QVariantMap{{"name", name}, {"title", title}, {"description", o.value("description").toString()},
                                 {"builtIn", builtIn}, {"enabled", o.value("enabled").toBool()},
                                 {"x", pos.value("x").toInt()}, {"y", pos.value("y").toInt()},
                                 {"scale", o.value("scale").toDouble(1.0)}, {"inches", inches > 3 ? qRound(inches) : 0},
                                 {"current", current}, {"modes", modes}};
    }
    m_available = true;
    m_error.clear();
    emit changed();
}

QString DisplayConfig::apply(const QString &name, const QString &mode, double scale, int x, int y)
{
    QStringList args{"--output", name};
    QVariantMap saved;
    if (!mode.isEmpty()) {
        static const QRegularExpression re("^(\\d+)x(\\d+)@([0-9.]+)$");
        const auto m = re.match(mode);
        if (!m.hasMatch()) return tr("That isn't a screen mode.");
        args << "--mode" << QString("%1x%2@%3Hz").arg(m.captured(1), m.captured(2), m.captured(3));
        saved["mode"] = mode;
    }
    if (scale > 0) {
        if (scale < 0.5 || scale > 4) return tr("Scale must be between 50% and 400%.");
        args << "--scale" << QString::number(scale, 'f', 2);
        saved["scale"] = scale;
    }
    if (x >= 0 && y >= 0) { args << "--pos" << QString("%1,%2").arg(x).arg(y); saved["x"] = x; saved["y"] = y; }
    QProcess p;
    p.start("wlr-randr", args);
    p.waitForFinished(5000);
    if (p.exitCode() != 0) {
        const QString err = QString::fromUtf8(p.readAllStandardError()).trimmed();
        return err.isEmpty() ? tr("The screen didn't accept the change.") : tr("The screen didn't accept the change: %1").arg(err);
    }
    remember(name, saved);
    refresh();
    return {};
}

void DisplayConfig::remember(const QString &name, const QVariantMap &settings)
{
    QJsonObject all;
    QFile f(settingsPath());
    if (f.open(QIODevice::ReadOnly)) all = QJsonDocument::fromJson(f.read(64 * 1024)).object();
    f.close();
    QJsonObject o = all.value(name).toObject();
    for (auto it = settings.begin(); it != settings.end(); ++it) o[it.key()] = QJsonValue::fromVariant(it.value());
    all[name] = o;
    QDir().mkpath(QFileInfo(settingsPath()).path());
    QSaveFile out(settingsPath());
    if (out.open(QIODevice::WriteOnly)) { out.write(QJsonDocument(all).toJson()); out.commit(); }
}
