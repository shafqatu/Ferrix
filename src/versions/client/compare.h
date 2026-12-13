#pragma once
// Two versions of a file side by side: which words are only in the old one,
// which only in the new one, and which cells of a sheet differ. Plain
// functions on what the sealed readers found (no file is read here).
#include <QList>
#include <QString>
#include <QStringList>

namespace versions
{
/** A paragraph, a heading, a list item, a line of plain text, a table's row… */
struct Block
{
    QString kind = QStringLiteral("p");   // p, title, head, item, line, row, picture
    int level = 1;
    QString text;
};

/** A block as it's shown: its words as HTML, the changed ones in <span class="x">. */
struct Shown
{
    QString kind;
    int level = 1;
    QString html;
    bool changed = false;
};

struct TextChange
{
    QList<Shown> then, now;
    int gone = 0, came = 0;                // words only in the old one, only in the new one
    int firstThen = -1, firstNow = -1;     // the first block with a change
    bool same() const { return gone == 0 && came == 0; }
};
TextChange compareText(const QList<Block> &then, const QList<Block> &now);

struct Sheet
{
    QString name;
    QList<QStringList> rows;
};

struct Cell
{
    QString text;
    bool changed = false;
};

struct SheetChange
{
    QString name;
    QList<QList<Cell>> then, now;
    QList<int> widths;       // each column's longest text, in characters
    int changed = 0;         // cells that differ
    int firstThen = -1, firstNow = -1;
};
/** Sheets by their names; one that's only in the old or the new one is all changed. */
QList<SheetChange> compareSheets(const QList<Sheet> &then, const QList<Sheet> &now);

/** Plain text as blocks, a line each. */
QList<Block> linesOf(const QString &text);
/** Comma- or tab-separated text as a sheet. */
Sheet sheetOf(const QString &text, QChar between);

/** For the tests: which places of `a` and `b` go together, in order. */
QList<std::pair<int, int>> matching(const QList<int> &a, const QList<int> &b);
}
