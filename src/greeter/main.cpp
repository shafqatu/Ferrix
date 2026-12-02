#include <QImage>
#include <QQuickWindow>
#include <QTimer>
// ferrix-greeter: the Ferrix login screen. Started by greetd inside cage.
#include "fullframes.h"
#include "greeter.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>

// True when a real GPU driver is bound to the first DRM card. Without one,
// Qt Quick draws with its software renderer (plain shared-memory buffers),
// which is faster and more reliable than OpenGL on a CPU rasterizer.
static bool gpuAccelerated()
{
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

int main(int argc, char *argv[])
{
    if (!gpuAccelerated() && !qEnvironmentVariableIsSet("QT_QUICK_BACKEND"))
        qputenv("QT_QUICK_BACKEND", "software");

    QGuiApplication app(argc, argv);
    app.setApplicationName("ferrix-greeter");
    app.setDesktopFileName("org.ferrix.Greeter");
    QIcon::setFallbackThemeName("Adwaita");
    QIcon::setThemeName("Papirus");

    QQmlApplicationEngine engine;
    engine.loadFromModule("Ferrix.Greeter", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    // For tests: FERRIX_SNAPSHOT=/path.png saves the screen after a moment and quits
    if (const QString shot = qEnvironmentVariable("FERRIX_SNAPSHOT"); !shot.isEmpty())
        QTimer::singleShot(3000, [shot] {
            for (QWindow *w : QGuiApplication::topLevelWindows())
                if (auto *qw = qobject_cast<QQuickWindow *>(w)) { qw->grabWindow().save(shot); break; }
            QCoreApplication::quit();
        });
    return app.exec();
}
