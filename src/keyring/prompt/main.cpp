// ferrix-keyring-prompt: one of the keyring's password prompts, started by
// the keyring daemon with a private socket on fd 3 (see ../prompter.h). It is
// an overlay on the layer shell, above everything, with the keyboard to
// itself, in the desktop's theme.
//
//   ferrix-keyring-prompt --fd 3          as the daemon starts it
//   ferrix-keyring-prompt --demo reask    a sample card (snapshots: FERRIX_SNAPSHOT=…)
//     kinds: unlock create reask access oldpassword export import reset; add ":error"
//            passkey-save passkey-signin passkey-signin-grace passkey-other passkey-exists
#include "ferrixapp.h"
#include "fullframes.h"
#include "promptcontroller.h"

#include <LayerShellQt/Shell>
#include <LayerShellQt/Window>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/prctl.h>

int main(int argc, char *argv[])
{
    // What is typed here is a password: the user's other programs may not read this process.
    ::prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
    int fd = -1;
    QString demo;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--fd") == 0) fd = std::atoi(argv[i + 1]);
        else if (std::strcmp(argv[i], "--demo") == 0) demo = QString::fromLocal8Bit(argv[i + 1]);
    }
    if (fd < 0 && demo.isEmpty()) {
        std::fprintf(stderr, "ferrix-keyring-prompt: started by ferrix-keyring only (or --demo KIND)\n");
        return 2;
    }
    const QByteArray platform = qgetenv("QT_QPA_PLATFORM");
    const bool wayland = platform.startsWith("wayland") || (platform.isEmpty() && qEnvironmentVariableIsSet("WAYLAND_DISPLAY"));
    // Before the application object: Qt's Wayland windows go on the layer shell.
    if (wayland) LayerShellQt::Shell::useLayerShell();
    ferrix::prepareRendering();

    QGuiApplication app(argc, argv);
    app.setApplicationName("ferrix-keyring-prompt");
    app.setOrganizationName("Ferrix");
    PromptController controller(fd, demo);

    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.loadFromModule("Ferrix.KeyringPrompt", "Main");
    auto *window = engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!window) return 1;
    if (wayland) {
        using LW = LayerShellQt::Window;
        LW *lw = LW::get(window);
        lw->setScope("ferrix-keyring");
        lw->setLayer(LW::LayerOverlay);
        lw->setAnchors(LW::Anchors(LW::AnchorTop | LW::AnchorBottom | LW::AnchorLeft | LW::AnchorRight));
        lw->setExclusiveZone(-1);
        lw->setKeyboardInteractivity(LW::KeyboardInteractivityExclusive);
    }
    ferrix::paintWholeFrames(window);
    // Shown once the daemon has said what to ask (at once for a demo).
    if (controller.demo()) window->show();
    else QObject::connect(&controller, &PromptController::shown, window, &QWindow::show);
    ferrix::snapshotIfAsked();
    return app.exec();
}
