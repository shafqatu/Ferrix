// ferrix-office-link: "Open this website?" for a link someone clicked in the
// editor (/usr/libexec/ferrix-office-link, run by LibreOffice's open-url,
// which the office add-on replaces). It runs inside the editor's walls (no
// network, no session bus) under its AppArmor profile, asks in Ferrix's look,
// and only on a yes hands the address to ferrix-open (src/open), which
// checks it again and starts the person's browser or Mail outside the walls.
//
//   ferrix-office-link URL
#include "askopener.h"
#include "ferrixapp.h"
#include "fullframes.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QUrl>

#include <cstdio>

class LinkAsk : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString url MEMBER url CONSTANT)
    Q_PROPERTY(QString host MEMBER host CONSTANT)
    Q_PROPERTY(bool mail MEMBER mail CONSTANT)
  public:
    QString url, host;
    bool mail = false;
    Q_INVOKABLE QString open() { return ferrix::askOpener({QStringLiteral("url"), url}); }
};

int main(int argc, char *argv[])
{
    if (argc != 2) {
        std::fprintf(stderr, "usage: ferrix-office-link URL\n");
        return 2;
    }
    const QUrl u = QUrl::fromUserInput(QString::fromUtf8(argv[1]));
    const QString scheme = u.scheme().toLower();
    // Only web and email links leave the editor; anything else (file:, macros,
    // other programs' schemes) is never handed on
    if (!u.isValid() || !(scheme == QLatin1String("http") || scheme == QLatin1String("https") || scheme == QLatin1String("mailto"))) {
        std::fprintf(stderr, "ferrix-office-link: only web and email links are opened from documents\n");
        return 3;
    }
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName("ferrix-office-link");
    app.setOrganizationName("Ferrix");
    app.setDesktopFileName("org.ferrix.Office");
    LinkAsk ask;
    ask.url = u.toString(QUrl::FullyEncoded);
    ask.host = scheme == QLatin1String("mailto") ? u.path() : u.host();
    ask.mail = scheme == QLatin1String("mailto");
    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.rootContext()->setContextProperty(QStringLiteral("Ask"), &ask);
    engine.loadFromModule("Ferrix.OfficeLink", "Link");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    return app.exec();
}

#include "main.moc"
