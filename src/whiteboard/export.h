#pragma once
// Exporting a board (board WhiteboardMore › Export): PNG, SVG or PDF; the
// whole board, the selection, or frames as PDF pages; paper or see-through;
// light or dark paper; 1×, 2× or 3×. A PNG can carry the board inside it (a
// tEXt chunk, "ferrix-board": the board file, compressed, in base64), so
// opening the picture in Whiteboard edits the board again.
#include "render.h"

#include <QImage>
#include <QList>
#include <QPageLayout>
#include <QRectF>
#include <QString>

namespace Wb
{
class Board;

namespace Export
{
struct Options {
    QString format = QStringLiteral("png");   // png, svg, pdf
    QString what = QStringLiteral("board");   // board, selection, frames
    bool transparent = false;
    bool dark = false;
    int scale = 2;
    bool embed = true;
    QList<int> selection;
    Look look;
};

QRectF area(const Board &board, const Options &o);           // board pixels ("frames": the first frame)
QSize pixelSize(const Board &board, const Options &o);
QImage render(const Board &board, const Options &o, qreal scale);
QByteArray withBoard(const QByteArray &png, const QByteArray &boardJson);
// Writes the file; "" when it worked, or what went wrong
QString write(const Board &board, const Options &o, const QString &path);
// Print: a PDF on the print sheet's paper (src/common/print), one page per frame (in slide
// order) or the whole board, each fitted inside the margins on white paper; "" or what went wrong
QString writePrint(const Board &board, const Options &o, const QString &path, const QPageLayout &paper);
}
}
