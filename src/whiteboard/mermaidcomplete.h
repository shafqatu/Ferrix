#pragma once
// Suggestions while typing Mermaid (the editor's list under the caret): the
// kinds of diagram, a flowchart's directions, each kind's own words, the names
// already used (after an arrow, the likeliest first), arrows, shapes with the
// caret between their brackets, snippets, and the "end" a block is waiting
// for. Matched loosely: "sqd" finds sequenceDiagram.
#include <QList>
#include <QString>

namespace Wb::MermaidComplete
{
struct Item {
    QString label;      // as listed
    QString insert;     // put in place of the text from..to
    int caret = -1;     // where the caret goes in `insert` (-1: after it)
    QString detail;     // what it is: "top to bottom", "participant", "Start"…
    QString kind;       // kind, direction, keyword, snippet, name, arrow, shape, end
    int score = 0;
};

struct Result {
    int from = 0;       // the text a choice replaces
    int to = 0;
    QString context;    // kind, direction, line, target, arrow, shape, relation (what the list is for)
    QList<Item> items;
};

// The suggestions at `position` in `text`. Unless `forced` (Ctrl+Space), none
// until there's something typed to go on.
Result complete(const QString &text, int position, bool forced = false, int most = 12);

// How well `typed` matches `candidate`, loosely (letters in order, word
// starts count more); below 0 when it doesn't
int fuzzy(const QString &typed, const QString &candidate);
}
