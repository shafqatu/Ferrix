#pragma once
// A picked colour as people copy it: #3B82F6, "59, 130, 246", "217°, 91%, 60%".
#include <QColor>
#include <QString>
#include <QVariantMap>

namespace colours
{
QString hex(const QColor &c);            // "#3B82F6"
QString rgbText(const QColor &c);        // "59, 130, 246"
QString hslText(const QColor &c);        // "217°, 91%, 60%" (rounded like the design's card)
/** {hex, rgb, hsl, r, g, b} with r, g, b in 0..1 (for the portal's PickColor). */
QVariantMap describe(const QColor &c);
}
