#pragma once
// Pictures for the panels, drawn from the real engine so each one shows what
// it does: image://paint/…
//   brush/<preset>/<rrggbb>     the stroke a brush makes
//   blend/<mode>                a sun over a dusk sky, mixed in that blend mode
//   layer/<id>/<rev>            a layer's thumbnail on see-through checks
//   filter/<kind>/<rev>         the person's own picture with that filter
//   icon/<theme>                Paint's icon, when the installed one isn't there
// and image://paintfile/<path>  a picture file's thumbnail (the Open sheet)
#include <QQuickImageProvider>

namespace Paint
{
class Images : public QQuickImageProvider
{
  public:
    Images();
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};

class FileThumbs : public QQuickImageProvider
{
  public:
    FileThumbs();
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};

QImage blendTile(const QString &mode, QSize size, bool rounded = true);
QImage filterTile(const QString &kind, QSize size);
QImage layerThumb(quint32 id, QSize size);
}
