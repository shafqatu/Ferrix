// ferrix-pim: Ferrix's calendars and contacts service, one per person
// (service.h). Started with the session by systemd (ferrix-pim.service), it
// starts again behind ferrix-seal's walls (spec "pim": the network, its two
// sockets' folders and the keyring's socket; no screen, no session bus).
//
//   ferrix-pim              the service
//   ferrix-pim --check      open the store and quit (the image's self-test)
#include "seal.h"
#include "service.h"

#include <QCoreApplication>

#include <cstdio>
#include <cstring>

int main(int argc, char *argv[])
{
    ferrix::seal("pim", argc, argv);
    QCoreApplication app(argc, argv);
    app.setApplicationName("ferrix-pim");
    app.setOrganizationName("Ferrix");
    PimService service;
    QString error;
    if (!service.start(&error)) {
        std::fprintf(stderr, "ferrix-pim: %s\n", qPrintable(error));
        return 1;
    }
    if (argc > 1 && std::strcmp(argv[1], "--check") == 0) {
        std::printf("ferrix-pim: store and sockets ready\n");
        return 0;
    }
    return app.exec();
}
