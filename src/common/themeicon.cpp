#include "themeicon.h"

#include <QFileInfo>
#include <QIcon>
#include <QUrl>

namespace ferrix
{
ThemeIconProvider::ThemeIconProvider() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}

QPixmap ThemeIconProvider::requestPixmap(const QString &rawId, QSize *size, const QSize &requestedSize)
{
    const QString id = QUrl::fromPercentEncoding(rawId.toUtf8());
    const int px = requestedSize.width() > 0 ? requestedSize.width() : 64;
    QIcon icon;
    if (id.startsWith(u'/')) {
        if (QFileInfo(id).isFile()) icon = QIcon(id);
    } else if (!id.isEmpty()) {
        icon = QIcon::fromTheme(id);
        if (icon.isNull() && id.contains(u'.'))   // org.example.Foo -> foo
            icon = QIcon::fromTheme(id.section(u'.', -1).toLower());
    }
    if (icon.isNull()) icon = QIcon::fromTheme(QStringLiteral("application-x-executable"));
    QPixmap pm = icon.isNull() ? QPixmap() : icon.pixmap(QSize(px, px));   // null: the caller draws its own
    if (size) *size = pm.size();
    return pm;
}
}
