#include "iconprovider.h"
#include <QFileInfo>
#include <QIcon>

IconProvider::IconProvider() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}

QPixmap IconProvider::requestPixmap(const QString &id, QSize *size, const QSize &requestedSize)
{
    const int px = requestedSize.width() > 0 ? requestedSize.width() : 48;
    QIcon icon;
    if (id.startsWith(QLatin1Char('/')) && QFileInfo::exists(id)) {
        icon = QIcon(id);
    } else {
        icon = QIcon::fromTheme(id);
        if (icon.isNull() && id.contains(QLatin1Char('.')))   // org.gnome.Foo -> try the last part too
            icon = QIcon::fromTheme(id.section(QLatin1Char('.'), -1).toLower());
    }
    if (icon.isNull()) icon = QIcon::fromTheme(QStringLiteral("application-x-executable"));
    QPixmap pm = icon.pixmap(QSize(px, px));
    if (size) *size = pm.size();
    return pm;
}
