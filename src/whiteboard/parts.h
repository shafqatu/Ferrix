#pragma once
// The parts library: logic gates, latches and flip-flops, datapath and memory
// blocks, electronic components, chip-architecture blocks, flowchart, UML and
// ER shapes, containers, arrows and callouts. The Shapes sidebar lists them
// (catalog()); the AI connection places them by the same ids.
//
// A part is a Symbol element whose `symbol` is the part's id. Its settings
// are in `extra` (inputs, ways, bits, iec, invert, negClock, setReset, ports,
// lanes, flipH, flipV, ref), its words in `text`. A part is drawn here as
// plain geometry in its box, which the renderer gives the board's look
// (sketchy or clean). Pins are where wires join: an arrow or line dropped on
// a pin is bound to it (Bind::at is the pin's spot), and moves with the part.
//
// Catalog items are what the sidebar offers. Most are a part with preset
// settings ("nand" is the part "and" with invert on); a few make plain board
// shapes (shape.rect, shape.ellipse…), polygons (poly.hexagon…) or the older
// library symbols (process, database…), which have no pins.
#include <QColor>
#include <QJsonObject>
#include <QList>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QString>
#include <QStringList>

namespace Wb
{
struct Element;
}

namespace Wb::Parts
{
struct Stroke {
    QPolygonF pts;
    bool closed = false;
    bool smooth = false;    // a curve through the points, not corners
    bool dashed = false;
    qreal round = 0;        // closed, corners rounded this much (a rounded box)
};

struct Label {
    QPointF at;             // anchor: the text's left, middle or right end (by align), vertically centred
    QString text;
    int align = 0x0004;     // Qt::AlignHCenter
    qreal size = 12;        // pixels, in the plain type
    bool bold = false;
    bool over = false;      // a bar over it (Q̄)
    bool under = false;     // underlined (a key attribute)
    bool words = false;     // one of the element's own words (hidden while they're edited)
};

struct Tint {
    QPolygonF area;         // filled with a colour of its own (a timing diagram's values)
    QColor colour;
};

struct Pin {
    QString name;
    QPointF at;             // fraction of the box, as drawn (flips included)
    QPointF dir;            // the way a wire leaves it
    int bus = 0;            // 0: a wire; -1: a bus; n: a bus n wide
};

struct Drawing {
    QList<Stroke> strokes;
    QList<QRectF> rings;    // circles and ellipses (inversion bubbles…)
    QList<QRectF> dots;     // filled dots
    QList<QPolygonF> solids;// filled shapes (arrowheads, the dark plate…)
    QList<Tint> tints;      // areas in colours of their own, under the lines
    QList<Label> labels;
    QPolygonF body;         // what a fill covers, and the outline joins follow
    QRectF words;           // where the element's own words go; empty: they aren't drawn
    int wordsAlign = 0x0084;// Qt::AlignCenter
    bool ownText = false;   // the part lays its words out itself (labels with words = true)
    QList<Pin> pins;
};

struct Item {
    QString id;             // what the sidebar and the AI use
    QString part;           // the part (or shape.rect, poly.hexagon, a library symbol)
    QString name;           // for people (translated with the "Whiteboard" context)
    QString category;
    QString keywords;       // more words search finds it by
    QJsonObject settings;   // presets
};

// ---- the catalog --------------------------------------------------------------------
const QList<Item> &catalog();
const Item *item(const QString &id);
QStringList categories();
// Best matches first: name, id, keywords; "nand3" also finds nand with 3 inputs
QList<Item> search(const QString &query, int limit = 40);
// A quick-add phrase as an item with settings ("nand3", "mux8", "reg16", "dff"); empty id if nothing fits
Item quick(const QString &phrase);

// An element for an item, `centre` in board pixels, in `style` (the board's
// current look); a part's settings preset, its size and default words set
Element make(const Item &item, QPointF centre, const Element &style);
Element make(const QString &itemId, QPointF centre, const Element &style);

// ---- parts ----------------------------------------------------------------------------
bool isPart(const QString &id);
QString partName(const QString &id);
QString nameOf(const Element &e);                       // the library's name for it as set ("NAND gate", not "AND gate")
QStringList settingKeys(const QString &part);           // which settings it takes
QJsonObject settingsOf(const Element &e);               // its settings, defaults filled in
QSizeF sizeFor(const QString &part, const QJsonObject &settings);
QString refPrefix(const QString &part);                 // "U", "R", "C"…; empty: not numbered

Drawing draw(const Element &e);                         // in e.box, unrotated (board pixels)
QList<Pin> pins(const Element &e);
QPolygonF unitBody(const Element &e);                   // the body as fractions of the box
QRectF wordsRect(const Element &e, int *align = nullptr);
bool ownText(const Element &e);
// The pin nearest `at` (a fraction of the box) within `reach` board pixels; -1: none
int pinNear(const Element &e, QPointF board, qreal reach);
// The pins wires go in and out of, for putting a part into a wire: -1 if it has none
int inputPin(const Element &e);
int outputPin(const Element &e);
}
