#pragma once
// The demo picture from the design: an evening lake in six layers (Sketch,
// hidden; Clouds; Boat and trees; Glow, Screen at 70%; Hills; Sky and lake,
// locked), drawn from the boards' own shapes. Used by --screenshot and the
// self-test.
#include "ora.h"

namespace Paint
{
Picture eveningLake();
// The design's rough circle around the sun (the tidy shapes board), as a stroke
QList<QPointF> wobblyCircle(QPointF centre, qreal radius);
}
