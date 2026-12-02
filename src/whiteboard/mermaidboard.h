#pragma once
// A Mermaid diagram on the board: a Mermaid element holding the text, and the
// ordinary elements drawn from it (owner = the Mermaid element, key = their
// name in the text). Drawing again from changed text keeps what the person
// did by hand: shapes they moved stay put (pins), colours they gave a shape
// stay with its name, and elements no longer in the text go away.
#include "board.h"
#include "mermaid.h"

namespace Wb
{
// The style a diagram is drawn in (sketchy, how sketchy, hand-drawn words)
struct DiagramStyle {
    bool sketchy = true;
    qreal rough = 1;
    bool hand = true;
};

// Draws `text` as a new diagram with its top-left at `topLeft`; returns the Mermaid element's id.
// Call inside board.begin()/commit(). `result` must be parse(text).
int placeDiagram(Board &board, const QString &text, const Mermaid::Result &result, QPointF topLeft, const DiagramStyle &style);
// Draws an existing diagram again from `text` (call inside begin()/commit()).
// With a mistake in the text nothing is redrawn, but the text is kept.
void redrawDiagram(Board &board, int diagramId, const QString &text, const Mermaid::Result &result, const DiagramStyle &style);
// The diagram lets go of its text: its shapes become ordinary ones
void makePlain(Board &board, int diagramId);
// What the person moved by hand: remembered so the next drawing keeps it there
void rememberMoves(Board &board, const QList<int> &movedIds);
// Every element a diagram drew
QList<int> ownedBy(const Board &board, int diagramId);
// The style a diagram was drawn in
DiagramStyle styleOf(const Element &diagram);

// The diagram moved: where it's drawn from moves too (pasting, dragging it whole)
void shiftDiagram(Element &diagram, QPointF delta);
// The options a diagram is read with (its hand-drawn or normal words)
Mermaid::Options optionsFor(const Element &diagram, const Mermaid::Options &base);

// The board changes the text. Words typed on a diagram's shape rename it in the
// text (or, where the text can't say it, stay as typed); call inside begin()/commit().
// False when the element isn't part of a diagram.
bool renameOwned(Board &board, int id, const QString &words, const Mermaid::Options &base);
// Shapes deleted from diagrams: their lines leave the text (or, where they have
// none, they're hidden). Returns what's left to remove the ordinary way
// (the ids not in a diagram, and whole diagrams with everything they drew).
QList<int> forgetOwned(Board &board, const QList<int> &ids, const Mermaid::Options &base);

// The text edits behind those
QString renameInText(const QString &text, const QString &key, const QString &newLabel, const Mermaid::Options &o);
QString deleteFromText(const QString &text, const QStringList &keys, const Mermaid::Options &o);
}
