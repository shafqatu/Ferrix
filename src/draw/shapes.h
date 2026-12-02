#pragma once
// Recognising freehand pen strokes as clean shapes: a line, an arrow drawn
// in one stroke (shaft, then the head), a rectangle, an ellipse or circle,
// a triangle or a diamond.
#include "mark.h"

namespace FerrixDraw::Shapes
{
struct Result {
    bool recognized = false;
    Kind kind = Kind::Pen;
    QList<QPointF> points;      // in the shape's own form (see Mark)
    qreal rotation = 0;
    QString name;               // line, arrow, rectangle, square, ellipse, circle, triangle, diamond
};

Result recognize(const QList<QPointF> &stroke);

// Helpers, shared with the canvas
QList<QPointF> resample(const QList<QPointF> &points, int count);
QList<QPointF> simplify(const QList<QPointF> &points, qreal tolerance);   // Douglas-Peucker
qreal pathLength(const QList<QPointF> &points);
}
