// ferrix-phone: the window "Phone" (Ferrix Phone, canvas boards PhoneAnswer and
// PhoneMessages). Everything it shows comes from the phone link's service
// (org.ferrix.Phone, started by D-Bus on the first call); it keeps nothing.
//
//   ferrix-phone [--page messages|notifications|calls|phone|works|answer|link] [--phone ID]
//
// A second start brings the open window forward on that page.
#include "activation.h"
#include "appactivation.h"
#include "client.h"
#include "ferrixapp.h"
#include "fullframes.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QWindow>

namespace
{
class WindowBus : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ferrix.PhoneWindow")
  public:
    PhoneClient *client = nullptr;
    QQmlApplicationEngine *qml = nullptr;
  public slots:
    Q_SCRIPTABLE void Show(const QString &page, const QString &phone)
    {
        if (!client) return;
        if (!phone.isEmpty()) client->setCurrent(phone);
        if (!page.isEmpty()) client->setPage(page);
        // The shell's Pair: the window may still be on the key; on to what it shares
        if (page == QLatin1String("link") && !phone.isEmpty())
            client->setStep(phone.startsWith(QLatin1String("bt:")) ? QStringLiteral("iphone-switches") : QStringLiteral("android-allow"));
        emit client->showRequested();
    }
};
}

int main(int argc, char *argv[])
{
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ferrix-phone"));
    app.setOrganizationName(QStringLiteral("Ferrix"));
    app.setApplicationDisplayName(QObject::tr("Phone"));
    app.setDesktopFileName(QStringLiteral("org.ferrix.Phone"));
    QIcon::setFallbackThemeName(QStringLiteral("Adwaita"));
    QIcon::setThemeName(QStringLiteral("Papirus"));
    ferrix::useActivationTokens();

    QString page, phone;
    const QStringList args = app.arguments().mid(1);
    for (int i = 0; i + 1 < args.size(); ++i) {
        if (args.at(i) == QLatin1String("--page")) page = args.at(++i);
        else if (args.at(i) == QLatin1String("--phone")) phone = args.at(++i);
    }
    const bool sample = !qEnvironmentVariableIsEmpty("FERRIX_PHONE_SAMPLE");
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!sample && bus.interface() && bus.interface()->isServiceRegistered(QStringLiteral("org.ferrix.PhoneWindow"))) {
        ferrix::activateRunning(QStringLiteral("org.ferrix.PhoneWindow"), QStringLiteral("/"));
        QDBusInterface running(QStringLiteral("org.ferrix.PhoneWindow"), QStringLiteral("/"), QStringLiteral("org.ferrix.PhoneWindow"), bus);
        running.call(QStringLiteral("Show"), page, phone);
        return 0;
    }

    QQmlApplicationEngine qml;
    ferrix::registerAppTypes(qml);
    qml.loadFromModule("Ferrix.Phone", "Main");
    if (qml.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();

    WindowBus windowBus;
    windowBus.client = qml.singletonInstance<PhoneClient *>("Ferrix.Phone", "Phone");
    if (windowBus.client) {
        if (!phone.isEmpty()) windowBus.client->setCurrent(phone);
        if (!page.isEmpty()) windowBus.client->setPage(page);
        if (page == QLatin1String("link") && !phone.isEmpty())
            windowBus.client->setStep(phone.startsWith(QLatin1String("bt:")) ? QStringLiteral("iphone-switches") : QStringLiteral("android-allow"));
    }
    if (!sample) {
        new ferrix::AppActivation(&windowBus);
        bus.registerObject(QStringLiteral("/"), &windowBus, QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportAdaptors);
        bus.registerService(QStringLiteral("org.ferrix.PhoneWindow"));
    }
    ferrix::snapshotIfAsked();
    return app.exec();
}

#include "main.moc"
