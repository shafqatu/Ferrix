#pragma once
// A picture's details (EXIF, XMP, IPTC) through Exiv2: what the Info panel
// shows, removing the location or all details (in the file where its kind
// allows it without touching the pixels, else in a copy), and carrying
// details over to a saved copy.
#include <QDateTime>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

namespace Pictures
{
struct Details {
    bool ok = false;
    QDateTime taken;            // DateTimeOriginal (local time as the camera wrote it)
    QString camera;             // "Make Model", tidied
    QString lens;
    QString aperture;           // "f/1.8"
    QString shutter;            // "1/120"
    QString iso;                // "64"
    QString exposureBias;       // "+0.3"
    QString focal;              // "26 mm"
    bool hasLocation = false;
    double latitude = 0, longitude = 0, altitude = 0;
    int orientation = 1;        // EXIF 1..8
    QString colourProfile;      // "Display P3", "sRGB", "Adobe RGB" … from the ICC description
    int count = 0;              // all tags
    QVariantList all;           // [{group, name, value}] for "All details"
};

Details readDetails(const QString &path);

// Whether details can be removed in the file itself (JPEG, PNG, WebP, TIFF, JPEG XL?)
bool canEditInPlace(const QString &path);

// Remove the GPS tags (location) or every detail. In place when canEditInPlace(),
// else into `copyPath`. Returns "" or a message.
QString removeLocation(const QString &path, const QString &copyPath = QString());
QString removeAllDetails(const QString &path, const QString &copyPath = QString());

// Copy details from `from` to the newly written `to`: camera details when
// `keepDetails`, GPS only when `keepLocation`; orientation set to 1 (the pixels
// are already upright); the thumbnail dropped. Returns "" or a message
// (a kind that can't carry details is not an error).
QString copyDetails(const QString &from, const QString &to, bool keepDetails, bool keepLocation);
}
