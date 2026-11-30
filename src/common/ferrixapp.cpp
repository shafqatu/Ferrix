#include "ferrixapp.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QStandardPaths>
#include <QWindow>
#include <QtQml>

namespace ferrix
{
bool gpuAccelerated()
{
    // The same answer as /usr/bin/ferrix-gpu-accelerated and the shell.
    const QDir drm("/sys/class/drm");
    for (const QString &card : drm.entryList({"card*"}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (card.contains('-')) continue;
        const QString driver = QFileInfo(QFile::symLinkTarget(drm.filePath(card + "/device/driver"))).fileName();
        if (driver.isEmpty()) continue;
        static const QStringList software{"virtio_gpu", "virtio-pci", "bochs-drm", "bochs", "simpledrm",
                                          "simple-framebuffer", "vkms", "cirrus", "vboxvideo", "vmwgfx"};
        return !software.contains(driver);
    }
    return false;
}

void prepareRendering()
{
    if (!gpuAccelerated() && !qEnvironmentVariableIsSet("QT_QUICK_BACKEND"))
        qputenv("QT_QUICK_BACKEND", "software");
}

Appearance::Appearance(QObject *parent) : QObject(parent)
{
    m_gpu = gpuAccelerated();
    m_path = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/ferrix/shell.json";
    // The shell replaces the file when it saves, so the folder is watched
    // too, and reads are batched.
    m_reload.setSingleShot(true);
    m_reload.setInterval(150);
    connect(&m_reload, &QTimer::timeout, this, [this] { load(); watch(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_reload, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_reload, qOverload<>(&QTimer::start));
    load();
    watch();
}

void Appearance::watch()
{
    const QString dir = QFileInfo(m_path).path();
    QDir().mkpath(dir);
    if (!m_watcher.directories().contains(dir)) m_watcher.addPath(dir);
    if (QFile::exists(m_path) && !m_watcher.files().contains(m_path)) m_watcher.addPath(m_path);
}

void Appearance::load()
{
    QFile f(m_path);
    QJsonObject o;
    if (f.open(QIODevice::ReadOnly)) o = QJsonDocument::fromJson(f.read(64 * 1024)).object();

    static const QStringList themes{"Frosted", "Glass", "Gel", "Unix Classic", "Gray Classic", "Mono"};
    const QString theme = o.value("theme").toString("Frosted");
    const QString effects = o.value("effects").toString("Auto");
    const QString level = effects == "Auto" ? (m_gpu ? "Full" : "Basic")
                        : (QStringList{"Full", "Balanced", "Basic"}.contains(effects) ? effects : "Basic");
    const QString accent = o.value("accent").toString();
    const bool reduce = o.value("reduceMotion").toBool(false);

    const QString t = themes.contains(theme) ? theme : "Frosted";
    if (t == m_theme && accent == m_accent && level == m_level && reduce == m_reduceMotion) return;
    m_theme = t;
    m_accent = accent;
    m_level = level;
    m_reduceMotion = reduce;
    emit changed();
}

void WindowControl::startMove(QWindow *window)
{
    if (window) window->startSystemMove();
}

void WindowControl::toggleMaximize(QWindow *window)
{
    if (!window) return;
    if (window->visibility() == QWindow::Maximized) window->showNormal();
    else window->showMaximized();
}

void WindowControl::minimize(QWindow *window)
{
    if (window) window->showMinimized();
}

void registerAppTypes(QQmlApplicationEngine &engine)
{
    auto *appearance = new Appearance(&engine);
    auto *control = new WindowControl(&engine);
    qmlRegisterSingletonInstance("Ferrix.App", 1, 0, "Appearance", appearance);
    qmlRegisterSingletonInstance("Ferrix.App", 1, 0, "WindowControl", control);
}
}
