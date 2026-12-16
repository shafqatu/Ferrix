// ferrix-mac: Ferrix's side of Ferrix for Mac (see macd.h)
#include "macd.h"

#include <QCoreApplication>
#include <csignal>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ferrix-mac"));
    std::signal(SIGPIPE, SIG_IGN);
    ferrixmac::Service service;
    const QString why = service.start();
    if (!why.isEmpty()) {
        qWarning("ferrix-mac: %s", qPrintable(why));
        return 1;
    }
    return app.exec();
}
