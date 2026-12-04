#pragma once
#include <QString>

namespace Paint
{
// Checks of the engine without a screen: brushes and pressure, flood fill and
// the wand, every blend mode against pixels worked out by hand, selections,
// adjustments and filters, undo and redo, OpenRaster files, tidy shapes.
// Pictures to look at go into `folder`. Returns 0 when everything passed.
int runSelfTest(const QString &folder);
}
