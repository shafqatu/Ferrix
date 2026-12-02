#pragma once
// image://themeicon/<name>: an icon from the icon theme (Papirus, then
// Adwaita), or the file itself when <name> is an absolute path; the generic
// app icon when neither is found. For apps' icons in Files' Applications and
// in the installer (the shell has its own, src/shell/iconprovider.h).
#include <QQuickImageProvider>

namespace ferrix
{
class ThemeIconProvider : public QQuickImageProvider
{
  public:
    ThemeIconProvider();
    QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requestedSize) override;
};
}
