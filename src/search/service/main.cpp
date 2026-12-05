// ferrix-search: Search's own service, one per person (a user service,
// started by D-Bus activation when the shell first asks). It finds the
// person's files, reads their words through the sealed reader
// (ferrix-search-read) and keeps them in an SQLite FTS5 index in their own
// home on the encrypted disk; the launcher asks it while they type (Super,
// Super+Space, Super+S) and Control Panel › Search sets it up. It has no
// network at all (ferrix-search.service: IPAddressDeny=any, AF_UNIX only),
// runs at the lowest processor and disk priority, and never reads Mail's
// messages, Ferrix Passwords' or the keyring's files, hidden folders or
// anything the person left out.
//
//   ferrix-search                             the service (session bus: org.ferrix.Search)
//   ferrix-search --query TEXT                ask the running service, print its answer
//   ferrix-search --status                    the running service's status
//   ferrix-search --index-once --db FILE [--query TEXT…]
//                                             tests: index $HOME into FILE now, then ask
#include "service.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>
#include <QJsonDocument>
#include <QStandardPaths>

#include <cstdio>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setApplicationName("ferrix-search");
    QCommandLineParser parser;
    parser.setApplicationDescription("Search's index of your files, apps and settings, on this computer only");
    parser.addHelpOption();
    parser.addOptions({{"query", "Ask the search service (repeat for several)", "text"},
                       {"status", "Show the search service's status"},
                       {"index-once", "Tests: index the home folder now, without the session bus"},
                       {"db", "Tests: the index file for --index-once", "file"},
                       {"preview", "Tests: with --index-once, a file's preview for the last --query", "path"}});
    parser.process(app);

    auto print = [](const QString &json) {
        const QByteArray out = QJsonDocument::fromJson(json.toUtf8()).toJson(QJsonDocument::Indented);
        fwrite(out.constData(), 1, size_t(out.size()), stdout);
    };

    if (parser.isSet("index-once")) {
        const QString db = parser.value("db");
        if (db.isEmpty()) {
            fprintf(stderr, "ferrix-search: --index-once needs --db FILE\n");
            return 2;
        }
        Service service(db);
        if (!service.ready()) return 1;
        service.indexNow();
        for (const QString &q : parser.values("query")) print(service.Query(q, QStringLiteral("{\"limit\":10}")));
        if (parser.isSet("preview") && !parser.values("query").isEmpty()) print(service.Preview(parser.value("preview"), parser.values("query").constLast()));
        if (parser.values("query").isEmpty()) print(service.Status());
        return 0;
    }

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (parser.isSet("query") || parser.isSet("status")) {
        QDBusInterface s(QStringLiteral("org.ferrix.Search"), QStringLiteral("/org/ferrix/Search"), QStringLiteral("org.ferrix.Search"), bus);
        for (const QString &q : parser.values("query")) {
            QDBusReply<QString> r = s.call(QStringLiteral("Query"), q, QStringLiteral("{\"limit\":10}"));
            if (!r.isValid()) {
                fprintf(stderr, "ferrix-search: %s\n", qPrintable(r.error().message()));
                return 1;
            }
            print(r.value());
        }
        if (parser.isSet("status")) {
            QDBusReply<QString> r = s.call(QStringLiteral("Status"));
            if (!r.isValid()) {
                fprintf(stderr, "ferrix-search: %s\n", qPrintable(r.error().message()));
                return 1;
            }
            print(r.value());
        }
        return 0;
    }

    if (!bus.isConnected()) {
        fprintf(stderr, "ferrix-search: no session bus\n");
        return 1;
    }
    if (bus.interface()->isServiceRegistered(QStringLiteral("org.ferrix.Search"))) return 0;   // already running
    const QString db = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/ferrix/search/index.db");
    Service service(db);
    if (!bus.registerObject(QStringLiteral("/org/ferrix/Search"), &service, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals)
        || !bus.registerService(QStringLiteral("org.ferrix.Search"))) {
        fprintf(stderr, "ferrix-search: can't take org.ferrix.Search on the session bus\n");
        return 1;
    }
    return app.exec();
}
