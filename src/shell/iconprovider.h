#pragma once
#include <QQuickImageProvider>

// image://icon/<name>  -> the icon from the icon theme (Papirus, then Adwaita),
// or the file itself when <name> is an absolute path.
class IconProvider : public QQuickImageProvider
{
public:
    IconProvider();
    QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requestedSize) override;
};
