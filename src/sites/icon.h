#pragma once
// A web app's icon: the one the site itself offers for home-screens (its web
// app manifest, its touch icon, or a large favicon), fetched by this computer
// when the app is turned on and kept as it is (only scaled to at most 256
// pixels). Ferrix ships no logos. With none of 64 pixels or more the app keeps
// a Ferrix letter tile (the shell draws it when the .desktop file has no Icon).
#include <QString>
#include <QUrl>

namespace ferrix::sites
{
bool fetchIcon(const QUrl &page, const QString &savePath, QString *error);
}
