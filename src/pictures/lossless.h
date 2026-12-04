#pragma once
// Turning and flipping a picture file from the viewer (the toolbar's Turn,
// [ and ]) without saving it again where that's possible:
//   JPEG: the compressed blocks are turned by TurboJPEG (nothing lost), together
//         with the camera's own orientation flag, which is then set upright; when
//         the size doesn't fit whole blocks, only the flag is changed (also lossless)
//   PNG, TIFF, BMP, QOI, PPM, lossless WebP: written again, which loses nothing
//   others (HEIC, AVIF, JPEG XL, lossy WebP …): not here; Edit saves a turned copy
#include <QString>

namespace Pictures
{
enum class Turn { Right, Left, Half, FlipAcross, FlipUpDown };

bool canTurnInPlace(const QString &path);
// "" or a message for the person
QString turnFile(const QString &path, Turn turn);
}
