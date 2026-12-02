// pdfmason: read, mark up, fill, sign, redact and reshape PDFs; read Markdown.
// One window per session: starting it again (from Files, say) hands the
// files to the running window over D-Bus, where they open as new tabs.
#include "ferrixapp.h"
#include "fullframes.h"
#include "pageprovider.h"
#include "pdfapp.h"
#include "pdfdocument.h"
#include "testevents.h"

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QTextStream>
#include <QUrl>

// org.ferrix.PDFMason on the session bus: Open(["/path/a.pdf", …])
class PdfMasonBus : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ferrix.PDFMason")
  public slots:
    void Open(const QStringList &files) { PdfApp::instance()->requestOpen(files); }
};

int main(int argc, char *argv[])
{
    ferrix::prepareRendering();
    // --info needs no window, so it works without a display (over SSH, in tests)
    for (int i = 1; i < argc; ++i)
        if (qstrcmp(argv[i], "--info") == 0 && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    app.setApplicationName("pdfmason");
    app.setOrganizationName("Ferrix");
    app.setApplicationDisplayName(QStringLiteral("PDFMason"));
    app.setDesktopFileName("org.ferrix.PDFMason");
    QIcon::setFallbackThemeName("Adwaita");
    QIcon::setThemeName("Papirus");

    QCommandLineParser parser;
    parser.setApplicationDescription("Read, mark up, sign and reshape PDFs; read Markdown");
    parser.addHelpOption();
    parser.addPositionalArgument("files", "PDF, Markdown or picture files to open", "[files…]");
    QCommandLineOption infoOpt("info", "Print what a PDF holds and quit (for tests)", "file");
    QCommandLineOption viewOpt("view", "Start in a view, for tests: pages, finalize, sign, signature, combine, open, markdown-export", "view");
    QCommandLineOption toolOpt("tool", "Start with a markup tool, for tests", "tool");
    QCommandLineOption findOpt("find", "Start with a search, for tests", "text");
    QCommandLineOption zoomOpt("zoom", "Zoom in percent, for tests", "percent");
    QCommandLineOption demoOpt("demo", "Add sample markup to the first page, for tests");
    parser.addOptions({infoOpt, viewOpt, toolOpt, findOpt, zoomOpt, demoOpt});
    parser.process(app);

    if (parser.isSet(infoOpt)) {
        QTextStream(stdout) << PdfDocument::describeFile(parser.value(infoOpt));
        return 0;
    }

    QStringList files;
    for (const QString &arg : parser.positionalArguments())
        files << (arg.startsWith("file:") ? QUrl(arg).toLocalFile() : QFileInfo(arg).absoluteFilePath());

    QVariantMap test;
    if (parser.isSet(viewOpt)) test["view"] = parser.value(viewOpt);
    if (parser.isSet(toolOpt)) test["tool"] = parser.value(toolOpt);
    if (parser.isSet(findOpt)) test["find"] = parser.value(findOpt);
    if (parser.isSet(zoomOpt)) test["zoom"] = parser.value(zoomOpt).toInt();
    if (parser.isSet(demoOpt)) test["demo"] = true;
    const bool testing = !test.isEmpty() || qEnvironmentVariableIsSet("PDFMASON_TEST_EVENTS");

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!testing && bus.isConnected() && bus.interface()->isServiceRegistered("org.ferrix.PDFMason")) {
        QDBusMessage m = QDBusMessage::createMethodCall("org.ferrix.PDFMason", "/org/ferrix/PDFMason", "org.ferrix.PDFMason", "Open");
        m.setArguments({files});
        if (bus.call(m, QDBus::Block, 3000).type() == QDBusMessage::ReplyMessage) return 0;
    }

    PdfApp::setStart(files, test);
    PdfDocument::setAuthorName(PdfApp::instance()->authorName());

    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.addImageProvider("page", new PageProvider);
    engine.loadFromModule("Ferrix.PDFMason", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    testevents::playIfAsked(qobject_cast<QWindow *>(engine.rootObjects().constFirst()));

    PdfMasonBus object;
    if (!testing && bus.isConnected()) {
        bus.registerObject("/org/ferrix/PDFMason", &object, QDBusConnection::ExportAllSlots);
        bus.registerService("org.ferrix.PDFMason");
    }
    return app.exec();
}

#include "main.moc"
