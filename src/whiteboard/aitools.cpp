#include "aitools.h"

#include "board.h"
#include "chiptemplates.h"
#include "export.h"
#include "mermaidboard.h"
#include "parts.h"
#include "waves.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QHash>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace Wb::Ai
{
namespace
{
QString tr(const char *s) { return QCoreApplication::translate("Ai", s); }
QString tr(const char *s, const char *c, int n) { return QCoreApplication::translate("Ai", s, c, n); }

// ---- reading what the AI asked, forgivingly --------------------------------------------

qreal num(const QJsonObject &a, const char *key, qreal fallback = qQNaN())
{
    const QJsonValue v = a.value(QLatin1String(key));
    if (v.isDouble()) return v.toDouble();
    if (v.isString()) {
        bool ok = false;
        const qreal n = v.toString().trimmed().remove(QStringLiteral("px")).toDouble(&ok);
        if (ok) return n;
    }
    return fallback;
}
bool has(const QJsonObject &a, const char *key) { return a.contains(QLatin1String(key)) && !a.value(QLatin1String(key)).isNull(); }
QString str(const QJsonObject &a, const char *key) { return a.value(QLatin1String(key)).toVariant().toString().trimmed(); }
bool flag(const QJsonObject &a, const char *key, bool fallback)
{
    const QJsonValue v = a.value(QLatin1String(key));
    if (v.isBool()) return v.toBool();
    if (v.isString()) {
        const QString s = v.toString().toLower();
        if (s == "true" || s == "yes" || s == "on" || s == "1") return true;
        if (s == "false" || s == "no" || s == "off" || s == "0") return false;
    }
    if (v.isDouble()) return v.toDouble() != 0;
    return fallback;
}
QList<int> idsOf(const QJsonObject &a)
{
    QList<int> out;
    auto take = [&](const QJsonValue &v) {
        if (v.isDouble()) out << v.toInt();
        else if (v.isString()) {
            for (const QString &s : v.toString().split(QRegularExpression(QStringLiteral("[,\\s]+")), Qt::SkipEmptyParts)) {
                bool ok = false;
                const int n = QString(s).remove(QLatin1Char('#')).toInt(&ok);
                if (ok) out << n;
            }
        }
    };
    for (const char *k : {"ids", "id", "items", "item"}) {
        const QJsonValue v = a.value(QLatin1String(k));
        if (v.isArray())
            for (const QJsonValue &x : v.toArray()) take(x.isObject() ? x.toObject().value("id") : x);
        else take(v);
    }
    return out;
}

QColor colourNamed(const QString &name, bool fill, bool *ok)
{
    static const QHash<QString, std::pair<const char *, const char *>> named = {
        {"black", {"#1E293B", "#CBD5E1"}}, {"ink", {"#1E293B", "#CBD5E1"}},     {"red", {"#DC2626", "#FECACA"}},
        {"orange", {"#EA580C", "#FED7AA"}}, {"yellow", {"#CA8A04", "#FEF08A"}}, {"amber", {"#D97706", "#FDE68A"}},
        {"green", {"#16A34A", "#BBF7D0"}},  {"teal", {"#0D9488", "#99F6E4"}},   {"cyan", {"#0891B2", "#A5F3FC"}},
        {"blue", {"#2563EB", "#BFDBFE"}},   {"indigo", {"#4F46E5", "#C7D2FE"}}, {"purple", {"#7C3AED", "#DDD6FE"}},
        {"violet", {"#7C3AED", "#DDD6FE"}}, {"pink", {"#DB2777", "#FBCFE8"}},   {"grey", {"#64748B", "#E2E8F0"}},
        {"gray", {"#64748B", "#E2E8F0"}},   {"white", {"#FFFFFF", "#FFFFFF"}},  {"brown", {"#92400E", "#FDE7C7"}},
    };
    const QString n = name.trimmed().toLower();
    if (named.contains(n)) {
        *ok = true;
        return QColor(QLatin1String(fill ? named[n].second : named[n].first));
    }
    const QColor c = QColor::fromString(name.trimmed());
    *ok = c.isValid();
    return c;
}

// The look the AI asked for, onto an element; what it couldn't read
QStringList applyStyle(Element &e, const QJsonObject &a)
{
    QStringList problems;
    bool ok = true;
    for (const char *k : {"colour", "color", "stroke", "line_colour", "line_color"}) {
        if (!has(a, k)) continue;
        const QColor c = colourNamed(str(a, k), false, &ok);
        if (ok) e.stroke = c;
        else problems << tr("a colour “%1”").arg(str(a, k));
        break;
    }
    for (const char *k : {"fill", "fill_colour", "fill_color", "background"}) {
        if (!has(a, k)) continue;
        const QString f = str(a, k).toLower();
        if (f == "none" || f == "transparent" || f == "false") {
            e.fillKind = Fill::None;
        } else {
            const QColor c = colourNamed(f, true, &ok);
            if (ok) {
                e.fill = c;
                if (e.fillKind == Fill::None) e.fillKind = Fill::Solid;
            } else problems << tr("a fill “%1”").arg(str(a, k));
        }
        break;
    }
    if (has(a, "fill_style")) {
        const QString f = str(a, "fill_style").toLower();
        e.fillKind = f == "hatched" ? Fill::Hatched : f == "none" ? Fill::None : Fill::Solid;
    }
    for (const char *k : {"line", "dash", "line_style"}) {
        if (!has(a, k)) continue;
        const QString d = str(a, k).toLower();
        e.dash = d.startsWith("dash") ? Dash::Dashed : d.startsWith("dot") ? Dash::Dotted : Dash::Solid;
        break;
    }
    if (flag(a, "dashed", false)) e.dash = Dash::Dashed;
    for (const char *k : {"thickness", "line_width", "stroke_width"}) {
        if (!has(a, k)) continue;
        const QString t = str(a, k).toLower();
        const qreal n = num(a, k);
        e.width = t == "thin" ? 1 : t == "bold" || t == "thick" ? 4 : t == "medium" ? 2 : std::isnan(n) ? e.width : std::clamp(n, 0.5, 20.0);
        break;
    }
    if (has(a, "sketchy")) {
        e.sketchy = flag(a, "sketchy", e.sketchy);
        e.hand = e.sketchy;
        if (e.sketchy && e.rough <= 0) e.rough = 1;
    }
    if (has(a, "rounded")) e.round = flag(a, "rounded", e.round);
    if (has(a, "opacity")) {
        const qreal o = num(a, "opacity", 1);
        e.opacity = std::clamp(o > 1 ? o / 100 : o, 0.05, 1.0);
    }
    if (has(a, "font_size") || has(a, "text_size")) {
        const char *k = has(a, "font_size") ? "font_size" : "text_size";
        const QString s = str(a, k).toUpper();
        const qreal n = num(a, k);
        e.fontSize = s == "S" ? 16 : s == "M" ? 24 : s == "L" ? 32 : s == "XL" ? 48 : std::isnan(n) ? e.fontSize : std::clamp(n, 8.0, 160.0);
    }
    return problems;
}

QString kindOf(const Element &e)
{
    if (e.type == Type::Symbol) return Parts::isPart(e.symbol) ? QStringLiteral("part") : QStringLiteral("shape");
    return typeName(e.type);
}

QJsonArray rounded(QPointF p) { return {std::round(p.x()), std::round(p.y())}; }

QJsonObject describe(const Board &b, const Element &e, bool full)
{
    QJsonObject o{{"id", e.id}, {"type", kindOf(e)}};
    if (!e.text.isEmpty() && e.type != Type::Mermaid) o["text"] = full ? e.text : e.text.left(120);
    if (isLinear(e.type)) {
        auto end = [&](const Bind &bd, QPointF p) -> QJsonValue {
            if (!bd.id) return rounded(p);
            QJsonObject j{{"id", bd.id}};
            if (const Element *t = b.find(bd.id)) {
                if (t->type == Type::Symbol && Parts::isPart(t->symbol)) {
                    const QList<Parts::Pin> pins = Parts::pins(*t);
                    for (const Parts::Pin &pin : pins)
                        if (QLineF(pin.at, bd.at).length() < 0.02) j["pin"] = pin.name;
                }
            }
            return j;
        };
        o["from"] = end(e.start, e.points.value(0));
        o["to"] = end(e.end, e.points.value(e.points.size() - 1));
        o["arrow"] = e.type == Type::Arrow ? (e.ends == Ends::Both ? "both" : e.ends == Ends::None ? "none" : "end") : "none";
        if (e.elbow) o["route"] = "elbow";
        else if (e.bend != 0) o["route"] = "curve";
        const int bus = e.extra.value(QStringLiteral("bus")).toInt();
        if (bus > 1) o["bus"] = bus;
    } else {
        o["x"] = std::round(e.box.x());
        o["y"] = std::round(e.box.y());
        o["w"] = std::round(e.box.width());
        o["h"] = std::round(e.box.height());
        if (e.angle != 0) o["angle"] = std::round(e.angle);
    }
    if (e.type == Type::Symbol) {
        if (Parts::isPart(e.symbol)) {
            o["part"] = e.symbol;
            o["name"] = Parts::nameOf(e);
            const QString ref = e.extra.value(QStringLiteral("ref")).toString();
            if (!ref.isEmpty()) o["ref"] = ref;
            if (full) {
                // Only the settings this part takes
                const QJsonObject all = Parts::settingsOf(e);
                QJsonObject own;
                for (const QString &k : Parts::settingKeys(e.symbol))
                    if (all.contains(k)) own.insert(k, all.value(k));
                if (!own.isEmpty()) o["settings"] = own;
                QJsonArray pins;
                for (const Parts::Pin &p : Parts::pins(e)) pins.append(p.name);
                o["pins"] = pins;
            }
        } else o["symbol"] = e.symbol;
    }
    if (e.type == Type::Mermaid) {
        o["mermaid"] = full ? e.text : e.text.section(QLatin1Char('\n'), 0, 0).trimmed();
        o["parts"] = int(ownedBy(b, e.id).size());
    }
    if (e.type == Type::Frame) o["name"] = e.name;
    if (e.owner) o["diagram"] = e.owner;
    if (e.group) o["group"] = e.group;
    if (e.locked) o["locked"] = true;
    if (full) {
        o["colour"] = e.stroke.name();
        if (e.fillKind != Fill::None) o["fill"] = e.fill.name();
    }
    return o;
}

// What's on a page, as the AI sees it: a diagram's drawn parts left out (the diagram stands for them)
QList<const Element *> onPage(const Board &b, int page, bool diagramParts = false)
{
    QList<const Element *> out;
    for (const Element &e : b.elements()) {
        if (e.type == Type::Page || !b.onPage(e, page)) continue;
        if (e.owner && !diagramParts) continue;
        out << &e;
    }
    return out;
}

// ---- which item the AI means ----------------------------------------------------------

struct Ref {
    int id = 0;
    QString pin;
    QString error;
};

Ref resolve(const Board &b, const QJsonValue &v, int page)
{
    Ref r;
    if (v.isDouble()) {
        r.id = v.toInt();
    } else if (v.isObject()) {
        const QJsonObject o = v.toObject();
        Ref inner = resolve(b, o.contains("id") ? o.value("id") : o.value("text"), page);
        if (o.contains("pin")) inner.pin = o.value("pin").toVariant().toString();
        return inner;
    } else {
        QString s = v.toString().trimmed();
        if (s.isEmpty()) {
            r.error = tr("Say which item: its id, its text, or a part's name and pin (U1.Q).");
            return r;
        }
        bool ok = false;
        const int n = QString(s).remove(QLatin1Char('#')).toInt(&ok);
        if (ok) r.id = n;
        else {
            // "U1.Q", "U1:Q", "U1 pin Q"
            static const QRegularExpression refPin(QStringLiteral("^([A-Za-z]+\\d+)\\s*(?:[.:]|\\s+pin\\s+)\\s*(\\S+)$"));
            QRegularExpressionMatch m = refPin.match(s);
            QString who = s;
            if (m.hasMatch()) {
                who = m.captured(1);
                r.pin = m.captured(2);
            }
            const QList<const Element *> here = onPage(b, page, true);
            auto pick = [&](auto test) -> int {
                for (const Element *e : here)
                    if (!isLinear(e->type) && test(*e)) return e->id;
                return 0;
            };
            r.id = pick([&](const Element &e) { return e.extra.value(QStringLiteral("ref")).toString().compare(who, Qt::CaseInsensitive) == 0; });
            if (!r.id) {
                // Words: the same, then starting so, then holding them
                const QString w = s.toLower();
                r.id = pick([&](const Element &e) { return e.text.trimmed().toLower() == w || e.name.trimmed().toLower() == w; });
                if (!r.id) r.id = pick([&](const Element &e) { return !e.text.isEmpty() && e.text.toLower().startsWith(w); });
                if (!r.id) r.id = pick([&](const Element &e) { return e.text.toLower().contains(w); });
                if (!r.id) r.id = pick([&](const Element &e) {
                    return e.type == Type::Symbol && Parts::isPart(e.symbol) && Parts::nameOf(e).toLower() == w;
                });
                if (r.id) r.pin.clear();
            }
            if (!r.id) {
                r.error = tr("Nothing on this page is “%1”. Use an id from get_board, the words on it, or a part's ref (U1).").arg(s);
                return r;
            }
        }
    }
    const Element *e = b.find(r.id);
    if (!e || e->type == Type::Page) {
        r.error = tr("There's no item %1 on the board (get_board lists them).").arg(r.id);
        r.id = 0;
    }
    return r;
}

// A part's pin by name ("Q", "clk", "out", "in2", "3")
int pinNamed(const Element &e, const QString &name, QString *error)
{
    const QList<Parts::Pin> pins = Parts::pins(e);
    const QString n = name.trimmed();
    for (int i = 0; i < pins.size(); ++i)
        if (pins[i].name.compare(n, Qt::CaseInsensitive) == 0) return i;
    const QString l = n.toLower();
    if (l == "out" || l == "output" || l == "y") {
        const int o = Parts::outputPin(e);
        if (o >= 0) return o;
    }
    if (l == "in" || l == "input") {
        const int i = Parts::inputPin(e);
        if (i >= 0) return i;
    }
    static const QRegularExpression numbered(QStringLiteral("^(?:in|input|pin)?\\s*(\\d+)$"));
    const QRegularExpressionMatch m = numbered.match(l);
    if (m.hasMatch()) {
        const int k = m.captured(1).toInt();
        if (k >= 1 && k <= pins.size()) return k - 1;
    }
    QStringList names;
    for (const Parts::Pin &p : pins) names << p.name;
    if (error) *error = tr("%1 has no pin “%2”. Its pins: %3.").arg(Parts::nameOf(e), name, names.join(QStringLiteral(", ")));
    return -1;
}

bool isPartEl(const Element *e) { return e && e->type == Type::Symbol && Parts::isPart(e->symbol); }

// Where a new thing of this size goes: where asked (x, y: its top-left; or
// cx, cy: its middle), else in sight and clear of what's there
QPointF placeFor(const Board &b, const Context &ctx, const QJsonObject &a, QSizeF size, const QSet<int> &ignore = {})
{
    if (!std::isnan(num(a, "x")) && !std::isnan(num(a, "y"))) return {num(a, "x"), num(a, "y")};
    if (!std::isnan(num(a, "cx")) && !std::isnan(num(a, "cy"))) return QPointF(num(a, "cx"), num(a, "cy")) - QPointF(size.width() / 2, size.height() / 2);
    QList<QRectF> taken;
    for (const Element *e : onPage(b, b.page(), true))
        if (e->type != Type::Frame && e->type != Type::Mermaid && !ignore.contains(e->id)) taken << bounds(*e).adjusted(-30, -30, 30, 30);
    QPointF centre;
    if (ctx.live && ctx.view.isValid()) centre = ctx.view.center();
    else {
        const QRectF all = b.contentBounds({}, b.page());
        centre = all.isNull() ? QPointF(size.width() / 2 + 40, size.height() / 2 + 40)
                              : QPointF(all.right() + 80 + size.width() / 2, all.top() + size.height() / 2);
    }
    auto freeAt = [&](QPointF c) {
        QRectF r(QPointF(), size);
        r.moveCenter(c);
        for (const QRectF &t : taken)
            if (t.intersects(r)) return false;
        return true;
    };
    if (!freeAt(centre)) {
        const qreal step = std::max<qreal>(60, std::max(size.width(), size.height()) * 0.5);
        bool found = false;
        for (int ring = 1; ring <= 10 && !found; ++ring)
            for (int k = 0; k < 8 * ring && !found; ++k) {
                const qreal t = 2 * M_PI * k / (8 * ring);
                const QPointF c = centre + QPointF(std::cos(t), std::sin(t)) * step * ring;
                if (freeAt(c)) {
                    centre = c;
                    found = true;
                }
            }
    }
    return QPointF(std::round(centre.x() - size.width() / 2), std::round(centre.y() - size.height() / 2));
}

void shift(Board &b, int id, QPointF d)
{
    Element *e = b.edit(id);
    if (!e) return;
    if (e->type == Type::Mermaid) {
        for (int o : ownedBy(b, id)) shift(b, o, d);
        e = b.edit(id);
        e->box.translate(d);
        shiftDiagram(*e, d);
        return;
    }
    if (isBoxType(e->type)) e->box.translate(d);
    else {
        for (QPointF &p : e->points) p += d;
        fitBoxToPoints(*e);
    }
}

QString nextRef(const Board &b, const QString &prefix)
{
    int most = 0;
    const QRegularExpression re(QStringLiteral("^%1(\\d+)").arg(QRegularExpression::escape(prefix)));
    for (const Element &e : b.elements()) {
        const QRegularExpressionMatch m = re.match(e.extra.value(QStringLiteral("ref")).toString());
        if (m.hasMatch()) most = std::max(most, m.captured(1).toInt());
    }
    return prefix + QString::number(most + 1);
}

QSizeF textSize(const QString &text, qreal fontSize)
{
    const QStringList lines = text.split(QLatin1Char('\n'));
    qsizetype longest = 1;
    for (const QString &l : lines) longest = std::max(longest, l.size());
    return {std::max<qreal>(40, longest * fontSize * 0.56 + 12), lines.size() * fontSize * 1.35 + 8};
}

Reply fail(const QString &why)
{
    Reply r;
    r.error = why;
    return r;
}

QString partWord(const Element &e) { return Parts::nameOf(e); }

// ---- the tools -------------------------------------------------------------------------

Reply getBoard(Board &b, const QJsonObject &a, Context &ctx)
{
    Reply r;
    const int page = has(a, "page") ? b.pageKeys().value(int(num(a, "page", 1)) - 1, b.page()) : b.page();
    const bool full = str(a, "detail") == QLatin1String("full");
    QJsonArray items;
    int count = 0;
    for (const Element *e : onPage(b, page, flag(a, "diagram_parts", false))) {
        if (++count > 400) break;
        items.append(describe(b, *e, full));
    }
    QJsonArray pages;
    const QVariantList ps = b.pages();
    for (const QVariant &p : ps) {
        const QVariantMap m = p.toMap();
        pages.append(QJsonObject{{"number", m.value("number").toInt()}, {"name", m.value("name").toString()},
                                 {"items", m.value("count").toInt()}, {"shown", m.value("key").toInt() == page}});
    }
    r.result = {{"mode", ctx.live ? "live" : "file"}, {"board", b.name()}, {"pages", pages}, {"items", items}};
    if (!ctx.live) r.result["file"] = ctx.file;
    if (count > 400) r.result["more"] = tr("Only the first 400 items are listed; use find_items to narrow it.");
    if (ctx.live) {
        if (ctx.view.isValid())
            r.result["view"] = QJsonObject{{"x", std::round(ctx.view.x())}, {"y", std::round(ctx.view.y())},
                                           {"w", std::round(ctx.view.width())}, {"h", std::round(ctx.view.height())}};
        QJsonArray sel;
        for (int id : ctx.selection) sel.append(id);
        r.result["selected"] = sel;
    }
    const QRectF all = b.contentBounds({}, page);
    if (!all.isNull())
        r.result["bounds"] = QJsonObject{{"x", std::round(all.x())}, {"y", std::round(all.y())}, {"w", std::round(all.width())}, {"h", std::round(all.height())}};
    return r;
}

Reply findItems(Board &b, const QJsonObject &a, Context &)
{
    Reply r;
    const QString text = str(a, "text").toLower(), type = str(a, "type").toLower(), part = str(a, "part").toLower();
    QJsonArray items;
    for (const Element *e : onPage(b, b.page(), true)) {
        if (!text.isEmpty() && !e->text.toLower().contains(text) && !e->name.toLower().contains(text)
            && e->extra.value(QStringLiteral("ref")).toString().toLower() != text)
            continue;
        if (!type.isEmpty() && kindOf(*e) != type && typeName(e->type) != type) continue;
        if (!part.isEmpty() && !(isPartEl(e) && (e->symbol.toLower().contains(part) || Parts::nameOf(*e).toLower().contains(part)))) continue;
        items.append(describe(b, *e, true));
        if (items.size() >= 100) break;
    }
    r.result = {{"items", items}, {"count", items.size()}};
    return r;
}

Reply addShape(Board &b, const QJsonObject &a, Context &ctx)
{
    QString shape = str(a, "shape").toLower();
    if (shape.isEmpty()) shape = str(a, "type").toLower();
    if (shape.isEmpty()) shape = QStringLiteral("rectangle");
    static const QHash<QString, Type> basic = {
        {"rect", Type::Rect},       {"rectangle", Type::Rect},     {"box", Type::Rect},         {"square", Type::Rect},
        {"process", Type::Rect},    {"ellipse", Type::Ellipse},    {"circle", Type::Ellipse},   {"oval", Type::Ellipse},
        {"diamond", Type::Diamond}, {"decision", Type::Diamond},   {"rhombus", Type::Diamond},  {"triangle", Type::Triangle},
        {"text", Type::Text},       {"label", Type::Text},         {"title", Type::Text},       {"sticky", Type::Sticky},
        {"note", Type::Sticky},     {"sticky note", Type::Sticky}, {"frame", Type::Frame},      {"slide", Type::Frame},
    };
    const QString text = has(a, "text") ? a.value("text").toVariant().toString() : str(a, "label");
    Element e = ctx.style;
    e.angle = 0;
    QSizeF size;
    if (basic.contains(shape)) {
        e.type = basic.value(shape);
        const bool rounded = shape == "square" || shape == "circle";
        switch (e.type) {
        case Type::Text: {
            if (shape == "title") e.fontSize = 40;
            applyStyle(e, a);
            size = textSize(text.isEmpty() ? QStringLiteral("Text") : text, e.fontSize);
            break;
        }
        case Type::Sticky: size = {200, 200}; e.fill = QColor(0xFE, 0xF0, 0x8A); e.fillKind = Fill::Solid; break;
        case Type::Frame: size = {640, 400}; break;
        case Type::Ellipse: size = rounded ? QSizeF(110, 110) : QSizeF(160, 100); break;
        case Type::Diamond: size = {160, 110}; break;
        case Type::Triangle: size = {130, 110}; break;
        default: size = rounded ? QSizeF(110, 110) : QSizeF(170, 80); break;
        }
    } else {
        // Anything else: the Shapes library's best match ("cylinder", "cloud", "person", "server")
        const QList<Parts::Item> found = Parts::search(shape, 1);
        if (found.isEmpty())
            return fail(tr("There's no shape called “%1”. Basic ones: rectangle, ellipse, diamond, triangle, text, sticky, frame; "
                           "search_shapes finds the rest.").arg(shape));
        Element made = Parts::make(found.first(), QPointF(), ctx.style);
        e = made;
        size = e.box.size();
    }
    if (!std::isnan(num(a, "width"))) size.setWidth(std::max<qreal>(4, num(a, "width")));
    if (!std::isnan(num(a, "w"))) size.setWidth(std::max<qreal>(4, num(a, "w")));
    if (!std::isnan(num(a, "height"))) size.setHeight(std::max<qreal>(4, num(a, "height")));
    if (!std::isnan(num(a, "h"))) size.setHeight(std::max<qreal>(4, num(a, "h")));
    const QStringList problems = applyStyle(e, a);
    if (e.type == Type::Frame) e.name = text.isEmpty() ? tr("Frame") : text;
    else e.text = text;
    e.box = QRectF(placeFor(b, ctx, a, size), size);
    const int id = b.add(e);
    ctx.touched << id;
    ctx.step = e.type == Type::Text ? tr("wrote “%1”").arg(text.left(30)) : tr("added a %1").arg(shape);
    Reply r;
    r.changes = true;
    r.result = describe(b, *b.find(id), false);
    if (!problems.isEmpty()) r.result["not_understood"] = problems.join(QStringLiteral("; "));
    return r;
}

Reply addPart(Board &b, const QJsonObject &a, Context &ctx)
{
    QString want = str(a, "part");
    if (want.isEmpty()) want = str(a, "name");
    if (want.isEmpty()) return fail(tr("Say which part: \"nand3\", \"dff\", \"mux4\", \"register 8\", \"cpu\"… (search_shapes lists them)."));
    Parts::Item it;
    if (const Parts::Item *known = Parts::item(want)) it = *known;
    else it = Parts::quick(want);
    if (it.id.isEmpty()) {
        const QList<Parts::Item> found = Parts::search(want, 1);
        if (!found.isEmpty()) it = found.first();
    }
    if (it.id.isEmpty()) return fail(tr("No part is called “%1”. Try search_shapes.").arg(want));
    const QJsonObject settings = a.value("settings").toObject();
    for (auto i = settings.begin(); i != settings.end(); ++i) it.settings.insert(i.key(), i.value());
    Element e = Parts::make(it, QPointF(), ctx.style);
    const QStringList problems = applyStyle(e, a);
    if (has(a, "label") || has(a, "text")) e.text = has(a, "label") ? a.value("label").toVariant().toString() : a.value("text").toVariant().toString();
    if (isPartEl(&e)) {
        const QString prefix = Parts::refPrefix(e.symbol);
        if (has(a, "ref")) e.extra.insert(QStringLiteral("ref"), str(a, "ref"));
        else if (!prefix.isEmpty()) e.extra.insert(QStringLiteral("ref"), nextRef(b, prefix));
    }
    if (has(a, "rotate")) e.angle = std::fmod(num(a, "rotate", 0), 360);
    if (flag(a, "flip_h", false)) e.extra.insert(QStringLiteral("flipH"), !e.extra.value(QStringLiteral("flipH")).toBool());
    if (flag(a, "flip_v", false)) e.extra.insert(QStringLiteral("flipV"), !e.extra.value(QStringLiteral("flipV")).toBool());
    const QSizeF size = e.box.size();
    e.box.moveTopLeft(placeFor(b, ctx, a, size));
    const int id = b.add(e);
    ctx.touched << id;
    const Element *made = b.find(id);
    ctx.step = tr("added %1").arg(partWord(*made));
    Reply r;
    r.changes = true;
    r.result = describe(b, *made, true);
    if (!problems.isEmpty()) r.result["not_understood"] = problems.join(QStringLiteral("; "));
    return r;
}

// Where a line joins `t` heading for `toward`: a part's named (or likeliest) pin, or the outline
bool spotOn(const Board &b, const Element &t, const QString &pin, bool isStart, QPointF toward, QPointF *at, QString *error)
{
    if (isPartEl(&t)) {
        const QList<Parts::Pin> pins = Parts::pins(t);
        if (!pin.isEmpty()) {
            const int k = pinNamed(t, pin, error);
            if (k < 0) return false;
            *at = pins[k].at;
            return true;
        }
        if (!pins.isEmpty()) {
            // Not named: a start leaves by the output; an end takes the nearest free input
            const int out = Parts::outputPin(t);
            if (isStart && out >= 0) {
                *at = pins[out].at;
                return true;
            }
            QSet<int> used;
            for (const Element &w : b.elements()) {
                if (!isLinear(w.type)) continue;
                for (const Bind *bd : {&w.start, &w.end})
                    if (bd->id == t.id)
                        for (int k = 0; k < pins.size(); ++k)
                            if (QLineF(pins[k].at, bd->at).length() < 0.02) used.insert(k);
            }
            int best = -1;
            qreal bestD = 1e18;
            for (int k = 0; k < pins.size(); ++k) {
                if (k == out && pins.size() > 1) continue;
                const qreal d = QLineF(anchorPoint(t, pins[k].at), toward).length() + (used.contains(k) ? 1e6 : 0);
                if (d < bestD) {
                    bestD = d;
                    best = k;
                }
            }
            if (best >= 0) {
                *at = pins[best].at;
                return true;
            }
        }
    }
    QPointF spot;
    if (spotAlong(t, centre(t), toward, &spot)) *at = spot;
    else *at = spotNear(t, toward);
    return true;
}

Reply connectItems(Board &b, const QJsonObject &a, Context &ctx)
{
    const Ref from = resolve(b, a.contains("from") ? a.value("from") : a.value("source"), b.page());
    if (!from.error.isEmpty()) return fail(from.error);
    const Ref to = resolve(b, a.contains("to") ? a.value("to") : a.value("target"), b.page());
    if (!to.error.isEmpty()) return fail(to.error);
    const Element *ea = b.find(from.id), *ez = b.find(to.id);
    if (isLinear(ea->type) || isLinear(ez->type)) return fail(tr("Lines join shapes and parts, not other lines."));
    const QString fromPin = has(a, "from_pin") ? str(a, "from_pin") : from.pin;
    const QString toPin = has(a, "to_pin") ? str(a, "to_pin") : to.pin;
    QPointF atA, atZ;
    QString error;
    if (!spotOn(b, *ea, fromPin, true, centre(*ez), &atA, &error)) return fail(error);
    if (!spotOn(b, *ez, toPin, false, anchorPoint(*ea, atA), &atZ, &error)) return fail(error);
    const bool pins = isPartEl(ea) && isPartEl(ez);
    const QString arrow = str(a, "arrow").toLower();
    bool wantsArrow = !pins;
    if (a.value("arrow").isBool()) wantsArrow = a.value("arrow").toBool();
    else if (arrow == "none" || arrow == "no" || arrow == "line") wantsArrow = false;
    else if (!arrow.isEmpty()) wantsArrow = true;
    Element w = ctx.style;
    w.type = wantsArrow ? Type::Arrow : Type::Line;
    w.angle = 0;
    w.fillKind = Fill::None;
    w.ends = arrow == "both" || flag(a, "both_ends", false) ? Ends::Both : Ends::End;
    QString route = str(a, "route").toLower();
    if (route.isEmpty()) route = str(a, "style").toLower();
    w.elbow = route.isEmpty() ? (pins || isPartEl(ea) || isPartEl(ez)) : (route.startsWith("elbow") || route.contains("right") || route == "wire" || route == "orthogonal");
    w.start = Bind{from.id, atA};
    w.end = Bind{to.id, atZ};
    w.points = {anchorPoint(*ea, atA), anchorPoint(*ez, atZ)};
    if (route.startsWith("curve")) {
        w.elbow = false;
        w.bend = std::max<qreal>(30, QLineF(w.points[0], w.points[1]).length() * 0.18);
    }
    applyStyle(w, a);
    QString label = has(a, "label") ? a.value("label").toVariant().toString() : str(a, "text");
    w.text = label;
    if (!label.isEmpty()) w.fontSize = std::min<qreal>(w.fontSize, pins ? 16 : 20);
    int bus = int(num(a, "bus", 0));
    static const QRegularExpression range(QStringLiteral("\\[(\\d+)\\s*:\\s*(\\d+)\\]"));
    const QRegularExpressionMatch m = range.match(label);
    if (m.hasMatch()) bus = std::abs(m.captured(1).toInt() - m.captured(2).toInt()) + 1;
    if (bus > 1) {
        w.extra.insert(QStringLiteral("bus"), std::min(bus, 1024));
        w.width = std::max<qreal>(w.width, 3.5);
    }
    if (has(a, "jumps")) w.jumps = flag(a, "jumps", false);
    fitBoxToPoints(w);
    // (named before adding: adding may move the board's elements)
    ctx.step = tr("joined %1 to %2").arg(isPartEl(ea) ? partWord(*ea) : ea->text.left(20), isPartEl(ez) ? partWord(*ez) : ez->text.left(20));
    const int id = b.add(w);
    ctx.touched << id << from.id << to.id;
    Reply r;
    r.changes = true;
    b.refresh();
    r.result = describe(b, *b.find(id), false);
    return r;
}

Reply addMermaid(Board &b, const QJsonObject &a, Context &ctx)
{
    QString code = has(a, "code") ? a.value("code").toString() : a.value("mermaid").toString();
    if (code.isEmpty()) code = a.value("text").toString();
    code = code.trimmed();
    if (code.startsWith(QLatin1String("```"))) {
        const QStringList blocks = Mermaid::blocksInMarkdown(code);
        if (!blocks.isEmpty()) code = blocks.first();
    }
    if (code.isEmpty()) return fail(tr("Give the diagram's Mermaid text in \"code\", e.g. \"flowchart LR\\n  a[Start] --> b[End]\"."));
    Mermaid::Options o = ctx.mermaid;
    DiagramStyle st;
    st.sketchy = has(a, "sketchy") ? flag(a, "sketchy", true) : ctx.style.sketchy;
    st.rough = st.sketchy ? std::max<qreal>(ctx.style.rough, 0.5) : 0;
    st.hand = st.sketchy;
    o.hand = st.hand;
    const Mermaid::Result res = Mermaid::parse(code, o);
    QJsonArray problems;
    for (const Mermaid::Diagnostic &d : res.diagnostics)
        problems.append(QJsonObject{{"line", d.line}, {"error", d.error}, {"message", d.message}});
    if (!res.ok()) {
        Reply r;
        r.error = tr("The Mermaid text has mistakes; nothing was drawn. Fix them and try again.");
        r.result = {{"problems", problems}};
        return r;
    }
    const int id = placeDiagram(b, code, res, QPointF(), st);
    const QList<int> owned = ownedBy(b, id);
    QRectF drawn = b.contentBounds(QSet<int>(owned.begin(), owned.end()));
    if (drawn.isNull()) drawn = b.find(id)->box;
    QSet<int> own(owned.begin(), owned.end());
    own.insert(id);
    const QPointF to = placeFor(b, ctx, a, drawn.size(), own);
    shift(b, id, to - drawn.topLeft());
    b.refresh();
    ctx.touched << id << owned;
    ctx.step = tr("drew a %1").arg(Mermaid::kindName(res.kind).toLower());
    Reply r;
    r.changes = true;
    r.result = describe(b, *b.find(id), false);
    r.result["summary"] = res.summary;
    if (!problems.isEmpty()) r.result["skipped"] = problems;
    return r;
}

Reply addTemplate(Board &b, const QJsonObject &a, Context &ctx)
{
    QString want = str(a, "template");
    if (want.isEmpty()) want = str(a, "name");
    const QString w = want.toLower();
    QString id;
    int best = -1;
    for (const ChipTemplates::Info &t : ChipTemplates::list()) {
        int score = -1;
        const QString name = QCoreApplication::translate("Whiteboard", qPrintable(t.name)).toLower();
        if (t.id == w || t.id == "chip." + w) score = 100;
        else if (name == w) score = 90;
        else if (name.contains(w) || t.id.contains(w)) score = 60;
        else {
            int hits = 0;
            for (const QString &word : w.split(QLatin1Char(' '), Qt::SkipEmptyParts))
                if (word.size() > 1 && (t.keywords.toLower().contains(word) || name.contains(word))) ++hits;
            if (hits) score = 10 * hits;
        }
        if (score > best) {
            best = score;
            id = t.id;
        }
    }
    if (best < 0) {
        QStringList names;
        for (const ChipTemplates::Info &t : ChipTemplates::list()) names << t.id;
        return fail(tr("No template is “%1”. There are: %2.").arg(want, names.join(QStringLiteral(", "))));
    }
    Board made;
    Element style = ctx.style;
    if (has(a, "sketchy")) style.sketchy = style.hand = flag(a, "sketchy", style.sketchy);
    made.applyTemplate(id, style);
    QPointF c;
    const QList<int> ids = b.paste(made.toJson(), QPointF(), &c);
    const QSet<int> pasted(ids.begin(), ids.end());
    const QRectF all = b.contentBounds(pasted);
    const QPointF to = placeFor(b, ctx, a, all.size(), pasted);
    for (int nid : ids) shift(b, nid, to - all.topLeft());
    b.refresh();
    ctx.touched << ids;
    for (const ChipTemplates::Info &t : ChipTemplates::list())
        if (t.id == id) ctx.step = tr("placed %1").arg(QCoreApplication::translate("Whiteboard", qPrintable(t.name)));
    Reply r;
    r.changes = true;
    QJsonArray blocks;
    for (int nid : ids) {
        const Element *e = b.find(nid);
        if (e && !isLinear(e->type) && !e->text.isEmpty()) blocks.append(QJsonObject{{"id", nid}, {"text", e->text}});
    }
    r.result = {{"template", id}, {"items", int(ids.size())}, {"blocks", blocks},
                {"bounds", QJsonObject{{"x", std::round(to.x())}, {"y", std::round(to.y())}, {"w", std::round(all.width())}, {"h", std::round(all.height())}}}};
    return r;
}

Reply addWaveform(Board &b, const QJsonObject &a, Context &ctx)
{
    QString timing = has(a, "timing") ? (a.value("timing").isString() ? a.value("timing").toString()
                                                                       : QString::fromUtf8(QJsonDocument(a.value("timing").toObject()).toJson()))
                                      : QString();
    if (timing.isEmpty() && a.value("signal").isArray())
        timing = QString::fromUtf8(QJsonDocument(QJsonObject{{"signal", a.value("signal")}}).toJson());
    Element e;
    if (!timing.isEmpty()) {
        const QString problem = Waves::timingProblem(timing);
        if (!problem.isEmpty()) return fail(tr("The timing text can't be read: %1").arg(problem));
        e = Parts::make(QStringLiteral("timing"), QPointF(), ctx.style);
        e.text = timing;
        e.box.setSize(Waves::timingSize(timing));
        ctx.step = tr("drew a timing diagram");
    } else {
        QString kind = str(a, "wave").toLower();
        if (kind.isEmpty()) kind = str(a, "kind").toLower();
        if (kind.isEmpty()) kind = QStringLiteral("sine");
        if (!Waves::analogKinds().contains(kind))
            return fail(tr("No wave is “%1”. Waves: %2; or give \"timing\" for a digital timing diagram.").arg(kind, Waves::analogKinds().join(QStringLiteral(", "))));
        e = Parts::make(QStringLiteral("wave.") + kind, QPointF(), ctx.style);
        if (e.symbol.isEmpty()) e = Parts::make(QStringLiteral("analogWave"), QPointF(), ctx.style);
        e.extra.insert(QStringLiteral("wave"), kind);
        if (has(a, "cycles")) e.extra.insert(QStringLiteral("cycles"), std::clamp(num(a, "cycles", 2), 0.5, 40.0));
        if (has(a, "duty")) e.extra.insert(QStringLiteral("duty"), std::clamp(num(a, "duty", 30), 1.0, 99.0));
        if (has(a, "axes")) e.extra.insert(QStringLiteral("axes"), flag(a, "axes", true));
        if (has(a, "label")) e.text = str(a, "label");
        ctx.step = tr("drew a %1 wave").arg(kind);
    }
    applyStyle(e, a);
    QSizeF size = e.box.size();
    if (!std::isnan(num(a, "width"))) size.setWidth(num(a, "width"));
    if (!std::isnan(num(a, "height"))) size.setHeight(num(a, "height"));
    e.box = QRectF(placeFor(b, ctx, a, size), size);
    const int id = b.add(e);
    ctx.touched << id;
    Reply r;
    r.changes = true;
    r.result = describe(b, *b.find(id), false);
    return r;
}

Reply updateItems(Board &b, const QJsonObject &a, Context &ctx)
{
    const QList<int> ids = idsOf(a);
    if (ids.isEmpty()) return fail(tr("Say which items: \"ids\": [3, 7]."));
    QStringList problems;
    int done = 0;
    for (int id : ids) {
        const Element *was = b.find(id);
        if (!was || was->type == Type::Page) {
            problems << tr("no item %1").arg(id);
            continue;
        }
        if (was->locked && !flag(a, "unlock", false)) {
            problems << tr("%1 is locked (unlock: true to change it)").arg(id);
            continue;
        }
        if (was->type == Type::Mermaid && (has(a, "code") || has(a, "mermaid"))) {
            const QString code = has(a, "code") ? a.value("code").toString() : a.value("mermaid").toString();
            Mermaid::Options o = ctx.mermaid;
            const DiagramStyle st = styleOf(*was);
            o.hand = st.hand;
            const Mermaid::Result res = Mermaid::parse(code, o);
            if (!res.ok()) {
                QStringList lines;
                for (const Mermaid::Diagnostic &d : res.diagnostics)
                    if (d.error) lines << tr("line %1: %2").arg(d.line).arg(d.message);
                problems << tr("diagram %1's new text has mistakes (%2)").arg(id).arg(lines.join(QStringLiteral("; ")));
                continue;
            }
            redrawDiagram(b, id, code, res, st);
            ctx.touched << id << ownedBy(b, id);
            ++done;
            continue;
        }
        Element *e = b.edit(id);
        if (has(a, "text") || has(a, "label")) {
            const QString t = has(a, "text") ? a.value("text").toVariant().toString() : a.value("label").toVariant().toString();
            if (e->type == Type::Frame) e->name = t;
            else e->text = t;
            if (isPartEl(e) && e->symbol == QLatin1String("timing")) e->box.setSize(Waves::timingSize(t));
        }
        if (has(a, "name") && e->type == Type::Frame) e->name = str(a, "name");
        problems << applyStyle(*e, a);
        if (isPartEl(e) && a.value("settings").isObject()) {
            const QJsonObject s = a.value("settings").toObject();
            const QStringList keys = Parts::settingKeys(e->symbol);
            for (auto i = s.begin(); i != s.end(); ++i) {
                if (!keys.contains(i.key()) && i.key() != QLatin1String("ref")) {
                    problems << tr("%1 has no setting “%2” (it has %3)").arg(Parts::nameOf(*e), i.key(), keys.join(QStringLiteral(", ")));
                    continue;
                }
                e->extra.insert(i.key(), i.value());
            }
            if (e->symbol != QLatin1String("timing")) {
                const QPointF c = e->box.center();
                const QSizeF size = Parts::sizeFor(e->symbol, Parts::settingsOf(*e));
                if (size.isValid()) {
                    e->box.setSize(size);
                    e->box.moveCenter(c);
                }
            }
        }
        if (has(a, "ref") && isPartEl(e)) e->extra.insert(QStringLiteral("ref"), str(a, "ref"));
        if (has(a, "rotate")) e->angle = std::fmod(e->angle + num(a, "rotate", 0), 360);
        if (has(a, "angle")) e->angle = std::fmod(num(a, "angle", 0), 360);
        if (flag(a, "flip_h", false)) e->extra.insert(QStringLiteral("flipH"), !e->extra.value(QStringLiteral("flipH")).toBool());
        if (flag(a, "flip_v", false)) e->extra.insert(QStringLiteral("flipV"), !e->extra.value(QStringLiteral("flipV")).toBool());
        if (has(a, "locked")) e->locked = flag(a, "locked", e->locked);
        if (isBoxType(e->type)) {
            if (!std::isnan(num(a, "width"))) e->box.setWidth(std::max<qreal>(4, num(a, "width")));
            if (!std::isnan(num(a, "height"))) e->box.setHeight(std::max<qreal>(4, num(a, "height")));
        }
        if (isLinear(e->type)) {
            const QString arrow = str(a, "arrow").toLower();
            if (!arrow.isEmpty()) {
                e->type = arrow == "none" ? Type::Line : Type::Arrow;
                e->ends = arrow == "both" ? Ends::Both : Ends::End;
            }
            const QString route = str(a, "route").toLower();
            if (!route.isEmpty()) {
                e->elbow = route.startsWith("elbow") || route == "wire";
                e->bend = route.startsWith("curve") ? std::max<qreal>(30, QLineF(e->points.first(), e->points.last()).length() * 0.18) : 0;
            }
            if (has(a, "bus")) {
                const int bus = int(num(a, "bus", 0));
                if (bus > 1) e->extra.insert(QStringLiteral("bus"), bus);
                else e->extra.remove(QStringLiteral("bus"));
            }
        }
        const bool moveTo = !std::isnan(num(a, "x")) && !std::isnan(num(a, "y"));
        if (moveTo) shift(b, id, QPointF(num(a, "x"), num(a, "y")) - (isBoxType(b.find(id)->type) ? b.find(id)->box.topLeft() : b.find(id)->box.topLeft()));
        ctx.touched << id;
        ++done;
    }
    problems.removeAll(QString());
    Reply r;
    r.changes = done > 0;
    ctx.step = done == 1 ? tr("changed an item") : tr("changed %1 items").arg(done);
    r.result = {{"changed", done}};
    if (!problems.isEmpty()) r.result["problems"] = problems.join(QStringLiteral("; "));
    if (!done && !problems.isEmpty()) r.error = problems.join(QStringLiteral("; "));
    return r;
}

Reply moveItems(Board &b, const QJsonObject &a, Context &ctx)
{
    const QList<int> ids = idsOf(a);
    if (ids.isEmpty()) return fail(tr("Say which items: \"ids\": [3, 7]."));
    QPointF d(num(a, "dx", 0), num(a, "dy", 0));
    if (!std::isnan(num(a, "x")) || !std::isnan(num(a, "y"))) {
        QRectF all;
        for (int id : ids)
            if (const Element *e = b.find(id)) all = all.isNull() ? e->box : all.united(e->box);
        d = QPointF(std::isnan(num(a, "x")) ? 0 : num(a, "x") - all.x(), std::isnan(num(a, "y")) ? 0 : num(a, "y") - all.y());
    }
    int moved = 0;
    for (int id : ids) {
        const Element *e = b.find(id);
        if (!e || e->type == Type::Page || e->locked) continue;
        if (isLinear(e->type) && (e->start.id || e->end.id) && ids.size() > 1) continue;   // (it follows what it joins)
        shift(b, id, d);
        ctx.touched << id;
        ++moved;
    }
    b.refresh();
    ctx.step = tr("moved %n item(s)", nullptr, moved);
    Reply r;
    r.changes = moved > 0;
    r.result = {{"moved", moved}, {"dx", d.x()}, {"dy", d.y()}};
    return r;
}

Reply deleteItems(Board &b, const QJsonObject &a, Context &ctx)
{
    QList<int> ids;
    for (int id : idsOf(a)) {
        const Element *e = b.find(id);
        if (!e || e->type == Type::Page) continue;
        ids << id;
        if (e->type == Type::Mermaid) ids << ownedBy(b, id);
    }
    if (ids.isEmpty()) return fail(tr("Nothing to delete: say which, \"ids\": [3, 7]."));
    b.remove(ids);
    ctx.step = tr("deleted %n item(s)", nullptr, int(ids.size()));
    Reply r;
    r.changes = true;
    r.result = {{"deleted", int(ids.size())}};
    return r;
}

Reply arrange(Board &b, const QJsonObject &a, Context &ctx)
{
    QList<int> ids;
    for (int id : idsOf(a)) {
        const Element *e = b.find(id);
        if (e && !isLinear(e->type) && e->type != Type::Page) ids << id;
    }
    if (ids.size() < 2) return fail(tr("Give two or more shapes to arrange."));
    const QString how = str(a, "layout").isEmpty() ? QStringLiteral("row") : str(a, "layout").toLower();
    const qreal gap = num(a, "gap", 40);
    QList<QRectF> boxes;
    for (int id : ids) boxes << b.find(id)->box;
    QRectF all = boxes.first();
    for (const QRectF &r : boxes) all = all.united(r);
    if (how == "row" || how == "column" || how == "grid") {
        const int cols = how == "row" ? int(ids.size()) : how == "column" ? 1 : std::max(1, int(num(a, "columns", std::ceil(std::sqrt(ids.size())))));
        qreal x = all.x(), y = all.y(), rowH = 0;
        for (int k = 0; k < ids.size(); ++k) {
            if (k && k % cols == 0) {
                x = all.x();
                y += rowH + gap;
                rowH = 0;
            }
            shift(b, ids[k], QPointF(x, y) - b.find(ids[k])->box.topLeft());
            x += boxes[k].width() + gap;
            rowH = std::max(rowH, boxes[k].height());
        }
    } else if (how.startsWith("align")) {
        for (int k = 0; k < ids.size(); ++k) {
            const QRectF r = boxes[k];
            QPointF d;
            if (how.contains("left")) d.setX(all.left() - r.left());
            else if (how.contains("right")) d.setX(all.right() - r.right());
            else if (how.contains("top")) d.setY(all.top() - r.top());
            else if (how.contains("bottom")) d.setY(all.bottom() - r.bottom());
            else if (how.contains("middle") || how.contains("centre") || how.contains("center"))
                d = how.contains("vert") ? QPointF(0, all.center().y() - r.center().y()) : QPointF(all.center().x() - r.center().x(), 0);
            shift(b, ids[k], d);
        }
    } else {
        return fail(tr("Layouts: row, column, grid, align-left, align-right, align-top, align-bottom, align-center."));
    }
    b.refresh();
    ctx.touched << ids;
    ctx.step = tr("arranged %n item(s)", nullptr, int(ids.size()));
    Reply r;
    r.changes = true;
    r.result = {{"arranged", int(ids.size())}};
    return r;
}

Reply pages(Board &b, const QJsonObject &a, Context &ctx)
{
    const QString action = str(a, "action").isEmpty() ? QStringLiteral("list") : str(a, "action").toLower();
    const QList<int> keys = b.pageKeys();
    const int number = int(num(a, "page", 0));
    const int key = number >= 1 && number <= keys.size() ? keys[number - 1] : b.page();
    Reply r;
    if (action == "add" || action == "new") {
        const int k = b.addPage();
        if (has(a, "name")) b.renamePage(k, str(a, "name"));
        b.setPage(k);
        ctx.showPage = k;
        ctx.step = tr("added a page");
        r.changes = true;
    } else if (action == "rename") {
        b.renamePage(key, str(a, "name"));
        ctx.step = tr("renamed a page");
        r.changes = true;
    } else if (action == "show" || action == "go" || action == "open") {
        b.setPage(key);
        ctx.showPage = key;
    } else if (action == "delete" || action == "remove") {
        if (keys.size() < 2) return fail(tr("A board keeps one page at least."));
        b.removePage(key);
        ctx.step = tr("deleted a page");
        r.changes = true;
    } else if (action != "list") {
        return fail(tr("Page actions: list, add, rename, show, delete."));
    }
    QJsonArray list;
    for (const QVariant &p : b.pages()) {
        const QVariantMap m = p.toMap();
        list.append(QJsonObject{{"number", m.value("number").toInt()}, {"name", m.value("name").toString()},
                                {"items", m.value("count").toInt()}, {"shown", m.value("key").toInt() == b.page()}});
    }
    r.result = {{"pages", list}};
    return r;
}

Reply searchShapes(Board &, const QJsonObject &a, Context &)
{
    const QString q = str(a, "query").isEmpty() ? str(a, "text") : str(a, "query");
    QJsonArray found;
    for (const ChipTemplates::Info &t : ChipTemplates::list()) {
        const QString name = QCoreApplication::translate("Whiteboard", qPrintable(t.name));
        if (q.isEmpty() || name.contains(q, Qt::CaseInsensitive) || t.keywords.contains(q, Qt::CaseInsensitive) || t.id.contains(q, Qt::CaseInsensitive))
            found.append(QJsonObject{{"id", t.id}, {"name", name}, {"use", "add_template"}});
    }
    for (const Parts::Item &it : Parts::search(q, int(num(a, "limit", 25)))) {
        QJsonObject o{{"id", it.id}, {"name", QCoreApplication::translate("Whiteboard", qPrintable(it.name))}, {"category", it.category},
                      {"use", Parts::isPart(it.part) ? "add_part" : "add_shape"}};
        if (!it.settings.isEmpty()) o["settings"] = it.settings;
        found.append(o);
    }
    Reply r;
    r.result = {{"found", found}};
    return r;
}

Reply viewBoard(Board &b, const QJsonObject &a, Context &)
{
    Export::Options o;
    o.format = QStringLiteral("png");
    o.what = QStringLiteral("board");
    o.embed = false;
    const QList<int> ids = idsOf(a);
    if (!ids.isEmpty()) {
        o.what = QStringLiteral("selection");
        o.selection = ids;
    }
    const QRectF area = Export::area(b, o);
    if (area.isNull()) {
        Reply r;
        r.result = {{"empty", true}, {"note", tr("The page is empty.")}};
        return r;
    }
    const qreal most = std::clamp(num(a, "max_size", 1400), 300.0, 2400.0);
    const qreal scale = std::min<qreal>(1.5, most / std::max(area.width(), area.height()));
    Reply r;
    r.image = Export::render(b, o, scale);
    r.result = {{"x", std::round(area.x())}, {"y", std::round(area.y())}, {"w", std::round(area.width())}, {"h", std::round(area.height())},
                {"scale", scale}, {"note", tr("Board pixels = picture pixels ÷ scale, from x, y.")}};
    return r;
}

Reply undoSteps(Board &b, const QJsonObject &a, Context &ctx)
{
    const int want = std::clamp(int(num(a, "steps", 1)), 1, 50);
    int undone = 0;
    QStringList names;
    while (undone < want && b.canUndo() && b.undoName().startsWith(ctx.client + QLatin1Char(':'))) {
        const QString name = b.undoName();
        const int depth = b.undoDepth();
        b.undo();
        if (b.undoDepth() >= depth) break;
        names << name;
        ++undone;
    }
    Reply r;
    r.changes = undone > 0;
    ctx.step = tr("took back %n step(s)", nullptr, undone);
    r.result = {{"undone", undone}, {"steps", QJsonArray::fromStringList(names)}};
    if (!undone) r.error = tr("The last step on the board isn't one of yours (%1), so it was left alone.").arg(b.undoName().isEmpty() ? tr("someone's") : b.undoName());
    return r;
}

Reply showItems(Board &b, const QJsonObject &a, Context &ctx)
{
    const QList<int> ids = idsOf(a);
    for (int id : ids)
        if (b.find(id)) ctx.show << id;
    Reply r;
    r.result = {{"shown", int(ctx.show.size())}};
    if (!ctx.live) r.result["note"] = tr("Whiteboard isn't open; nothing to show.");
    return r;
}

Reply guideTool(Board &, const QJsonObject &a, Context &)
{
    Reply r;
    r.result = {{"guide", guide(str(a, "topic"))}, {"topics", QJsonArray::fromStringList(guideTopics())}};
    return r;
}

// ---- the list ----------------------------------------------------------------------------

struct Tool {
    const char *name;
    const char *title;
    const char *description;
    const char *schema;     // JSON Schema of its arguments
    bool changes;
    Reply (*run)(Board &, const QJsonObject &, Context &);
};

const QList<Tool> &all()
{
    static const QList<Tool> t = {
        {"whiteboard_guide", "Guide",
         "How to draw well on Whiteboard: read it before a big job. Topics: start, diagrams, circuits, chip, mermaid, waveforms, style.",
         R"({"type":"object","properties":{"topic":{"type":"string","enum":["start","diagrams","circuits","chip","mermaid","waveforms","style"]}}})",
         false, guideTool},
        {"get_board", "Get the board",
         "What's on the page shown: each item's id, type, words, position (x, y, w, h in board pixels, y down) and what lines join; "
         "the pages; in Whiteboard, the part in sight and what's selected. detail: \"full\" adds parts' pins and settings and colours.",
         R"({"type":"object","properties":{"page":{"type":"integer","description":"page number, 1 first"},"detail":{"type":"string","enum":["summary","full"]},"diagram_parts":{"type":"boolean","description":"list a Mermaid diagram's drawn shapes too"}}})",
         false, getBoard},
        {"find_items", "Find items", "Items on the page shown whose words, part or type match.",
         R"({"type":"object","properties":{"text":{"type":"string"},"type":{"type":"string","description":"rect, ellipse, text, sticky, arrow, line, part, mermaid, frame…"},"part":{"type":"string","description":"e.g. nand, flip-flop, register"}}})",
         false, findItems},
        {"add_shape", "Add a shape",
         "A shape with words in it: rectangle, ellipse, circle, diamond, triangle, text, title, sticky, frame, or any shape in the library "
         "(\"cylinder\", \"cloud\", \"person\", \"server\", \"database\"). x, y: top-left; or cx, cy: its middle; left out, it goes in sight where there's room.",
         R"({"type":"object","properties":{"shape":{"type":"string"},"text":{"type":"string"},"x":{"type":"number"},"y":{"type":"number"},"cx":{"type":"number"},"cy":{"type":"number"},"width":{"type":"number"},"height":{"type":"number"},"colour":{"type":"string","description":"line colour: red, blue, green… or #RRGGBB"},"fill":{"type":"string","description":"fill colour, or none"},"line":{"type":"string","enum":["solid","dashed","dotted"]},"thickness":{"type":"string","description":"thin, medium, bold or a number"},"sketchy":{"type":"boolean","description":"hand-drawn look, or clean"},"font_size":{"type":"string","description":"S, M, L, XL or a number"},"rounded":{"type":"boolean"}},"required":["shape"]})",
         true, addShape},
        {"add_part", "Add a circuit or chip part",
         "A part from the library: gates (\"nand3\", \"xor\", \"buffer tri-state\"), flip-flops (\"dff\", \"jk\"), \"mux4\", \"decoder 3:8\", \"adder 8\", \"alu\", "
         "\"register 16\", \"counter\", \"ram\", \"fifo\", resistors, transistors, op-amps, and chip blocks (\"cpu\", \"cache\", \"dma\", \"noc router\"). "
         "Numbered U1, U2… by itself. Returns its pins, to join with connect.",
         R"({"type":"object","properties":{"part":{"type":"string"},"label":{"type":"string","description":"words on it"},"settings":{"type":"object","description":"e.g. {\"inputs\":3}, {\"bits\":8}; get_board detail:full shows a part's settings"},"x":{"type":"number"},"y":{"type":"number"},"cx":{"type":"number"},"cy":{"type":"number"},"rotate":{"type":"number","description":"degrees"},"flip_h":{"type":"boolean"},"flip_v":{"type":"boolean"},"ref":{"type":"string"},"colour":{"type":"string"},"fill":{"type":"string"}},"required":["part"]})",
         true, addPart},
        {"connect", "Join two items",
         "A line or arrow from one item to another, joined so it follows when they move. from/to: an id, the words on a shape, or a part and pin \"U1.Q\". "
         "Between parts it's a right-angle wire to the pins (the likeliest pins if not named). label: words on it; a bus name like D[7:0] makes it a bus.",
         R"({"type":"object","properties":{"from":{"type":["integer","string","object"]},"to":{"type":["integer","string","object"]},"from_pin":{"type":"string"},"to_pin":{"type":"string"},"arrow":{"type":["boolean","string"],"description":"true, false, \"both\" or \"none\""},"route":{"type":"string","enum":["straight","elbow","curve"]},"label":{"type":"string"},"bus":{"type":"integer"},"dashed":{"type":"boolean"},"colour":{"type":"string"},"thickness":{"type":"string"},"jumps":{"type":"boolean","description":"hop over the lines it crosses"}},"required":["from","to"]})",
         true, connectItems},
        {"add_mermaid", "Draw Mermaid",
         "A diagram from Mermaid text (flowchart, sequence, class, state, ER, gantt, pie, mind map, timeline, journey, git, quadrant, XY, C4, block, "
         "architecture, sankey, kanban, requirement, packet, radar, treemap). It stays linked: change it with update_items code. Mistakes come back by line.",
         R"({"type":"object","properties":{"code":{"type":"string"},"x":{"type":"number"},"y":{"type":"number"},"sketchy":{"type":"boolean"}},"required":["code"]})",
         true, addMermaid},
        {"add_template", "Place a chip-architecture template",
         "A ready, editable block diagram: chip.soc, chip.multicore, chip.axi, chip.noc, chip.pipeline, chip.memory, chip.npu, chip.domains, chip.pcie, chip.ddr "
         "(or say it: \"system on chip\", \"5-stage pipeline\"). Then rename and join its blocks.",
         R"({"type":"object","properties":{"template":{"type":"string"},"x":{"type":"number"},"y":{"type":"number"},"sketchy":{"type":"boolean"}},"required":["template"]})",
         true, addTemplate},
        {"add_waveform", "Draw a waveform",
         "A digital timing diagram (timing: WaveDrom WaveJSON, or a lane a line \"clk: p.......\") or an analog wave (wave: sine, square, triangle, sawtooth, "
         "pwm, damped, am, rc, step, ramp, noise; cycles, duty %, label).",
         R"({"type":"object","properties":{"timing":{"type":["string","object"]},"wave":{"type":"string"},"cycles":{"type":"number"},"duty":{"type":"number"},"axes":{"type":"boolean"},"label":{"type":"string"},"x":{"type":"number"},"y":{"type":"number"},"width":{"type":"number"},"height":{"type":"number"}}})",
         true, addWaveform},
        {"update_items", "Change items",
         "Change one or more items: words (text), place (x, y), size, colour, fill, line, thickness, sketchy, font_size, a part's settings, rotate, flip, a line's "
         "arrow/route/bus, a Mermaid diagram's code, a timing diagram's text, locked.",
         R"({"type":"object","properties":{"ids":{"type":"array","items":{"type":"integer"}},"text":{"type":"string"},"x":{"type":"number"},"y":{"type":"number"},"width":{"type":"number"},"height":{"type":"number"},"colour":{"type":"string"},"fill":{"type":"string"},"line":{"type":"string"},"thickness":{"type":"string"},"sketchy":{"type":"boolean"},"font_size":{"type":"string"},"settings":{"type":"object"},"rotate":{"type":"number"},"flip_h":{"type":"boolean"},"flip_v":{"type":"boolean"},"arrow":{"type":"string"},"route":{"type":"string"},"bus":{"type":"integer"},"code":{"type":"string"},"locked":{"type":"boolean"}},"required":["ids"]})",
         true, updateItems},
        {"move_items", "Move items", "Move items by dx, dy, or so their top-left is at x, y. Lines joined to them follow.",
         R"({"type":"object","properties":{"ids":{"type":"array","items":{"type":"integer"}},"dx":{"type":"number"},"dy":{"type":"number"},"x":{"type":"number"},"y":{"type":"number"}},"required":["ids"]})",
         true, moveItems},
        {"arrange", "Arrange items", "Put shapes in a row, a column or a grid, or line them up (align-left, align-top, align-center…).",
         R"({"type":"object","properties":{"ids":{"type":"array","items":{"type":"integer"}},"layout":{"type":"string","enum":["row","column","grid","align-left","align-right","align-top","align-bottom","align-center","align-middle-vertical"]},"gap":{"type":"number"},"columns":{"type":"integer"}},"required":["ids"]})",
         true, arrange},
        {"delete_items", "Delete items", "Take items off the board (a Mermaid diagram with all it drew). The person can undo it.",
         R"({"type":"object","properties":{"ids":{"type":"array","items":{"type":"integer"}}},"required":["ids"]})", true, deleteItems},
        {"pages", "Pages", "List, add, rename, show or delete the board's pages. New items go on the page shown.",
         R"({"type":"object","properties":{"action":{"type":"string","enum":["list","add","rename","show","delete"]},"page":{"type":"integer"},"name":{"type":"string"}}})",
         true, pages},
        {"search_shapes", "Search the shapes library", "The library's shapes, parts and chip templates matching words, with the id to add them by.",
         R"({"type":"object","properties":{"query":{"type":"string"},"limit":{"type":"integer"}},"required":["query"]})", false, searchShapes},
        {"view_board", "Look at the board", "A picture of the page shown (or of some items) to check how it looks.",
         R"({"type":"object","properties":{"ids":{"type":"array","items":{"type":"integer"}},"max_size":{"type":"integer"}}})", false, viewBoard},
        {"show_items", "Show items", "In Whiteboard: select items and bring them into sight, for the person to look at.",
         R"({"type":"object","properties":{"ids":{"type":"array","items":{"type":"integer"}}},"required":["ids"]})", false, showItems},
        {"undo", "Undo your steps", "Take back your own last steps (never the person's).",
         R"({"type":"object","properties":{"steps":{"type":"integer"}}})", true, undoSteps},
    };
    return t;
}
}

QJsonArray tools()
{
    QJsonArray out;
    for (const Tool &t : all()) {
        QJsonObject o{{"name", t.name}, {"title", t.title}, {"description", t.description},
                      {"inputSchema", QJsonDocument::fromJson(t.schema).object()}};
        o["annotations"] = QJsonObject{{"title", t.title}, {"readOnlyHint", !t.changes}, {"destructiveHint", QLatin1String(t.name) == "delete_items"},
                                       {"idempotentHint", !t.changes}, {"openWorldHint", false}};
        out.append(o);
    }
    return out;
}

bool changesBoard(const QString &tool)
{
    for (const Tool &t : all())
        if (tool == QLatin1String(t.name)) return t.changes;
    return false;
}

bool ownStep(const QString &tool) { return changesBoard(tool) && tool != QLatin1String("undo"); }

Reply call(Board &board, const QString &tool, const QJsonObject &args, Context &ctx)
{
    for (const Tool &t : all()) {
        if (tool != QLatin1String(t.name)) continue;
        if (t.changes && board.readOnly()) return fail(tr("This board can't be changed here (it's read-only, or shared with you without edits)."));
        return t.run(board, args, ctx);
    }
    QStringList names;
    for (const Tool &t : all()) names << QString::fromLatin1(t.name);
    return fail(tr("There's no tool “%1”. Tools: %2.").arg(tool, names.join(QStringLiteral(", "))));
}

QJsonObject functionSchema()
{
    QJsonArray fns;
    for (const QJsonValue &v : tools()) {
        const QJsonObject t = v.toObject();
        fns.append(QJsonObject{{"type", "function"},
                               {"function", QJsonObject{{"name", t.value("name")}, {"description", t.value("description")},
                                                        {"parameters", t.value("inputSchema")}}}});
    }
    return {{"tools", fns}, {"instructions", instructions()}};
}
}
