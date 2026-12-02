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
enum class Type { Rect, Ellipse, Diamond, Triangle, Line, Arrow, Pen, Highlighter, Text, Sticky, Picture, Frame, Symbol, Polygon, Mermaid };
enum class Fill { None, Solid, Hatched };
enum class Dash { Solid, Dashed, Dotted };
enum class Ends { None, End, Both };

// One end of a line or arrow joined to a shape: the shape's id and the
// joining point, as a fraction of the shape's unrotated box (0.5, 0 = top middle)
struct Bind {
    int id = 0;
    QPointF at;
    bool operator==(const Bind &) const = default;
};

// Geometry by type (board pixels, y down):
//   box types (Rect, Ellipse, Diamond, Triangle, Text, Sticky, Picture, Frame, Symbol):
//       `box`, turned by `angle` degrees clockwise around its centre.
//       Diamond and Triangle: `points` are their corners as fractions of the box.
//   Line, Arrow: `points` = start and end on the board (never turned: angle 0);
//       `bend` bows the middle out along the normal; `box` follows the points.
//   Pen, Highlighter: `points` on the board, `pressure` one per point (empty: none);
//       `box` follows the points.
//   Polygon: `points` are its corners as fractions of the box (any number, 3 or more).
//   Mermaid: a diagram drawn from Mermaid text. `text` holds the text, `name`
//       its title, `box` the drawing's extent; it isn't drawn itself. The
//       elements it drew have `owner` = its id and a `key` from the text, and
//       `extra` keeps what the person changed by hand ("pins": key → [dx, dy]).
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
    int order = 0;              // frame: its place among the slides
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
    // Worked out by the board, not saved: which way a joined end leaves its shape
    QPointF startNormal, endNormal;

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
bool linearIsStraight(const Element &e);

// Where a joining point is on the board, and which way it faces
QPointF anchorPoint(const Element &target, QPointF at);
QPointF anchorNormal(const Element &target, QPointF at);
QList<QPointF> anchorsOf(const Element &target);  // the four joining points, as fractions

QJsonObject toJson(const Element &e);
bool fromJson(const QJsonObject &o, Element *e);
}
