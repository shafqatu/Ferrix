// ferrix-lock: Ferrix's own lock screen, drawn like the login screen, in
// swaylock's place (swayidle runs it on idle, before sleep, Super+L and the
// Lock button through "loginctl lock-session"). It holds the compositor's
// session lock (sessionlock.h): only its windows show and get input, and if it
// crashes or is killed the session stays locked. Unlocking is "password or
// finger" (lockscreen.h → ferrix-lock-auth → PAM "ferrix-lock").
//
//   ferrix-lock          lock now; return when unlocked
//   ferrix-lock -f       return as soon as the screen is locked (as swaylock -f),
//                        so swayidle can let the computer sleep
//   FERRIX_LOCK_DEMO=waiting|missed|restart|misses FERRIX_SNAPSHOT=/x.png ferrix-lock
//                        a picture of the lock screen for the docs, no lock
#include "lockscreen.h"
#include "sessionlock.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <unistd.h>

namespace
{
int g_readyFd = -1;

// True when a real GPU driver is bound to the first DRM card (as the login
// screen decides): otherwise Qt Quick draws in software, which is faster and
// more reliable than OpenGL on a CPU rasterizer, and a lock screen must draw
bool gpuAccelerated()
{
    const QDir drm(QStringLiteral("/sys/class/drm"));
    for (const QString &card : drm.entryList({QStringLiteral("card*")}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (card.contains(u'-')) continue;
        const QString driver = QFileInfo(QFile::symLinkTarget(drm.filePath(card + QStringLiteral("/device/driver")))).fileName();
        if (driver.isEmpty()) continue;
        static const QStringList software{QStringLiteral("virtio_gpu"), QStringLiteral("virtio-pci"), QStringLiteral("bochs-drm"),
                                          QStringLiteral("bochs"), QStringLiteral("simpledrm"), QStringLiteral("simple-framebuffer"),
                                          QStringLiteral("vkms"), QStringLiteral("cirrus"), QStringLiteral("vboxvideo"), QStringLiteral("vmwgfx")};
        return !software.contains(driver);
    }
    return false;
}

// Tell the waiting parent (-f) that the screen is locked
void announceLocked()
{
    if (g_readyFd < 0) return;
    const char c = 'L';
    (void)!::write(g_readyFd, &c, 1);
    ::close(g_readyFd);
    g_readyFd = -1;
}
}   // namespace

int main(int argc, char *argv[])
{
    bool daemonize = false;
    for (int i = 1; i < argc; ++i)
        if (!std::strcmp(argv[i], "-f") || !std::strcmp(argv[i], "--daemonize")) daemonize = true;
    const QString demo = qEnvironmentVariable("FERRIX_LOCK_DEMO");
    const bool picture = !demo.isEmpty() || qEnvironmentVariableIsSet("FERRIX_SNAPSHOT");

    if (!picture) {
        // One lock at a time: if another ferrix-lock holds the screen, it's locked already
        const QByteArray runtime = qgetenv("XDG_RUNTIME_DIR");
        const QByteArray path = (runtime.isEmpty() ? QByteArray("/tmp") : runtime) + "/ferrix-lock.lock";
        const int fd = ::open(path.constData(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
        if (fd >= 0 && ::flock(fd, LOCK_EX | LOCK_NB) != 0 && errno == EWOULDBLOCK) return 0;
        // -f: the parent waits for "locked", then returns; the child keeps the
        // lock (forked before Qt starts any thread)
        if (daemonize) {
            int pipeFds[2];
            if (::pipe2(pipeFds, O_CLOEXEC) == 0) {
                const pid_t pid = ::fork();
                if (pid > 0) {
                    ::close(pipeFds[1]);
                    pollfd p{pipeFds[0], POLLIN, 0};
                    char c = 0;
                    if (::poll(&p, 1, 15000) > 0) (void)!::read(pipeFds[0], &c, 1);
                    _exit(c == 'L' ? 0 : 1);
                }
                ::close(pipeFds[0]);
                if (pid == 0) {
                    ::setsid();
                    g_readyFd = pipeFds[1];
                }
            }
        }
    }

    if (!gpuAccelerated() && !qEnvironmentVariableIsSet("QT_QUICK_BACKEND")) qputenv("QT_QUICK_BACKEND", "software");
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ferrix-lock"));
    app.setDesktopFileName(QStringLiteral("org.ferrix.Lock"));
    app.setQuitOnLastWindowClosed(false);
    QIcon::setFallbackThemeName(QStringLiteral("Adwaita"));
    QIcon::setThemeName(QStringLiteral("Papirus"));

    LockScreen controller(nullptr);
    QQmlApplicationEngine engine;
    QQmlComponent component(&engine, QStringLiteral("Ferrix.Lock"), QStringLiteral("Main"));
    auto makeWindow = [&](QScreen *screen, bool primary) -> QQuickWindow * {
        QObject *o = component.createWithInitialProperties({{QStringLiteral("primary"), primary}});
        auto *w = qobject_cast<QQuickWindow *>(o);
        if (!w) {
            qWarning("ferrix-lock: %s", qPrintable(component.errorString()));
            delete o;
            return nullptr;
        }
        w->setScreen(screen);
        return w;
    };

    // A picture for the docs: an ordinary window, no lock
    if (picture) {
        controller.demo(demo);
        QQuickWindow *w = makeWindow(QGuiApplication::primaryScreen(), true);
        if (!w) return 1;
        w->resize(1280, 800);
        w->show();
        const QString shot = qEnvironmentVariable("FERRIX_SNAPSHOT");
        if (!shot.isEmpty())
            QTimer::singleShot(2500, [w, shot] {
                w->grabWindow().save(shot);
                QCoreApplication::quit();
            });
        return app.exec();
    }

    ferrix_lock::SessionLock lock;
    QHash<QScreen *, QQuickWindow *> windows;
    // Connected before anything is asked: "locked" can come while the first
    // lock surface waits for its size (sessionlock.cpp)
    QObject::connect(&lock, &ferrix_lock::SessionLock::locked, &app, [&] {
        announceLocked();
        // (out of the round trip it may arrive in)
        QMetaObject::invokeMethod(&controller, [&] { controller.begin(); }, Qt::QueuedConnection);
    });
    QObject::connect(&lock, &ferrix_lock::SessionLock::finished, &app, [&] {
        // Refused (another locker holds it) or ended by the compositor
        if (!lock.isLocked()) qWarning("ferrix-lock: the compositor refused the lock");
        QCoreApplication::exit(lock.isLocked() ? 0 : 1);
    });
    controller.onUnlocked = [&] {
        // Give the session back (the compositor has it before unlock() returns), and go
        qInfo("ferrix-lock: giving the session back");
        lock.unlock();
        QCoreApplication::exit(0);
    };

    const QList<QScreen *> screens = QGuiApplication::screens();
    if (screens.isEmpty()) return 1;
    QQuickWindow *first = makeWindow(screens.first(), true);
    if (!first || !lock.lock(first)) {
        qWarning("ferrix-lock: the compositor doesn't let this program lock the session");
        return 1;
    }
    auto cover = [&](QScreen *screen, QQuickWindow *w) {
        if (!w) return;
        // The compositor gives each lock surface its whole output: the first
        // frame must already have that size
        w->setGeometry(screen->geometry());
        if (!lock.attach(w)) return;
        windows.insert(screen, w);
        w->show();
        w->requestActivate();
    };
    cover(screens.first(), first);
    for (int i = 1; i < screens.size(); ++i) cover(screens.at(i), makeWindow(screens.at(i), false));
    QObject::connect(&app, &QGuiApplication::screenAdded, &app, [&](QScreen *s) { cover(s, makeWindow(s, windows.isEmpty())); });
    QObject::connect(&app, &QGuiApplication::screenRemoved, &app, [&](QScreen *s) {
        if (QQuickWindow *w = windows.take(s)) w->deleteLater();
    });

    return app.exec();
}
