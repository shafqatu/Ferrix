// Mermaid diagrams on the board (canvas board WhiteboardMermaid): adding one
// from text, drawing it again as the text changes, its block outline with the
// name tab, the style switch, letting go of the text, and pasting Mermaid.
#include "canvas.h"
#include "mermaidboard.h"

#include <QClipboard>
#include <QJsonObject>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace Wb
{
namespace
{
constexpr qreal kMinZoomForDiagrams = 0.1;

// The design's pin: "moved by you", drawn on shapes moved by hand (24-unit box)
QPainterPath pinMark()
{
    static const QPointF pts[] = {{14.5, 3.5}, {20.5, 9.5}, {18, 10.5}, {14.5, 14}, {15, 18}, {13, 20}, {9, 16}, {4.5, 20.5},
                                  {3.5, 19.5}, {8, 15}, {4, 11}, {6, 9}, {10, 9.5}, {13.5, 6}};
    QPainterPath p;
    p.moveTo(pts[0]);
    for (const QPointF &q : pts) p.lineTo(q);
    p.closeSubpath();
    return p;
}

// Everything a diagram drew, and the diagram itself, moved by delta
void moveDiagram(Board &b, int id, QPointF delta)
{
    if (delta.isNull()) return;
    for (int o : ownedBy(b, id)) {
        Element *e = b.edit(o);
        if (!e) continue;
        if (isBoxType(e->type)) e->box.translate(delta);
        else {
            for (QPointF &p : e->points) p += delta;
            fitBoxToPoints(*e);
        }
    }
    if (Element *d = b.edit(id)) {
        d->box.translate(delta);
        shiftDiagram(*d, delta);
    }
    b.refresh();
}

QRectF drawnBounds(const Board &b, int id)
{
    const QList<int> owned = ownedBy(b, id);
    QRectF r = b.contentBounds(QSet<int>(owned.begin(), owned.end()));
    if (r.isNull())
        if (const Element *d = b.find(id)) r = d->box;
    return r;
}
}

Mermaid::Options Canvas::mermaidOptions() const
{
    Mermaid::Options o;
    o.hand = true;
    o.handFont = m_look.handFont;
    o.normalFont = m_look.normalFont;
    return o;
}

int Canvas::diagramOf(int id) const
{
    const Element *e = m_board ? m_board->find(id) : nullptr;
    if (!e) return 0;
    if (e->type == Type::Mermaid) return e->id;
    if (e->owner)
        if (const Element *d = m_board->find(e->owner); d && d->type == Type::Mermaid) return d->id;
    return 0;
}

int Canvas::diagramId() const
{
    if (!m_board || m_sel.isEmpty()) return 0;
    int d = 0;
    for (int id : m_sel) {
        const int dd = diagramOf(id);
        if (!dd || (d && dd != d)) return 0;
        d = dd;
    }
    return d;
}

bool Canvas::diagramWhole() const
{
    const int d = diagramId();
    return d && m_sel.contains(d);
}

QRectF Canvas::diagramBox() const
{
    const int d = diagramId();
    if (!d) return {};
    const QRectF b = drawnBounds(*m_board, d);
    return QRectF(itemAt(b.topLeft()), itemAt(b.bottomRight()));
}

QString Canvas::diagramName() const
{
    const Element *d = m_board ? m_board->find(diagramId()) : nullptr;
    return d ? d->name : QString();
}

bool Canvas::diagramSketchy() const
{
    const Element *d = m_board ? m_board->find(diagramId()) : nullptr;
    return d ? d->sketchy : true;
}

QString Canvas::diagramText(int id) const
{
    const Element *d = m_board ? m_board->find(id) : nullptr;
    return d && d->type == Type::Mermaid ? d->text : QString();
}

int Canvas::addDiagram(const QString &text, qreal x, qreal y, bool linked, int sketchy)
{
    if (!m_board || text.trimmed().isEmpty()) return 0;
    if (m_editingId) cancelEdit();
    const QString src = text.left(200000);
    DiagramStyle st;
    st.sketchy = sketchy < 0 ? m_defaults.value("style").toString() != QLatin1String("normal") : sketchy == 1;
    st.rough = st.sketchy ? roughFor(m_defaults.value("rough", "medium").toString()) : 0;
    if (st.sketchy && st.rough <= 0) st.rough = 1;
    st.hand = st.sketchy;
    Mermaid::Options o = mermaidOptions();
    o.hand = st.hand;
    const Mermaid::Result r = Mermaid::parse(src, o);

    m_board->begin();
    const int id = placeDiagram(*m_board, src, r, QPointF(), st);
    const QRectF b = drawnBounds(*m_board, id);
    QPointF centre = x < 0 || y < 0 ? boardAt(QPointF(width() / 2, height() / 2)) : boardAt(QPointF(x, y));
    if (x < 0 || y < 0) {
        // Not over what's on the board already: the nearest free room to the middle of the view
        QList<QRectF> taken;
        const QList<int> mine = ownedBy(*m_board, id);
        const QSet<int> skip(mine.begin(), mine.end());
        for (const Element &e : m_board->elements())
            if (e.id != id && !skip.contains(e.id) && e.type != Type::Frame && e.type != Type::Mermaid && m_board->onPage(e))
                taken << bounds(e).adjusted(-24, -24, 24, 24);
        const qreal step = std::max(80.0, std::max(b.width(), b.height()) * 0.5);
        auto freeAt = [&](QPointF c) {
            QRectF r = b;
            r.moveCenter(c);
            for (const QRectF &t : taken)
                if (t.intersects(r)) return false;
            return true;
        };
        if (!freeAt(centre)) {
            QList<QPointF> tries;
            for (int ring = 1; ring <= 8; ++ring)
                for (int k = 0; k < 8 * ring; ++k) {
                    const qreal a = 2 * M_PI * k / (8 * ring);
                    tries << centre + QPointF(std::cos(a), std::sin(a)) * step * ring;
                }
            for (const QPointF &c : tries)
                if (freeAt(c)) {
                    centre = c;
                    break;
                }
        }
    }
    moveDiagram(*m_board, id, QPointF(std::round(centre.x() - b.center().x()), std::round(centre.y() - b.center().y())));
    QList<int> owned = ownedBy(*m_board, id);
    if (!linked) makePlain(*m_board, id);
    m_board->commit();
    setTool("select");
    setSelection(linked ? QList<int>{id} : owned);

    // Too big to see: zoom out until it fits (never in); out of sight: brought into view
    const QRectF all = linked ? drawnBounds(*m_board, id) : m_board->contentBounds(QSet<int>(owned.begin(), owned.end()));
    if (!all.isNull() && width() > 0 && height() > 0) {
        const QRectF seen(boardAt(QPointF(0, 0)), boardAt(QPointF(width(), height())));
        if (all.width() * m_zoom > width() * 0.92 || all.height() * m_zoom > height() * 0.92) {
            const qreal z = std::max(0.1, std::min(width() * 0.9 / all.width(), height() * 0.9 / all.height()));
            setView(all.center() - QPointF(width(), height()) / (2 * z), z);
        } else if (!seen.contains(all)) {
            centreOn(all.center().x(), all.center().y());
        }
    }
    return linked ? id : 0;
}

void Canvas::redrawDiagram(int id, const QString &text)
{
    if (!m_board) return;
    const Element *d = m_board->find(id);
    if (!d || d->type != Type::Mermaid || d->text == text) return;
    const DiagramStyle style = styleOf(*d);
    const Mermaid::Result r = Mermaid::parse(text.left(200000), optionsFor(*d, mermaidOptions()));
    m_board->begin();
    m_board->mergeWithLast(QStringLiteral("mermaid:%1").arg(id));
    Wb::redrawDiagram(*m_board, id, text.left(200000), r, style);
    m_board->commit();
}

void Canvas::setDiagramStyle(int id, bool sketchy)
{
    if (!m_board) return;
    const Element *d = m_board->find(id);
    if (!d || d->type != Type::Mermaid || d->sketchy == sketchy) return;
    DiagramStyle style = styleOf(*d);
    style.sketchy = sketchy;
    style.hand = sketchy;
    style.rough = sketchy ? (style.rough > 0 ? style.rough : 1) : style.rough;
    const QString text = d->text;
    Mermaid::Options o = mermaidOptions();
    o.hand = style.hand;
    const Mermaid::Result r = Mermaid::parse(text, o);
    m_board->begin();
    Wb::redrawDiagram(*m_board, id, text, r, style);
    // With a mistake in the text nothing is drawn again, but the look still changes
    for (int o2 : ownedBy(*m_board, id))
        if (Element *e = m_board->edit(o2)) {
            e->sketchy = style.sketchy;
            e->rough = style.rough;
            e->hand = style.hand;
        }
    m_board->commit();
}

void Canvas::makeDiagramPlain(int id)
{
    if (!m_board) return;
    const Element *d = m_board->find(id);
    if (!d || d->type != Type::Mermaid) return;
    const QList<int> owned = ownedBy(*m_board, id);
    m_board->begin();
    makePlain(*m_board, id);
    m_board->commit();
    setSelection(owned);
    emit message(tr("Plain shapes now: Undo links them to the text again"));
}

bool Canvas::copyDiagramText(int id)
{
    if (!mayCopy()) return false;
    const QString text = diagramText(id);
    if (text.isEmpty()) return false;
    QGuiApplication::clipboard()->setText(text);
    emit message(tr("Copied as Mermaid text"));
    return true;
}

void Canvas::selectDiagram(int id)
{
    if (diagramOf(id)) setSelection({diagramOf(id)});
}

void Canvas::showDiagram(int id)
{
    if (!m_board || !m_board->find(id) || width() <= 0 || height() <= 0) return;
    // Room above for the name tab and the toolbar (screen pixels), a margin elsewhere; never zoomed in
    const qreal above = 120, below = 40, side = 40;
    const QRectF d = drawnBounds(*m_board, id);
    if (d.isEmpty()) return;
    qreal z = m_zoom;
    if (d.width() * z > width() - 2 * side || d.height() * z > height() - above - below)
        z = std::clamp(std::min((width() - 2 * side) / d.width(), (height() - above - below) / d.height()), kMinZoomForDiagrams, m_zoom);
    const qreal spare = std::max(0.0, height() - above - below - d.height() * z);
    setView(QPointF(d.center().x() - width() / (2 * z), d.top() - (above + spare / 2) / z), z);
}

bool Canvas::pasteMermaid()
{
    if (!m_board) return false;
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
    const QString text = mime && mime->hasText() ? mime->text() : QString();
    if (text.trimmed().isEmpty()) {
        emit message(tr("The clipboard has no text to draw"));
        return false;
    }
    const QPointF at = m_pointerInside ? m_pointer : QPointF(-1, -1);
    QStringList blocks = Mermaid::blocksInMarkdown(text);
    if (blocks.isEmpty()) blocks << text;
    int last = 0;
    QPointF p = at;
    for (const QString &b : blocks) {
        last = addDiagram(b, p.x(), p.y());
        if (p.x() >= 0) p += QPointF(40, 40);
    }
    if (last) setSelection({last});
    return last != 0;
}

void Canvas::pasteAsTextInstead()
{
    if (!m_board || !m_pastedDiagram || !m_board->find(m_pastedDiagram)) return;
    const QRectF b = drawnBounds(*m_board, m_pastedDiagram);
    QList<int> gone = ownedBy(*m_board, m_pastedDiagram);
    gone << m_pastedDiagram;
    Element t = styled(Type::Text);
    t.text = m_pastedText.left(20000);
    fitText(t);
    t.box.moveCenter(b.center());
    m_board->begin();
    m_board->remove(gone);
    const int id = m_board->add(t);
    m_board->commit();
    m_pastedDiagram = 0;
    m_pastedText.clear();
    setSelection({id});
}

QList<int> Canvas::removeWithText(const QList<int> &ids)
{
    if (!m_board) return ids;
    return forgetOwned(*m_board, ids, mermaidOptions());
}

// The block: a dashed outline around the diagram, and its name tab above it
void Canvas::paintDiagramBlock(QPainter *p)
{
    m_diagramTab = QRectF();
    const int d = diagramId();
    if (!d || m_editingId) return;
    const Element *de = m_board->find(d);
    if (!de) return;
    const bool whole = m_sel.contains(d);
    const QRectF r = diagramBox().adjusted(-14, -14, 14, 14);
    QColor ink = m_accent;
    if (!whole) ink.setAlphaF(0.55f);
    QPen dashed(ink, 1.5, Qt::DashLine);
    dashed.setDashPattern({5, 4});
    p->setPen(dashed);
    p->setBrush(Qt::NoBrush);
    p->drawRect(r);

    QFont f(m_look.normalFont);
    f.setPixelSize(12);
    f.setWeight(QFont::DemiBold);
    const QString label = whole ? tr("Mermaid · %1 · linked to its text").arg(de->name) : tr("Mermaid · %1").arg(de->name);
    const QFontMetricsF fm(f);
    const qreal w = std::min(fm.horizontalAdvance(label) + 36, std::max(420.0, r.width()));
    const QRectF tab(r.left(), r.top() - 22, w, 22);
    QPainterPath shape;
    const qreal rad = m_square ? 0 : 6;
    shape.moveTo(tab.bottomLeft());
    shape.lineTo(tab.left(), tab.top() + rad);
    shape.quadTo(tab.topLeft(), QPointF(tab.left() + rad, tab.top()));
    shape.lineTo(tab.right() - rad, tab.top());
    shape.quadTo(tab.topRight(), QPointF(tab.right(), tab.top() + rad));
    shape.lineTo(tab.bottomRight());
    shape.closeSubpath();
    p->setPen(Qt::NoPen);
    p->setBrush(ink);
    p->drawPath(shape);
    // The Mermaid mark: lines of text and two joined boxes
    const QPointF o = tab.topLeft() + QPointF(8, 5);
    const qreal s = 12.0 / 24;
    p->setPen(QPen(Qt::white, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->setBrush(Qt::NoBrush);
    auto L = [&](qreal x1, qreal y1, qreal x2, qreal y2) { p->drawLine(o + QPointF(x1, y1) * s, o + QPointF(x2, y2) * s); };
    L(4, 5, 11, 5);
    L(4, 9, 9, 9);
    L(4, 13, 11, 13);
    p->drawRect(QRectF(o + QPointF(15, 4) * s, QSizeF(5, 4) * s));
    p->drawRect(QRectF(o + QPointF(15, 16) * s, QSizeF(5, 4) * s));
    L(17.5, 8, 17.5, 16);
    p->setFont(f);
    p->setPen(Qt::white);
    p->drawText(tab.adjusted(26, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft, fm.elidedText(label, Qt::ElideRight, tab.width() - 34));
    m_diagramTab = tab;

    // Shapes moved by hand: a pin at their top right ("stays put when the text changes")
    const QJsonObject pins = de->extra.value("pins").toObject();
    if (!pins.isEmpty()) {
        static const QPainterPath mark = pinMark();
        for (int o : ownedBy(*m_board, d)) {
            const Element *e = m_board->find(o);
            if (!e || !isBoxType(e->type) || e->type == Type::Text || !pins.contains(e->key)) continue;
            const QPointF at = itemAt(e->box.topRight()) + QPointF(-12, -17);
            p->save();
            p->translate(at);
            p->scale(26.0 / 24, 26.0 / 24);
            p->setPen(QPen(Qt::white, 1.4 * 24 / 26, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p->setBrush(m_accent);
            p->drawPath(mark);
            p->restore();
        }
    }
}
}
