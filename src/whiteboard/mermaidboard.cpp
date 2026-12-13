#include "mermaidboard.h"

#include "graphlayout.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace Wb
{
namespace
{
QRectF itemBounds(const Mermaid::Item &it)
{
    if (isBoxType(it.e.type)) return it.e.box;
    QRectF r = QPolygonF(it.e.points).boundingRect();
    return r;
}

QRectF resultBounds(const Mermaid::Result &r)
{
    QRectF b;
    for (const Mermaid::Item &it : r.items) {
        if (isLinear(it.e.type) && (!it.joinFrom.isEmpty() || !it.joinTo.isEmpty())) continue;   // placed by their shapes
        const QRectF ib = itemBounds(it);
        b = b.isNull() ? ib : b.united(ib);
    }
    return b.isNull() ? QRectF(0, 0, 10, 10) : b;
}

QJsonArray pt(QPointF p) { return QJsonArray{std::round(p.x() * 100) / 100, std::round(p.y() * 100) / 100}; }
QPointF ptFrom(const QJsonValue &v)
{
    const QJsonArray a = v.toArray();
    return a.size() == 2 ? QPointF(a[0].toDouble(), a[1].toDouble()) : QPointF();
}

// Copies what the text decides about an element onto it (geometry, words, kind of line)
void takeShape(Element &e, const Element &from)
{
    e.type = from.type;
    e.angle = from.angle;
    e.text = from.text;
    e.fontSize = from.fontSize;
    e.symbol = from.symbol;
    e.bend = from.bend;
    e.ends = from.ends;
    e.headStart = from.headStart;
    e.headEnd = from.headEnd;
    e.dash = from.dash;
    e.round = from.round;
    if (e.type == Type::Diamond || e.type == Type::Triangle || e.type == Type::Polygon) e.points = from.points;
    e.pressure = from.pressure;
}

void takeColours(Element &e, const Element &from)
{
    e.stroke = from.stroke;
    e.fill = from.fill;
    e.fillKind = from.fillKind;
    e.width = from.width;
    e.opacity = from.opacity;
}

void applyStyle(Element &e, const DiagramStyle &s)
{
    e.sketchy = s.sketchy;
    e.rough = s.rough;
    e.hand = s.hand;
}

// What can be moved by hand and remembered: shapes, and lines that join nothing
// (dividers inside a state's box, a chart's lines); where each one is drawn from
bool placedItem(const Mermaid::Item &it)
{
    return isBoxType(it.e.type) || (!it.e.points.isEmpty() && it.joinFrom.isEmpty() && it.joinTo.isEmpty());
}
bool placedElement(const Element &e)
{
    return isBoxType(e.type) || (!e.points.isEmpty() && !e.start.id && !e.end.id);
}
QPointF anchorOf(const Element &e) { return isBoxType(e.type) ? e.box.topLeft() : e.points.first(); }

// Lines and arrows: joined to the elements their keys name; the rest placed as given
void resolveJoins(Board &board, int diagramId, const Mermaid::Result &r, const QHash<QString, int> &idByKey, QPointF offset)
{
    QHash<QString, const Mermaid::Item *> items;
    for (const Mermaid::Item &it : r.items) items.insert(it.key, &it);
    for (const Mermaid::Item &it : r.items) {
        const int id = idByKey.value(it.key);
        Element *e = board.edit(id);
        if (!e) continue;
        e->owner = diagramId;
        e->key = it.key;
        e->parent = it.parentKey.isEmpty() ? 0 : idByKey.value(it.parentKey, 0);
        if (!isLinear(it.e.type)) continue;
        if (it.joinFrom.isEmpty() && it.joinTo.isEmpty()) {
            // Joins nothing: stays where it was placed (and pinned)
            if (Element *le = board.edit(id)) le->start = le->end = Bind();
            continue;
        }
        const Element *from = it.joinFrom.isEmpty() ? nullptr : board.find(idByKey.value(it.joinFrom));
        const Element *to = it.joinTo.isEmpty() ? nullptr : board.find(idByKey.value(it.joinTo));
        QPointF fa = it.fromAt, ta = it.toAt;
        if (from && to && (fa.isNull() || ta.isNull())) {
            QPointF f2, t2;
            Layout::sides(from->box, to->box, Layout::Direction::TB, &f2, &t2);
            // Choose sides by where the shapes really are, either way round
            const QPointF d = to->box.center() - from->box.center();
            if (std::abs(d.x()) > std::abs(d.y())) Layout::sides(from->box, to->box, Layout::Direction::LR, &f2, &t2);
            if (fa.isNull()) fa = f2;
            if (ta.isNull()) ta = t2;
        }
        e = board.edit(id);
        e->curved = true;   // the layout plans its arrows' curves (mm_graph.cpp course())
        QList<QPointF> pts = it.e.points;
        if (pts.size() < 2) pts = {QPointF(), QPointF(1, 1)};
        for (QPointF &p : pts) p += offset;
        e->points = {pts.first(), pts.last()};
        if (from) {
            e->start = Bind{from->id, fa.isNull() ? QPointF(0.5, 1) : fa};
            e->points.first() = anchorPoint(*from, e->start.at);
        } else e->start = Bind();
        if (to) {
            e->end = Bind{to->id, ta.isNull() ? QPointF(0.5, 0) : ta};
            e->points.last() = anchorPoint(*to, e->end.at);
        } else e->end = Bind();
        fitBoxToPoints(*e);
    }
    Q_UNUSED(items);
}

void setGroups(Board &board, const Mermaid::Result &r, const QHash<QString, int> &idByKey)
{
    QHash<QString, int> groups;
    for (const Mermaid::Item &it : r.items) {
        if (it.groupKey.isEmpty()) continue;
        if (!groups.contains(it.groupKey)) groups.insert(it.groupKey, board.newGroupId());
    }
    for (const Mermaid::Item &it : r.items) {
        Element *e = board.edit(idByKey.value(it.key));
        if (!e) continue;
        e->group = it.groupKey.isEmpty() ? 0 : groups.value(it.groupKey);
    }
}

void fitDiagramBox(Board &board, int diagramId)
{
    QRectF b;
    for (int id : ownedBy(board, diagramId))
        if (const Element *e = board.find(id)) b = b.isNull() ? bounds(*e) : b.united(bounds(*e));
    if (Element *d = board.edit(diagramId); d && !b.isNull()) d->box = b;
}
}

QList<int> ownedBy(const Board &board, int diagramId)
{
    QList<int> out;
    if (!diagramId) return out;
    for (const Element &e : board.elements())
        if (e.owner == diagramId && e.id != diagramId) out << e.id;
    return out;
}

DiagramStyle styleOf(const Element &d)
{
    DiagramStyle s;
    s.sketchy = d.sketchy;
    s.rough = d.rough;
    s.hand = d.hand;
    return s;
}

int placeDiagram(Board &board, const QString &text, const Mermaid::Result &r, QPointF topLeft, const DiagramStyle &style)
{
    Element d;
    d.type = Type::Mermaid;
    d.text = text;
    d.name = r.title.isEmpty() ? Mermaid::kindName(r.kind) : r.title;
    d.sketchy = style.sketchy;
    d.rough = style.rough;
    d.hand = style.hand;
    const QRectF rb = resultBounds(r);
    d.box = QRectF(topLeft, rb.size());
    const int diagramId = board.add(d);
    const QPointF offset = topLeft - rb.topLeft();
    QHash<QString, int> idByKey;
    QJsonObject at;
    for (const Mermaid::Item &it : r.items) {
        Element e = it.e;
        e.id = 0;
        e.seed = 0;
        applyStyle(e, style);
        if (isBoxType(e.type)) e.box.translate(offset);
        else
            for (QPointF &p : e.points) p += offset;
        e.owner = diagramId;
        e.key = it.key;
        const int id = board.add(e);
        idByKey.insert(it.key, id);
        if (placedItem(it)) at.insert(it.key, pt(anchorOf(it.e) - rb.topLeft()));
    }
    resolveJoins(board, diagramId, r, idByKey, offset);
    setGroups(board, r, idByKey);
    if (Element *de = board.edit(diagramId)) {
        QJsonObject extra;
        extra.insert("at", at);
        extra.insert("origin", pt(topLeft));
        de->extra = extra;
    }
    board.refresh();
    // Mind maps lay themselves out on the board's own way
    if (r.kind == Mermaid::Kind::Mindmap)
        for (const Mermaid::Item &it : r.items)
            if (it.parentKey.isEmpty() && idByKey.contains(it.key)) { board.layoutMind(idByKey.value(it.key)); break; }
    fitDiagramBox(board, diagramId);
    return diagramId;
}

void redrawDiagram(Board &board, int diagramId, const QString &text, const Mermaid::Result &r, const DiagramStyle &style)
{
    const Element *dp = board.find(diagramId);
    if (!dp || dp->type != Type::Mermaid) return;
    // What the last text gave each shape: colours still as it gave them follow the
    // new text; colours given by hand stay (colours don't depend on the type, so
    // the default options read them the same)
    QHash<QString, Element> before;
    if (r.ok() && dp->text != text) {
        Mermaid::Options o;
        o.hand = style.hand;
        for (const Mermaid::Item &it : Mermaid::parse(dp->text, o).items) before.insert(it.key, it.e);
    }
    if (Element *d = board.edit(diagramId)) {
        d->text = text;
        d->sketchy = style.sketchy;
        d->rough = style.rough;
        d->hand = style.hand;
    }
    if (!r.ok()) return;    // a mistake: the last good drawing stays
    const Element diagram = *board.find(diagramId);
    const QJsonObject pins = diagram.extra.value("pins").toObject();
    const QRectF rb = resultBounds(r);
    // The diagram keeps its top-left where it was
    QRectF oldGenerated;
    const QJsonObject oldAt = diagram.extra.value("at").toObject();
    const QPointF origin = diagram.extra.contains("origin") ? ptFrom(diagram.extra.value("origin")) : diagram.box.topLeft();
    const QPointF offset = origin - rb.topLeft();

    QHash<QString, int> existing;
    for (int id : ownedBy(board, diagramId))
        if (const Element *e = board.find(id)) existing.insert(e->key, id);

    QHash<QString, int> idByKey;
    QJsonObject at;
    QSet<QString> seen;
    QList<int> order;
    const QJsonArray hiddenList = diagram.extra.value("hidden").toArray();
    QSet<QString> hidden;
    for (const QJsonValue &v : hiddenList) hidden.insert(v.toString());
    const QJsonObject words = diagram.extra.value("words").toObject();
    for (const Mermaid::Item &it : r.items) {
        if (seen.contains(it.key) || hidden.contains(it.key)) continue;
        seen.insert(it.key);
        Element ne = it.e;
        // Words typed on the board that the text couldn't take, while the text still says the same
        if (const QJsonObject w = words.value(it.key).toObject(); !w.isEmpty() && w.value("was").toString() == it.e.text)
            ne.text = w.value("words").toString();
        applyStyle(ne, style);
        // Moved by hand: where the person put it (within the diagram), whatever the layout says now
        const bool pinned = pins.contains(it.key) && placedItem(it);
        const QPointF put = origin + ptFrom(pins.value(it.key));
        if (isBoxType(ne.type)) {
            ne.box.translate(offset);
            if (pinned) ne.box.moveTopLeft(put);
        } else {
            for (QPointF &p : ne.points) p += offset;
            if (pinned) {
                const QPointF d = put - ne.points.first();
                for (QPointF &p : ne.points) p += d;
            }
        }
        if (placedItem(it)) at.insert(it.key, pt(anchorOf(it.e) - rb.topLeft()));
        int id = existing.value(it.key, 0);
        if (id) {
            Element *e = board.edit(id);
            const bool typeChanged = e->type != ne.type;
            const auto was = before.constFind(it.key);
            const bool asDrawn = was != before.constEnd() && e->stroke == was->stroke && e->fill == was->fill
                                 && e->fillKind == was->fillKind && std::abs(e->width - was->width) < 1e-6 && std::abs(e->opacity - was->opacity) < 1e-6;
            takeShape(*e, ne);
            if (it.styled || typeChanged || asDrawn) takeColours(*e, ne);
            applyStyle(*e, style);
            if (isBoxType(e->type)) e->box = ne.box;
            else {
                e->points = ne.points;
                fitBoxToPoints(*e);
            }
        } else {
            ne.id = 0;
            ne.seed = 0;
            ne.owner = diagramId;
            ne.key = it.key;
            id = board.add(ne);
        }
        idByKey.insert(it.key, id);
        order << id;
    }
    // What's no longer in the text goes
    QList<int> gone;
    for (auto i = existing.begin(); i != existing.end(); ++i)
        if (!idByKey.contains(i.key())) gone << i.value();
    board.remove(gone);
    resolveJoins(board, diagramId, r, idByKey, offset);
    setGroups(board, r, idByKey);
    // Stacked in the text's order, where the diagram sits
    board.toFront(order);
    if (Element *d = board.edit(diagramId)) {
        QJsonObject extra = d->extra;
        extra.insert("at", at);
        extra.insert("origin", pt(origin));
        // Hidden shapes the text no longer has are forgotten (written again, they show)
        QSet<QString> keys;
        for (const Mermaid::Item &it : r.items) keys.insert(it.key);
        QJsonArray keep;
        for (const QJsonValue &v : hiddenList)
            if (keys.contains(v.toString())) keep.append(v);
        if (keep.isEmpty()) extra.remove("hidden");
        else extra.insert("hidden", keep);
        d->extra = extra;
        d->name = r.title.isEmpty() ? Mermaid::kindName(r.kind) : r.title;
    }
    board.refresh();
    if (r.kind == Mermaid::Kind::Mindmap)
        for (const Mermaid::Item &it : r.items)
            if (it.parentKey.isEmpty() && idByKey.contains(it.key) && !pins.contains(it.key)) { board.layoutMind(idByKey.value(it.key)); break; }
    fitDiagramBox(board, diagramId);
    Q_UNUSED(oldGenerated);
    Q_UNUSED(oldAt);
}

void makePlain(Board &board, int diagramId)
{
    for (int id : ownedBy(board, diagramId))
        if (Element *e = board.edit(id)) {
            e->owner = 0;
            e->key.clear();
        }
    board.remove({diagramId});
}

void rememberMoves(Board &board, const QList<int> &movedIds)
{
    // Per diagram: where its shapes were drawn, and where they are now
    QHash<int, QList<int>> byDiagram;
    for (int id : movedIds)
        if (const Element *e = board.find(id); e && e->owner && placedElement(*e)) byDiagram[e->owner] << id;
    for (auto i = byDiagram.begin(); i != byDiagram.end(); ++i) {
        const Element *d = board.find(i.key());
        if (!d) continue;
        // The whole diagram moved together: its origin moves, nothing is pinned
        const QList<int> all = ownedBy(board, i.key());
        int boxes = 0;
        for (int id : all)
            if (const Element *e = board.find(id); e && placedElement(*e)) ++boxes;
        const QPointF origin = d->extra.contains("origin") ? ptFrom(d->extra.value("origin")) : d->box.topLeft();
        const QJsonObject at = d->extra.value("at").toObject();
        QJsonObject pins = d->extra.value("pins").toObject();
        if (i.value().size() >= boxes) {
            // Shift the origin by how far the first one moved from where it was drawn
            const Element *e = board.find(i.value().first());
            const QPointF drawn = origin + (pins.contains(e->key) ? ptFrom(pins.value(e->key)) : ptFrom(at.value(e->key)));
            const QPointF moved = anchorOf(*e) - drawn;
            Element *de = board.edit(i.key());
            QJsonObject extra = de->extra;
            extra.insert("origin", pt(origin + moved));
            de->extra = extra;
            continue;
        }
        for (int id : i.value()) {
            const Element *e = board.find(id);
            if (!e || !at.contains(e->key)) continue;
            // Kept as where it is within the diagram; back where it was drawn, it follows the layout again
            const QPointF drawn = origin + ptFrom(at.value(e->key));
            if ((anchorOf(*e) - drawn).manhattanLength() < 0.5) pins.remove(e->key);
            else pins.insert(e->key, pt(anchorOf(*e) - origin));
        }
        Element *de = board.edit(i.key());
        QJsonObject extra = de->extra;
        extra.insert("pins", pins);
        if (!extra.contains("origin")) extra.insert("origin", pt(origin));
        de->extra = extra;
    }
}

QString renameInText(const QString &text, const QString &key, const QString &newLabel, const Mermaid::Options &o)
{
    const Mermaid::Result r = Mermaid::parse(text, o);
    for (const Mermaid::Item &it : r.items) {
        if (it.key != key || it.line < 1 || it.labelFrom < 0 || it.labelTo < it.labelFrom) continue;
        QStringList lines = text.split('\n');
        if (it.line > lines.size()) return text;
        QString &l = lines[it.line - 1];
        if (it.labelTo > l.size()) return text;
        QString label = newLabel;
        label.replace('\n', QStringLiteral("<br>"));
        // Words with Mermaid's own marks in them go in quotes
        static const QString special = QStringLiteral("[](){}|<>;:\"#");
        bool needsQuotes = false;
        for (const QChar c : label) needsQuotes = needsQuotes || special.contains(c);
        const QString old = l.mid(it.labelFrom, it.labelTo - it.labelFrom);
        const bool wasQuoted = old.startsWith('"') && old.endsWith('"') && old.size() >= 2;
        if (wasQuoted || needsQuotes) {
            label.replace('"', QStringLiteral("#quot;"));
            label = '"' + label + '"';
        }
        l = l.left(it.labelFrom) + label + l.mid(it.labelTo);
        return lines.join('\n');
    }
    return text;
}

QString deleteFromText(const QString &text, const QStringList &keys, const Mermaid::Options &o)
{
    const Mermaid::Result r = Mermaid::parse(text, o);
    QSet<int> drop;
    const QSet<QString> want(keys.begin(), keys.end());
    for (const Mermaid::Item &it : r.items) {
        if (!want.contains(it.key)) continue;
        for (int l : it.lines) drop.insert(l);
        if (it.lines.isEmpty() && it.line > 0) drop.insert(it.line);
    }
    if (drop.isEmpty()) return text;
    const QStringList lines = text.split('\n');
    QStringList out;
    for (int i = 0; i < lines.size(); ++i)
        if (!drop.contains(i + 1)) out << lines[i];
    return out.join('\n');
}

void shiftDiagram(Element &d, QPointF delta)
{
    if (d.type != Type::Mermaid || delta.isNull() || !d.extra.contains("origin")) return;
    d.extra.insert("origin", pt(ptFrom(d.extra.value("origin")) + delta));
}

Mermaid::Options optionsFor(const Element &d, const Mermaid::Options &base)
{
    Mermaid::Options o = base;
    o.hand = d.hand;
    return o;
}

bool renameOwned(Board &board, int id, const QString &words, const Mermaid::Options &base)
{
    const Element *e = board.find(id);
    if (!e || !e->owner || e->key.isEmpty()) return false;
    const Element *d = board.find(e->owner);
    if (!d || d->type != Type::Mermaid) return false;
    const QString key = e->key;
    const int diagramId = d->id;
    const Mermaid::Options o = optionsFor(*d, base);
    const QString text = renameInText(d->text, key, words, o);
    if (text != d->text) {
        // The words the text had for it no longer apply
        if (Element *de = board.edit(diagramId)) {
            QJsonObject extra = de->extra;
            QJsonObject w = extra.value("words").toObject();
            w.remove(key);
            extra.insert("words", w);
            de->extra = extra;
        }
        const Element *dd = board.find(diagramId);
        const Mermaid::Result r = Mermaid::parse(text, o);
        if (r.ok()) {
            redrawDiagram(board, diagramId, text, r, styleOf(*dd));
            return true;
        }
    }
    // The text can't say it (or saying it would break the text): the words stay as typed
    QString was;
    for (const Mermaid::Item &it : Mermaid::parse(board.find(diagramId)->text, o).items)
        if (it.key == key) { was = it.e.text; break; }
    if (Element *de = board.edit(diagramId)) {
        QJsonObject extra = de->extra;
        QJsonObject w = extra.value("words").toObject();
        w.insert(key, QJsonObject{{"was", was}, {"words", words}});
        extra.insert("words", w);
        de->extra = extra;
    }
    if (Element *ee = board.edit(id)) ee->text = words;
    return true;
}

QList<int> forgetOwned(Board &board, const QList<int> &ids, const Mermaid::Options &base)
{
    QSet<int> whole;                    // diagrams going altogether
    QHash<int, QStringList> keysOf;     // diagram → the keys of its shapes going
    QList<int> rest;
    for (int id : ids) {
        const Element *e = board.find(id);
        if (!e) continue;
        if (e->type == Type::Mermaid) whole.insert(id);
    }
    for (int id : ids) {
        const Element *e = board.find(id);
        if (!e) continue;
        if (e->type == Type::Mermaid || !e->owner || !board.find(e->owner)) rest << id;
        else if (!whole.contains(e->owner) && !e->key.isEmpty()) keysOf[e->owner] << e->key;
    }
    for (int d : whole) rest << ownedBy(board, d);
    for (auto i = keysOf.begin(); i != keysOf.end(); ++i) {
        const Element *d = board.find(i.key());
        if (!d) continue;
        const int diagramId = d->id;
        const Mermaid::Options o = optionsFor(*d, base);
        const QString text = deleteFromText(d->text, i.value(), o);
        const Mermaid::Result r = Mermaid::parse(text, o);
        if (text != d->text && r.ok()) {
            redrawDiagram(board, diagramId, text, r, styleOf(*d));
            // What the text still draws (it was named on lines of its own) is hidden instead
        }
        QStringList still;
        QList<int> stillIds;
        for (int id : ownedBy(board, diagramId))
            if (const Element *e = board.find(id); e && i.value().contains(e->key)) {
                still << e->key;
                stillIds << id;
            }
        if (!still.isEmpty()) {
            Element *de = board.edit(diagramId);
            QJsonObject extra = de->extra;
            QJsonArray hidden = extra.value("hidden").toArray();
            for (const QString &k : still) hidden.append(k);
            extra.insert("hidden", hidden);
            de->extra = extra;
            rest << stillIds;
        }
    }
    // Duplicates out, in board order
    QSet<int> want(rest.begin(), rest.end());
    QList<int> out;
    for (const Element &e : board.elements())
        if (want.contains(e.id)) out << e.id;
    return out;
}
}
