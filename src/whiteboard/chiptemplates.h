#pragma once
// Ready-made chip-architecture diagrams (the Shapes library's "Chip
// templates", and the AI connection): a system on chip, a multicore CPU, an
// AXI fabric, a network on chip, a RISC pipeline, the memory hierarchy, an
// NPU, clock/reset/power domains, PCIe and DDR. Each is built from the parts
// library's blocks joined by wires, so everything stays editable once placed.
#include <QList>
#include <QString>

namespace Wb
{
class Board;
struct Element;
}

namespace Wb::ChipTemplates
{
struct Info {
    QString id;         // "chip.soc"
    QString name;       // for people (translated with the "Whiteboard" context)
    QString keywords;   // more words search finds it by
};
const QList<Info> &list();
bool isTemplate(const QString &id);
// Adds the template's elements to the board (inside the caller's begin/commit),
// its top-left at the origin, in `style`
bool build(Board &b, const QString &id, const Element &style);
}
