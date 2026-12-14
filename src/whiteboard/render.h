#pragma once
// Draws a board with QPainter. The on-screen board, thumbnails, Present and
// every export (PNG, SVG, PDF) use this same code, so what is exported is
// what was on screen.
#include "element.h"
#include "parts.h"

#include <QColor>
#include <QFont>
#include <QHash>
#include <QPainterPath>
#include <QSet>
#include <climits>

class QPainter;

namespace Wb
{
class Board;

struct Look {
    bool darkPaper = false;
    QString normalFont = QStringLiteral("Inter");      // the theme's type
    QString handFont = QStringLiteral("Caveat");
    bool frameChrome = true;     // frames' outlines and names
    bool exporting = false;      // full-size pictures
    int hideTextOf = 0;          // words being typed over (the editor shows them)
    QSet<int> faded;             // about to be erased
    QSet<int> hidden;
    QSet<int> only;              // empty: everything
    QRectF visible;              // empty: everything
    qreal zoom = 1;              // screen pixels per board pixel (keeps frame names readable)
    int page = INT_MIN;          // the page drawn (Board::kHere: the one shown); `only` overrides it
};

class Renderer
{
  public:
    void paint(QPainter *p, const Board &board, const Look &look);
    void paintElement(QPainter *p, const Board &board, const Element &e, const Look &look);
    void paintBranch(QPainter *p, const Board &board, const Element &child, const Look &look);
    void forget(int id) { m_cache.remove(id); }
    void clear() { m_cache.clear(); }

    // Colours on dark paper: light and dark swapped, hue kept
    static QColor ink(const QColor &c, bool dark);
    static QColor paperColour(bool dark);
    static QColor dotColour(bool dark);
    static QColor hatchColour(const Element &e);
    // The type for an element's words, at its size
    static QFont font(const Element &e, const Look &look);
    // Where an element's words sit, unrotated; and how they're aligned
    static QRectF textRect(const Element &e, const Look &look);
    static int textFlags(const Element &e);
    static QSizeF measure(const QString &text, const QFont &font, qreal wrapWidth = 0);
    static qreal cornerRadius(const Element &e);
    static bool labelBelow(const Element &e);
    // A part's small words (pin names), in the element's type at `px` pixels
    static QFont labelFont(const Element &e, const Look &look, qreal px, bool bold);

  private:
    struct Paths {
        quint64 rev = 0;
        QPainterPath stroke, fill, hatch;
        QPainterPath inkFill, paperFill;   // arrowheads: filled in the line's colour, or in the paper's
        QPainterPath dashed;               // parts: their dashed lines
        QList<Parts::Label> labels;        // parts: their pin names and words
        QList<Parts::Tint> tints;          // parts: areas in colours of their own
        bool fillIsStroke = false;   // pressure ink: the stroke is a filled outline
    };
    const Paths &paths(const Element &e);
    static void addHead(Paths &c, const QString &kind, QPointF from, QPointF tip, qreal size, quint32 seed, qreal rough);
    QHash<int, Paths> m_cache;
};
}
