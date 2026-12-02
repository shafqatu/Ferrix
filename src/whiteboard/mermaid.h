#pragma once
// Mermaid on the board (canvas boards WhiteboardMermaid and
// WhiteboardMermaidTemplates): Mermaid text is read by Whiteboard itself and
// drawn as ordinary board elements (shapes, joined arrows, words), laid out
// by Whiteboard's own code. Every Mermaid kind is read; a kind from a newer
// Mermaid becomes a text card. Links and click actions never run.
//
// Each kind has a reader in its own file (mm_*.cpp) that turns the text into
// Items: board Elements plus how each ties back to the text (its key, its
// line, where its words are), so the board and the text can follow each other.
#include "element.h"

#include <QHash>
#include <QList>
#include <QPointF>
#include <QSizeF>
#include <QString>
#include <QStringList>

namespace Wb::Mermaid
{
enum class Kind {
    Unknown,
    Flowchart, Sequence, Class, State, ER, Mindmap, Requirement, C4, Block, Architecture, Git, ZenUML,
    Pie, Quadrant, XY, Sankey, Radar, Treemap, Packet,
    Gantt, Timeline, Journey, Kanban
};

// A mistake (error: nothing new is drawn) or a skipped line (warning: the rest still draws)
struct Diagnostic {
    int line = 0;          // 1-based line in the whole text
    int column = 0;        // 0-based column where the problem starts
    int length = 0;        // how much to underline (0: to the end of the line)
    bool error = false;
    QString message;       // plain words: "The label starts with | but never ends. Add a | after it."
};

// One thing drawn from the text
struct Item {
    // The element as drawn, in the diagram's own coordinates (any origin;
    // the board moves the whole diagram where it goes). id 0. Set its type,
    // geometry, words, and only the style the diagram itself says (a classDef
    // fill, a pie slice's colour, a done task's fill); everything else takes
    // the board's style.
    Element e;
    QString key;              // stable across edits: "n:pub", "e:pub>notes#0", "title"
    // Lines and arrows joined to other items (their keys); the joining points
    // are fractions of those items' boxes (empty: the board picks the sides facing each other)
    QString joinFrom, joinTo;
    QPointF fromAt, toAt;
    QString parentKey;        // mind maps: the idea this branches from (the board draws the branch)
    QString groupKey;         // items that move together (a class box and its words and lines)
    int line = -1;            // where it's defined (1-based), -1: nowhere in particular
    int labelFrom = -1, labelTo = -1;   // its words' columns on that line [from, to), for renaming on the board
    QList<int> lines;         // every line that mentions it (deleting it from the board removes these)
    bool styled = false;      // its colours came from the text (classDef, style): kept over the board's own
};

struct Result {
    Kind kind = Kind::Unknown;
    QString title;            // `title …`, front matter `title:`, or "" (the board then names it after the kind)
    QList<Item> items;        // bottom to top: containers first
    QList<Diagnostic> diagnostics;
    QString summary;          // "7 shapes · 7 arrows", "3 people · 5 messages"
    bool ok() const;          // no errors
    int errorCount() const;
    int warningCount() const;
};

// How the words will be drawn (sizes depend on the type)
struct Options {
    bool hand = true;                      // hand-drawn type (Caveat) or the theme's
    QString handFont = QStringLiteral("Caveat");
    QString normalFont = QStringLiteral("Inter");
};

// ---- the whole thing ----------------------------------------------------------------
Kind kindOf(const QString &text, int *headerLine = nullptr, int *headerColumn = nullptr);
QString kindName(Kind kind);          // "Flowchart", "Sequence", "Entity relationship"…
QString kindId(Kind kind);            // "flowchart", "sequence"… (templates)
QString kindGroup(Kind kind);         // "Diagram", "Chart" or "Plan"
QList<Kind> allKinds();
bool looksLikeMermaid(const QString &text);   // pasted text: does it start with a Mermaid kind?
Result parse(const QString &text, const Options &options = Options());
QString templateText(Kind kind);      // a small, plain example of each kind
// Markdown: the text of every ```mermaid block
QStringList blocksInMarkdown(const QString &markdown);

// ---- shared by the readers ------------------------------------------------------------
// The text as lines, with what every reader needs done first: front matter
// (--- title: … ---) read and blanked, %% comments blanked (positions kept),
// and %%{init}%% directives turned into "skipped" warnings.
struct Source {
    QStringList lines;        // the original lines (index 0 = line 1)
    QStringList code;         // the same lines with comments and front matter blanked (same columns)
    QString title;            // from front matter
    int header = -1;          // 0-based index of the line naming the kind
    QList<Diagnostic> diagnostics;
    explicit Source(const QString &text);
    int count() const { return int(code.size()); }
};

// Sizes of words as they'll be drawn
QSizeF textSize(const QString &text, qreal fontSize, const Options &o, qreal wrapWidth = 0);
// Common font sizes (hand-drawn units; the theme's type draws at 0.62 of these)
constexpr qreal kLabel = 20, kSmall = 16, kTitle = 30, kHeading = 24;

// Helpers that build Items
Item box(Type type, const QString &key, const QRectF &rect, const QString &label = QString(), qreal fontSize = kLabel);
Item words(const QString &key, QPointF topLeft, const QString &text, const Options &o, qreal fontSize = kSmall, bool bold = false);
Item arrow(const QString &key, const QString &from, const QString &to, const QString &label = QString(), bool head = true);
Item line(const QString &key, QPointF a, QPointF b, Dash dash = Dash::Solid);
// A box just big enough for its words (with room around them)
QSizeF fitLabel(const QString &label, const Options &o, qreal fontSize = kLabel, QSizeF minimum = QSizeF(110, 48), qreal wrap = 220);
// "#BBF7D0", "red", "rgb(1,2,3)" → colour (invalid when it isn't one)
QColor colourFrom(QString css);
// A label written "…" or plain, with Mermaid's markdown `**`/`_`/<br> turned into plain words and new lines
QString cleanLabel(QString s);
// The board's soft fills, for readers that colour things in turn
const QList<QColor> &softFills();
QString summaryOf(const QList<Item> &items);   // "7 shapes · 7 arrows"

// ---- the readers (one per kind, in mm_*.cpp) -------------------------------------------------
Result readFlowchart(const Source &s, const Options &o);
Result readState(const Source &s, const Options &o);
Result readBlock(const Source &s, const Options &o);
Result readArchitecture(const Source &s, const Options &o);
Result readRequirement(const Source &s, const Options &o);
Result readC4(const Source &s, const Options &o);
Result readSequence(const Source &s, const Options &o);
Result readZenUML(const Source &s, const Options &o);
Result readGit(const Source &s, const Options &o);
Result readClass(const Source &s, const Options &o);
Result readER(const Source &s, const Options &o);
Result readPie(const Source &s, const Options &o);
Result readQuadrant(const Source &s, const Options &o);
Result readXY(const Source &s, const Options &o);
Result readSankey(const Source &s, const Options &o);
Result readRadar(const Source &s, const Options &o);
Result readTreemap(const Source &s, const Options &o);
Result readPacket(const Source &s, const Options &o);
Result readGantt(const Source &s, const Options &o);
Result readTimeline(const Source &s, const Options &o);
Result readJourney(const Source &s, const Options &o);
Result readKanban(const Source &s, const Options &o);
Result readMindmap(const Source &s, const Options &o);

// Templates live with their readers
QString templateFlowchart(); QString templateState(); QString templateBlock(); QString templateArchitecture();
QString templateRequirement(); QString templateC4(); QString templateSequence(); QString templateZenUML();
QString templateGit(); QString templateClass(); QString templateER(); QString templatePie(); QString templateQuadrant();
QString templateXY(); QString templateSankey(); QString templateRadar(); QString templateTreemap(); QString templatePacket();
QString templateGantt(); QString templateTimeline(); QString templateJourney(); QString templateKanban(); QString templateMindmap();
}
