#include "iconprovider.h"
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QMutex>

IconProvider::IconProvider() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}

QPixmap IconProvider::requestPixmap(const QString &id, QSize *size, const QSize &requestedSize)
{
    // One at a time: Qt's icon themes may only be asked from one thread at once, and QML asks
    // from two (a picture with "asynchronous" from its reader, any other from the window's own).
    // At the same moment Qt can crash: most likely what killed the desktop at one sign-in (18 Dec 2026).
    static QMutex one;
    const QMutexLocker locked(&one);
    const int px = requestedSize.width() > 0 ? requestedSize.width() : 48;
    QIcon icon;
    if (id.startsWith(QLatin1Char('/')) && QFileInfo::exists(id)) {
        icon = QIcon(id);
    } else {
        icon = QIcon::fromTheme(id);
        if (icon.isNull() && id.contains(QLatin1Char('.')))   // org.gnome.Foo -> try the last part too
            icon = QIcon::fromTheme(id.section(QLatin1Char('.'), -1).toLower());
    }
    // An app installed after the shell started: Qt's icon theme index is from
    // start-up, so look for the file itself in the usual places
    if (icon.isNull() && !id.isEmpty() && !id.contains(QLatin1Char('/'))) {
        static const QStringList bases{QDir::homePath() + "/.local/share/icons/hicolor", "/usr/local/share/icons/hicolor", "/usr/share/icons/hicolor"};
        static const QStringList sizes{"scalable", "512x512", "256x256", "128x128", "96x96", "64x64", "48x48"};
        for (const QString &base : bases) {
            for (const QString &sz : sizes) {
                for (const char *ext : {".svg", ".png"}) {
                    const QString f = base + "/" + sz + "/apps/" + id + ext;
                    if (QFileInfo::exists(f)) { icon = QIcon(f); break; }
                }
                if (!icon.isNull()) break;
            }
            if (!icon.isNull()) break;
        }
        for (const char *ext : {".svg", ".png"})
            if (icon.isNull() && QFileInfo::exists("/usr/share/pixmaps/" + id + ext)) icon = QIcon("/usr/share/pixmaps/" + id + ext);
    }
    if (icon.isNull()) icon = QIcon::fromTheme(QStringLiteral("application-x-executable"));
    QPixmap pm = icon.pixmap(QSize(px, px));
    if (size) *size = pm.size();
    return pm;
}
