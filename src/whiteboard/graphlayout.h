#pragma once
// Whiteboard's own layout for diagrams of boxes and arrows (flowcharts, state,
// class, ER, C4, requirement…): a layered drawing. Arrows mostly run one way
// (top to bottom or left to right), boxes sit in ranks, the order in each
// rank keeps crossings few, and boxes line up with what they connect to.
// Clusters (subgraphs, boundaries) keep their boxes side by side and get a
// rectangle around them.
#include <QHash>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>

namespace Wb::Layout
{
enum class Direction { TB, BT, LR, RL };
Direction directionFrom(const QString &word, Direction fallback = Direction::TB);   // TD TB BT LR RL
bool horizontal(Direction d);

struct Node {
    QString key;
    QSizeF size;
    QString cluster;          // "" for none; nested clusters: "outer/inner"
};
struct Edge {
    QString from, to;
    QSizeF label;             // the label's size, if it has one (room is made for it)
    int minLength = 1;        // ranks apart at least (0: may share a rank)
};
struct Result {
    QHash<QString, QRectF> boxes;      // node key → its box
    QHash<QString, QRectF> clusters;   // cluster → its rectangle (room for a title at the top)
    QRectF bounds;
};

Result layered(const QList<Node> &nodes, const QList<Edge> &edges, Direction dir,
               qreal rankGap = 64, qreal nodeGap = 36);

// Where an arrow from box a to box b should leave and arrive (fractions of the
// boxes, as the board's joining points), given the drawing's direction
void sides(const QRectF &a, const QRectF &b, Direction dir, QPointF *fromAt, QPointF *toAt);
}
