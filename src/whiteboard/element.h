#pragma once
// One thing on a board: a shape, a line or arrow, a pen stroke, text, a
// sticky note, a picture, a frame or a library symbol. Elements are plain
// values, so the whole board can be kept for undo in one go (point lists are
// shared until one changes).
#include <QColor>
#include <QJsonObject>
#include <QList>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QString>
#include <QTransform>

namespace Wb
{
enum class Type { Rect, Ellipse, Diamond, Triangle, Line, Arrow, Pen, Highlighter, Text, Sticky, Picture, Frame, Symbol, Polygon, Mermaid, Page };
enum class Fill { None, Solid, Hatched };
enum class Dash { Solid, Dashed, Dotted };
enum class Ends { None, End, Both };

// One end of a line or arrow joined to a shape: the shape's id and the
// joining spot, as a fraction of the shape's unrotated box (0.5, 0 = top
// middle). The spot is where the end was drawn, on the shape's outline; it is
// kept as the shape moves, turns or changes size, so arrows joined at
// different spots stay apart. A spot below 0 isn't placed yet (a file that
// only named the shape): the board places it once, where the end is.
struct Bind {
    int id = 0;
    QPointF at;
    bool placed() const { return at.x() >= 0 && at.y() >= 0; }
    bool operator==(const Bind &) const = default;
};

// Geometry by type (board pixels, y down):
//   box types (Rect, Ellipse, Diamond, Triangle, Text, Sticky, Picture, Frame, Symbol):
//       `box`, turned by `angle` degrees clockwise around its centre.
//       Diamond and Triangle: `points` are their corners as fractions of the box.
//   Line, Arrow: `points` = start and end on the board (never turned: angle 0);
//       `bend` bows the middle out along the normal; `box` follows the points.
//       `jumps`: where it crosses a line or arrow under it, it hops over.
//       Straight from end to end unless asked: `bend` (the middle handle),
//       `curved`, which leaves each joined shape square to its edge, or `elbow`:
//       right angles only, leaving joined shapes (and parts' pins) square.
//   Symbol: a library shape or a part (parts.h): `symbol` its id, a part's
//       settings in `extra`.
//   Pen, Highlighter: `points` on the board, `pressure` one per point (empty: none);
//       `box` follows the points.
//   Polygon: `points` are its corners as fractions of the box (any number, 3 or more).
//   Mermaid: a diagram drawn from Mermaid text. `text` holds the text, `name`
//       its title, `box` the drawing's extent; it isn't drawn itself. The
//       elements it drew have `owner` = its id and a `key` from the text, and
//       `extra` keeps what the person changed by hand ("pins": key → [dx, dy]).
//   Page: one of the board's pages, never drawn: `name`, and `order` its place
//       among them. `page` is the number the elements on it carry (board.h).
// Every other element is on the page whose number is its `page`.
struct Element {
    int id = 0;
    Type type = Type::Rect;
    QRectF box;
    qreal angle = 0;
    QList<QPointF> points;
    QList<qreal> pressure;
    qreal bend = 0;
    Bind start, end;
    Ends ends = Ends::End;
    bool jumps = false;         // lines and arrows: hop over the lines they cross (wire jumps)
    bool curved = false;        // lines and arrows: leave joined shapes square to their edges, bending as needed
    bool elbow = false;         // lines and arrows: right angles only (a wire), routed around as the ends move
    QColor stroke = QColor(0x1E, 0x29, 0x3B);
    QColor fill = QColor(0xBF, 0xDB, 0xFE);
    Fill fillKind = Fill::None;
    bool sketchy = true;
    qreal rough = 1;            // how sketchy: 0.5 a little, 1 medium, 1.8 very
    qreal width = 2;            // line width in board pixels
    Dash dash = Dash::Solid;
    bool round = false;         // round corners
    qreal opacity = 1;
    bool hand = true;           // text in the hand-drawn type
    qreal fontSize = 24;
    QString text;               // text, a note's words, a shape's label
    QString symbol;             // library symbol id
    QString picture;            // picture id in the board's store
    QRectF crop;                // picture: the part shown, in the picture's pixels (empty: all of it)
    QString name;               // frame
    int order = 0;              // frame: its place among the slides; page: among the pages
    int page = 0;               // the page it is on (a page: the number it stands for)
    int group = 0;              // elements sharing a group move and select together
    bool locked = false;
    int parent = 0;             // mind map: the idea this one branches from
    int owner = 0;              // the Mermaid diagram that drew it (0: none)
    QString key;                // its name in that diagram's text ("n:pub", "e:a>b#0")
    QString headStart, headEnd; // arrows: "" (by `ends`), none, arrow, triangle, triangleFilled, diamond,
                                // diamondFilled, circle, circleFilled, cross, one, zeroOrOne, oneOrMore, zeroOrMore
    QJsonObject extra;          // Mermaid: what the person changed by hand
    quint32 seed = 1;           // the sketchy look's randomness, fixed per element
    quint64 rev = 0;            // bumped on every change (drawing caches)
    quint64 stamp = 0;          // the step that last changed it, not saved (undo leaves others' changes alone)
    // Worked out by the board, not saved: which way a joined end leaves its shape,
    // and where a line with jumps hops (spans along its course, from its start)
    QPointF startNormal, endNormal;
    QList<QPointF> hops;
    QList<QPointF> dots;        // a wire's ends that meet another wire part way along (junction dots)
    qreal autoMid = -1;         // a right-angle wire's middle run, moved clear of shapes in its way (-1: midway)
    char autoAxis = 0;          // …or a way round them: 'y' a run level at autoAt, 'x' one upright there
    qreal autoAt = 0;

    qreal roughness() const { return sketchy ? rough : 0; }
};

QString typeName(Type t);
Type typeFromName(const QString &name, bool *ok = nullptr);
QString typeLabel(Type t);           // "Rectangle", for people

bool isBoxType(Type t);
bool isLinear(Type t);               // Line, Arrow
bool isFreehand(Type t);             // Pen, Highlighter
bool canFill(Type t);
bool canRotate(Type t);
bool takesLabel(Type t);             // shapes that can carry words in the middle
bool canBind(Type t);                // arrows can join it

QPointF centre(const Element &e);
QTransform rotation(const Element &e);           // unrotated → drawn, around the box centre
QPolygonF corners(const Element &e);             // the box's corners as drawn
QRectF bounds(const Element &e);                 // drawn bounds, turn and line width included
QPolygonF outline(const Element &e);             // shapes: the outline in board coordinates (unrotated)
QPolygonF unitPolygon(const Element &e);         // Diamond/Triangle corners as fractions
void fitBoxToPoints(Element &e);                 // linear and freehand: box = the points' bounds
QList<QPointF> linearPath(const Element &e, int steps = 24);   // a line or arrow's course, sampled
// Right angles from p0 to p1, leaving along n0 and arriving along n1; `mid`: where
// the middle run goes between them (0 to 1), saved as the wire's extra "mid"
QList<QPointF> elbowPath(QPointF p0, QPointF p1, QPointF n0, QPointF n1, qreal mid = 0.5, char detour = 0, qreal at = 0);
bool linearIsStraight(const Element &e);

// Where a joining point is on the board, and which way it faces (square to the
// outline there; at a corner, or off the outline, the side it is nearest)
QPointF anchorPoint(const Element &target, QPointF at);
// How far short of a shape a joined end stops: a little, or none on a part's pin
qreal joinGap(const Element &target, QPointF at, const Element &line);
bool isPin(const Element &target, QPointF at);
QPointF anchorNormal(const Element &target, QPointF at);
QList<QPointF> anchorsOf(const Element &target);  // the four side middles, as fractions

// Joining spots anywhere on a shape's outline (all as fractions of its box)
qreal cornerRadius(const Element &e);            // round corners, board pixels
QPolygonF joinOutline(const Element &e);         // the outline as drawn, unrotated (round corners too)
QPointF spotNear(const Element &target, QPointF board);              // the outline's nearest spot
bool spotAlong(const Element &target, QPointF inside, QPointF toward, QPointF *at);   // where a ray leaves it
qreal outlineDepth(const Element &target, QPointF board);           // > 0 inside, < 0 outside, in pixels

// Wire jumps: the spans of a line's course (from its start) that hop over the
// lines under it, and its course with the hops drawn in
qreal hopRadius(const Element &e);
QList<QPointF> hopSpans(const Element &e, const QList<QPointF> &path, const QList<QList<QPointF>> &under);
QList<QPointF> hoppedPath(const QList<QPointF> &path, const QList<QPointF> &spans, qreal radius);

QJsonObject toJson(const Element &e);
bool fromJson(const QJsonObject &o, Element *e);
}
