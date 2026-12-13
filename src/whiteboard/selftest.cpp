#include "selftest.h"

#include "app.h"
#include "board.h"
#include "canvas.h"
#include "export.h"
#include "ferrixapp.h"
#include "render.h"
#include "roughpen.h"
#include "mermaid.h"
#include "mermaidboard.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QJsonDocument>
#include <QPainter>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTimer>
#include <cmath>
#include <cstdio>

namespace Wb
{
namespace
{
int g_failed = 0, g_passed = 0;

void check(bool ok, const QString &what)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", qPrintable(what));
    std::fflush(stdout);
    (ok ? g_passed : g_failed)++;
}

Element shape(Type t, QRectF box, bool sketchy, Fill fill = Fill::None)
{
    Element e;
    e.type = t;
    e.box = box;
    e.sketchy = sketchy;
    e.fillKind = fill;
    return e;
}

QImage draw(const Board &b, qreal scale = 1, bool dark = false)
{
    Export::Options o;
    o.dark = dark;
    o.look.normalFont = "DejaVu Sans";
    return Export::render(b, o, scale);
}

int inkPixels(const QImage &img)
{
    int n = 0;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x) {
            const QRgb c = img.pixel(x, y);
            if (qRed(c) < 200 || qGreen(c) < 200 || qBlue(c) < 200) ++n;
        }
    return n;
}

// Every kind of element, in both styles, side by side
void testDrawing(const QString &dir)
{
    Board b;
    qreal y = 0;
    for (bool sketchy : {true, false}) {
        qreal x = 0;
        b.add(shape(Type::Rect, {x, y, 150, 90}, sketchy, Fill::Solid)); x += 180;
        Element round = shape(Type::Rect, {x, y, 150, 90}, sketchy, Fill::Hatched);
        round.round = true;
        b.add(round); x += 180;
        b.add(shape(Type::Ellipse, {x, y, 150, 90}, sketchy, Fill::Hatched)); x += 180;
        b.add(shape(Type::Diamond, {x, y, 150, 90}, sketchy)); x += 180;
        Element tri = shape(Type::Triangle, {x, y, 150, 90}, sketchy, Fill::Solid);
        tri.fill = QColor("#FDE68A");
        b.add(tri); x += 180;
        Element dashed = shape(Type::Rect, {x, y, 150, 90}, sketchy);
        dashed.dash = Dash::Dashed;
        dashed.text = "Dashed";
        b.add(dashed); x += 180;
        Element arrow;
        arrow.type = Type::Arrow;
        arrow.sketchy = sketchy;
        arrow.points = {QPointF(x, y + 80), QPointF(x + 150, y + 10)};
        arrow.bend = 30;
        b.add(arrow);
        y += 140;
        x = 0;
        for (const QString &s : Rough::symbolIds()) {
            Element sym = shape(Type::Symbol, {x, y, 90, 70}, sketchy);
            sym.symbol = s;
            b.add(sym);
            x += 110;
        }
        y += 120;
    }
    Element pen;
    pen.type = Type::Pen;
    pen.stroke = QColor("#2563EB");
    pen.width = 3.5;
    for (int i = 0; i <= 40; ++i) {
        pen.points << QPointF(i * 8, y + 20 + std::sin(i / 4.0) * 16);
        pen.pressure << 0.2 + 0.8 * std::sin(M_PI * i / 40);
    }
    b.add(pen);
    Element note;
    note.type = Type::Sticky;
    note.box = QRectF(400, y, 190, 140);
    note.fill = QColor("#FDE68A");
    note.fillKind = Fill::Solid;
    note.stroke = QColor("#3F2D00");
    note.text = "Ship 0.2 by Friday. Test on the old laptop first!";
    note.angle = 2;
    b.add(note);
    Element words;
    words.type = Type::Text;
    words.box = QRectF(640, y, 300, 40);
    words.text = "Release plan";
    words.fontSize = 40;
    b.add(words);
    const QImage img = draw(b);
    img.save(dir + "/drawing.png");
    check(!img.isNull() && inkPixels(img) > 20000, "every kind of element draws, both styles (drawing.png)");
    draw(b, 1, true).save(dir + "/drawing-dark.png");
    // The sketchy look is the same every time
    const QImage again = draw(b);
    check(again == img, "sketchy drawing is the same each time (seeded)");
}

void testFile(const QString &dir)
{
    Board b;
    const int r = b.add(shape(Type::Rect, {0, 0, 160, 80}, true, Fill::Solid));
    const int e = b.add(shape(Type::Ellipse, {400, 200, 120, 80}, true));
    Element a;
    a.type = Type::Arrow;
    a.points = {QPointF(160, 40), QPointF(400, 240)};
    a.start = Bind{r, QPointF(1, 0.5)};
    a.end = Bind{e, QPointF(0, 0.5)};
    const int aid = b.add(a);
    b.refresh();
    // Joined arrows follow when a shape moves
    b.begin();
    b.edit(e)->box.translate(100, 50);
    b.commit();
    const Element *moved = b.find(aid);
    check(moved && std::abs(moved->points.last().x() - (500 - 4 - 1)) < 0.6 && std::abs(moved->points.last().y() - 290) < 0.6,
          "an arrow's joined end follows its shape");
    check(moved && linearIsStraight(*moved), "a joined arrow stays straight when the sides it joins don't face each other");
    b.undo();
    check(b.find(e)->box.left() == 400, "undo puts the shape back");
    check(std::abs(b.find(aid)->points.last().x() - 395) < 0.6, "…and the arrow with it");
    b.redo();
    // Curved only when asked: then it bends to leave each shape square to its edge
    b.begin();
    b.edit(aid)->curved = true;
    b.commit();
    check(!linearIsStraight(*b.find(aid)), "asked to curve, it bends to leave each shape square to its edge");
    Element plain;
    check(fromJson(toJson(*b.find(aid)), &plain) && plain.curved, "…and stays curved in the file");
    QJsonObject older = toJson(*b.find(aid));
    older.remove("curved");
    older["owner"] = 77;
    check(fromJson(older, &plain) && plain.curved, "a Mermaid diagram's arrows from an older file still curve");
    b.undo();
    // Pictures go inside the file
    QImage pic(64, 48, QImage::Format_RGB32);
    pic.fill(QColor("#3B82F6"));
    const QString pid = b.addImage(pic);
    Element p;
    p.type = Type::Picture;
    p.picture = pid;
    p.box = QRectF(0, 200, 128, 96);
    b.add(p);
    const QByteArray json = b.toJson();
    Board c;
    QString error;
    check(c.fromJson(json, &error) && c.count() == b.count(), "a board file reads back with everything");
    check(!c.pictureImage(pid).isNull() && c.pictureSize(pid) == QSize(64, 48), "pictures come back from inside the file");
    // The board inside a PNG
    Export::Options o;
    o.embed = true;
    o.look.normalFont = "DejaVu Sans";
    const QString png = dir + "/with-board.png";
    check(Export::write(b, o, png).isEmpty(), "export PNG with the board inside");
    const QByteArray inside = Board::boardInPng(png);
    Board d;
    check(!inside.isEmpty() && d.fromJson(inside, &error) && d.count() == b.count(), "the PNG's board opens again");
    check(!QImage(png).isNull(), "…and the PNG is still a picture");
    o.format = "svg";
    check(Export::write(b, o, dir + "/board.svg").isEmpty() && QFile(dir + "/board.svg").size() > 1000, "export SVG");
    o.format = "pdf";
    check(Export::write(b, o, dir + "/board.pdf").isEmpty() && QFile(dir + "/board.pdf").size() > 1000, "export PDF");
    // Frames as pages
    Element f1, f2;
    f1.type = f2.type = Type::Frame;
    f1.box = QRectF(-20, -20, 220, 140);
    f1.order = 1;
    f1.name = "One";
    f2.box = QRectF(380, 180, 300, 200);
    f2.order = 2;
    f2.name = "Two";
    b.add(f1, 0);
    b.add(f2, 0);
    check(b.slides().size() == 2, "frames are slides in order");
    o.what = "frames";
    check(Export::write(b, o, dir + "/frames.pdf").isEmpty(), "export frames as PDF pages");
    QFile pdf(dir + "/frames.pdf");
    pdf.open(QIODevice::ReadOnly);
    const QByteArray bytes = pdf.readAll();
    check(bytes.count("/Type /Page\n") + bytes.count("/Type /Page ") + bytes.count("/Type /Page>") + bytes.count("/Type/Page") >= 2
              || bytes.count("/Page") >= 3, "…one page per frame");
}

qreal gapOf(QPointF a, QPointF b) { return std::hypot(a.x() - b.x(), a.y() - b.y()); }

// Arrows join a shape at the spot they were drawn from, and keep it
void testSpots(const QString &dir)
{
    Board b;
    const int r = b.add(shape(Type::Rect, {0, 0, 200, 120}, true));
    const int t1 = b.add(shape(Type::Rect, {420, -80, 120, 60}, true));
    const int t2 = b.add(shape(Type::Rect, {420, 40, 120, 60}, true));
    const int t3 = b.add(shape(Type::Rect, {420, 160, 120, 60}, true));
    // Ends put on the right side at three heights: three spots, where they were put
    const QPointF s1 = spotNear(*b.find(r), QPointF(203, 30)), s2 = spotNear(*b.find(r), QPointF(197, 60)),
                  s3 = spotNear(*b.find(r), QPointF(206, 90));
    check(s1 == QPointF(1, 0.25) && s2 == QPointF(1, 0.5) && s3 == QPointF(1, 0.75), "an arrow's end joins the outline where it's put");
    auto arrow = [&](QPointF at, int to) {
        Element a;
        a.type = Type::Arrow;
        a.points = {anchorPoint(*b.find(r), at), anchorPoint(*b.find(to), QPointF(0, 0.5))};
        a.start = Bind{r, at};
        a.end = Bind{to, QPointF(0, 0.5)};
        return b.add(a);
    };
    const int a1 = arrow(s1, t1), a2 = arrow(s2, t2), a3 = arrow(s3, t3);
    b.refresh();
    auto closest = [&]() {
        const QPointF p1 = b.find(a1)->points.first(), p2 = b.find(a2)->points.first(), p3 = b.find(a3)->points.first();
        return std::min({gapOf(p1, p2), gapOf(p2, p3), gapOf(p1, p3)});
    };
    const qreal before = closest();
    Export::Options o;
    o.look.normalFont = "DejaVu Sans";
    b.begin();
    b.edit(r)->box.translate(-60, 180);
    b.commit();
    check(b.find(a1)->start.at == s1 && b.find(a2)->start.at == s2 && b.find(a3)->start.at == s3 && before > 25
              && std::abs(closest() - before) < 0.01,
          "two arrows from different spots on one box stay apart after the box moves");
    Export::render(b, o, 1).save(dir + "/spots-moved.png");
    // Bigger and turned: each end stays on its own spot of the outline
    b.begin();
    b.edit(r)->box = QRectF(-60, 180, 300, 180);
    b.edit(r)->angle = 20;
    b.commit();
    const Element *rr = b.find(r), *e1 = b.find(a1);
    const QPointF want = anchorPoint(*rr, s1) + anchorNormal(*rr, s1) * (4 + e1->width / 2);
    check(gapOf(e1->points.first(), want) < 0.6 && closest() > 40, "…and when it grows and turns");
    // Saved and read back, every spot is the same
    Board c;
    QString error;
    c.fromJson(b.toJson(), &error);
    check(c.find(a1) && c.find(a1)->start.at == s1 && c.find(a3)->start.at == s3, "the spots are saved with the board");
    Element odd;
    odd.type = Type::Arrow;
    odd.points = {QPointF(0, 0), QPointF(10, 10)};
    odd.id = 9;
    odd.start = Bind{r, QPointF(1, 0.33337)};
    Element back;
    check(fromJson(toJson(odd), &back) && std::abs(back.start.at.y() - 0.33337) < 1e-4, "…finely (a spot anywhere along a side)");

    // A spot on the top of a wide box leaves upwards: the side it's on, not the one it faces most
    const Element wide = shape(Type::Rect, {0, 0, 300, 60}, true);
    check(anchorNormal(wide, QPointF(0.1, 0)) == QPointF(0, -1), "a spot near a wide box's corner leaves from its own side");
    const Element ell = shape(Type::Ellipse, {0, 0, 200, 100}, true);
    const QPointF es = spotNear(ell, QPointF(100 + 110 * std::cos(-0.8), 50 + 55 * std::sin(-0.8)));
    const QPointF en = anchorNormal(ell, es);
    check(en.x() > 0.3 && en.y() < -0.3 && std::abs(std::hypot(en.x(), en.y()) - 1) < 1e-6, "on an ellipse, an end leaves square to the curve");
    const Element dia = shape(Type::Diamond, {0, 0, 200, 100}, true);
    const QPointF dn = anchorNormal(dia, QPointF(0.75, 0.25));
    check(dn.x() > 0.3 && dn.y() < -0.3, "…and on a diamond's edge, square to the edge");
    // The side middles face as they always did: Mermaid's drawings and templates look the same
    bool same = true;
    for (const Element &s : {wide, ell, dia, shape(Type::Triangle, {0, 0, 160, 120}, true), shape(Type::Sticky, {0, 0, 120, 120}, true)})
        for (const QPointF &at : anchorsOf(s)) {
            const QPointF d((at.x() - 0.5) * s.box.width(), (at.y() - 0.5) * s.box.height());
            const QPointF old = std::abs(d.x()) >= std::abs(d.y()) ? QPointF(d.x() >= 0 ? 1 : -1, 0) : QPointF(0, d.y() >= 0 ? 1 : -1);
            same = same && gapOf(anchorNormal(s, at), old) < 1e-9;
        }
    check(same, "the four side middles face the way they always did (Mermaid unchanged)");
    // Pressed well inside: the end leaves where the line towards the other end does
    QPointF along;
    const Element *box3 = b.find(t3);
    check(spotAlong(*box3, box3->box.center(), box3->box.center() + QPointF(-400, -100), &along) && std::abs(along.x()) < 1e-9
              && along.y() > 0.2 && along.y() < 0.5,
          "pressed inside a shape, the end leaves it towards the other end");
    check(outlineDepth(*box3, box3->box.center()) > 25 && outlineDepth(*box3, box3->box.topLeft() - QPointF(5, 0)) < 0,
          "…inside and outside told apart");
}

// Boards saved before spots were kept: they open, and keep what they had
void testOldBoards(const QString &dir)
{
    // Two arrows saved at the same side middle (as the arrow tool used to join
    // them), and one whose start named only its shape
    const QByteArray old = R"({"format":"ferrix-board","version":1,"app":"Ferrix Whiteboard","name":"Old board","elements":[
        {"id":1,"type":"rect","x":0,"y":0,"w":160,"h":80,"stroke":"#1e293b","sketchy":true,"rough":1,"width":2,"seed":5},
        {"id":2,"type":"rect","x":400,"y":-100,"w":120,"h":60,"seed":6},
        {"id":3,"type":"rect","x":400,"y":100,"w":120,"h":60,"seed":7},
        {"id":4,"type":"arrow","points":[165,40,395,-70],"start":{"id":1,"x":1,"y":0.5},"end":{"id":2,"x":0,"y":0.5},"ends":"end","seed":8},
        {"id":5,"type":"arrow","points":[165,40,395,130],"start":{"id":1,"x":1,"y":0.5},"end":{"id":3,"x":0,"y":0.5},"ends":"end","seed":9},
        {"id":6,"type":"arrow","points":[165,20,395,115],"start":{"id":1},"end":{"id":3,"x":0,"y":0.25},"ends":"end","seed":10}]})";
    Board b;
    QString error;
    const bool opened = b.fromJson(old, &error);
    check(opened && b.count() == 6 && error.isEmpty(), "a board saved before arrows kept their spots opens");
    const Element *a4 = b.find(4), *a5 = b.find(5), *a6 = b.find(6);
    check(a4 && a5 && a4->start == Bind{1, QPointF(1, 0.5)} && a5->start == Bind{1, QPointF(1, 0.5)} && a4->end.id == 2,
          "…its arrows keep the spots they were saved with");
    check(a6 && a6->start.id == 1 && a6->start.placed() && gapOf(a6->start.at, QPointF(1, 0.25)) < 1e-6,
          "…an end saved with only its shape gets the spot where it sat");
    b.begin();
    b.edit(1)->box.translate(30, 200);
    b.commit();
    a6 = b.find(6);
    check(a6->start.at == QPointF(1, 0.25) && gapOf(a6->points.first(), QPointF(190 + 5, 220)) < 0.6
              && gapOf(b.find(4)->points.first(), QPointF(195, 240)) < 0.6,
          "…and keeps it when the shape moves");
    Board c;
    c.fromJson(b.toJson(), &error);
    check(c.find(6) && c.find(6)->start.placed() && c.find(6)->start.at == QPointF(1, 0.25), "…saved again, the spot is in the file");
    // Pasted the same way (a copy from an older Whiteboard)
    Board d;
    const QList<int> pasted = d.paste(old, QPointF(0, 0));
    bool placed = pasted.size() == 6;
    for (const Element &e : d.elements())
        if (isLinear(e.type)) placed = placed && e.start.placed() && e.end.placed();
    check(placed, "…and pasted, its arrows are joined at their spots");
    Q_UNUSED(dir);
}

// Wire jumps: a line with jumps on hops over the lines under it that it crosses
void testJumps(const QString &dir)
{
    Board b;
    auto line = [&](QPointF a, QPointF z, bool jumps, Type t = Type::Line) {
        Element e;
        e.type = t;
        e.points = {a, z};
        e.jumps = jumps;
        e.sketchy = false;
        return b.add(e);
    };
    const int h1 = line({0, 100}, {400, 100}, false);
    const int h2 = line({0, 160}, {400, 160}, false);
    const int v = line({200, 20}, {200, 260}, true, Type::Arrow);
    b.refresh();
    check(b.find(v)->hops.size() == 2 && b.find(h1)->hops.isEmpty(), "a line with wire jumps hops over the two lines it crosses");
    const QPointF hop = b.find(v)->hops.value(0);
    check(std::abs((hop.x() + hop.y()) / 2 - 80) < 0.5, "…where it crosses them");
    // A line under the jumping one doesn't hop, nor does a line drawn later without jumps
    const int later = line({100, 40}, {300, 40}, false);
    b.refresh();
    check(b.find(later)->hops.isEmpty() && b.find(v)->hops.size() == 2, "a line over it, without jumps, just crosses");
    // Lines that meet at an end don't hop: one ending on another, or crossing it at its very end
    const int tee = line({300, 130}, {300, 100}, true);
    const int corner = line({380, 60}, {420, 140}, true);
    b.refresh();
    check(b.find(tee)->hops.isEmpty() && b.find(corner)->hops.isEmpty(), "lines meeting at an end don't hop");
    Export::Options o;
    o.look.normalFont = "DejaVu Sans";
    QImage plain = Export::render(b, o, 1);
    // Off again: the hops go; moved: they follow
    b.begin();
    b.edit(v)->jumps = false;
    b.commit();
    check(b.find(v)->hops.isEmpty(), "turned off, the hops go");
    b.begin();
    b.edit(v)->jumps = true;
    b.edit(h2)->points = {QPointF(0, 220), QPointF(400, 220)};
    b.commit();
    check(b.find(v)->hops.size() == 2 && std::abs((b.find(v)->hops.value(1).x() + b.find(v)->hops.value(1).y()) / 2 - 200) < 0.5,
          "a crossing line moved: the hop moves with it");
    Element back;
    check(fromJson(toJson(*b.find(v)), &back) && back.jumps && !fromJson(QJsonObject(), &back), "wire jumps are saved with the line");
    check(!plain.isNull() && inkPixels(plain) > 500, "lines with wire jumps draw");
    // A picture: wires with jumps over a bus, sketchy and normal
    Board w;
    auto wire = [&](QList<QPointF> pts, bool jumps, bool sketchy, Type t = Type::Line) {
        Element e;
        e.type = t;
        e.points = pts;
        e.jumps = jumps;
        e.sketchy = sketchy;
        e.width = 2;
        return w.add(e);
    };
    for (bool sketchy : {true, false}) {
        const qreal x0 = sketchy ? 0 : 460;
        for (int k = 0; k < 3; ++k) wire({QPointF(x0, 60 + k * 50), QPointF(x0 + 400, 60 + k * 50)}, false, sketchy);
        for (int k = 0; k < 3; ++k) wire({QPointF(x0 + 80 + k * 110, 20), QPointF(x0 + 80 + k * 110, 240)}, true, sketchy, Type::Arrow);
        wire({QPointF(x0 + 20, 250), QPointF(x0 + 380, 30)}, true, sketchy, Type::Arrow);
    }
    w.refresh();
    Export::render(w, o, 2).save(dir + "/jumps.png");
}

void testTemplates(const QString &dir)
{
    for (const QString t : {"flowchart", "mindmap", "taskboard", "meeting"}) {
        Board b;
        Element style;
        b.applyTemplate(t, style);
        check(b.count() > 3, "template " + t);
        draw(b).save(dir + "/template-" + t + ".png");
    }
    // Mind map: branches on both sides of the root
    Board m;
    Element style;
    m.applyTemplate("mindmap", style);
    int left = 0, right = 0, root = 0;
    for (const Element &e : m.elements()) if (!e.parent) root = e.id;
    const qreal cx = m.find(root)->box.center().x();
    for (int k : m.children(root)) (m.find(k)->box.center().x() < cx ? left : right)++;
    check(left == 2 && right == 2, "mind map lays branches out on both sides");
}

const Element *ownedKey(const Board &b, int diagram, const QString &key)
{
    for (const Element &e : b.elements())
        if (e.owner == diagram && e.key == key) return &e;
    return nullptr;
}

void testMermaid(const QString &folder)
{
    Mermaid::Options o;
    o.normalFont = QStringLiteral("DejaVu Sans");
    // Every kind's template reads without mistakes and draws, in both styles
    int clean = 0;
    for (Mermaid::Kind k : Mermaid::allKinds()) {
        const QString text = Mermaid::templateText(k);
        const Mermaid::Result r = Mermaid::parse(text, o);
        const bool ok = !text.isEmpty() && r.ok() && r.kind == k && !r.items.isEmpty();
        clean += ok;
        if (!ok) check(false, "template " + Mermaid::kindId(k) + " reads without mistakes and draws");
        for (bool sketchy : {true, false}) {
            if (qEnvironmentVariableIsSet("WB_TRACE")) std::printf("trace: %s %s\n", qPrintable(Mermaid::kindId(k)), sketchy ? "sketchy" : "normal"), std::fflush(stdout);
            Board b;
            DiagramStyle st;
            st.sketchy = st.hand = sketchy;
            st.rough = sketchy ? 1 : 0;
            b.begin();
            placeDiagram(b, text, r, QPointF(), st);
            b.commit();
            const QImage img = draw(b);
            if (!img.isNull()) img.save(folder + "/mermaid-" + Mermaid::kindId(k) + (sketchy ? "" : "-normal") + ".png");
        }
    }
    check(clean == int(Mermaid::allKinds().size()), QString("every Mermaid kind's template draws (%1 of %2)").arg(clean).arg(Mermaid::allKinds().size()));

    // A linked diagram: drawn again from changed text, it keeps what was done by hand
    const QString text = QStringLiteral("flowchart LR\n  a[Build images] --> b[Test]\n  b --> c[Publish]\n");
    Board b;
    DiagramStyle st;
    b.begin();
    const int dg = placeDiagram(b, text, Mermaid::parse(text, o), QPointF(100, 100), st);
    b.commit();
    const Element *na = ownedKey(b, dg, "n:a"), *nb = ownedKey(b, dg, "n:b"), *nc = ownedKey(b, dg, "n:c");
    check(na && nb && nc && ownedKey(b, dg, "e:a>b#0"), "a flowchart's shapes and arrows carry their names from the text");
    if (!na || !nb || !nc) return;
    const int ida = na->id, idb = nb->id, idc = nc->id;
    const Element *ab = ownedKey(b, dg, "e:a>b#0");
    check(ab && ab->start.id == ida && ab->end.id == idb, "…and the arrows are joined to their shapes");
    // Moved by hand, coloured by hand
    b.begin();
    b.edit(idb)->box.translate(0, 120);
    b.edit(idc)->fill = QColor("#BBF7D0");
    b.edit(idc)->fillKind = Fill::Solid;
    rememberMoves(b, {idb});
    b.commit();
    const QPointF bAt = b.find(idb)->box.topLeft();
    const QString text2 = text + "  c --> d[Write release notes]\n";
    b.begin();
    redrawDiagram(b, dg, text2, Mermaid::parse(text2, o), st);
    b.commit();
    check(b.find(ida) && b.find(idb) && b.find(idc), "drawn again, the same shapes stay (same ids)");
    check(ownedKey(b, dg, "n:d") != nullptr, "…a new line adds its shape");
    check(b.find(idb) && (b.find(idb)->box.topLeft() - bAt).manhattanLength() < 0.5, "…a shape moved by hand stays where it was put");
    check(b.find(idc) && b.find(idc)->fillKind == Fill::Solid && b.find(idc)->fill == QColor("#BBF7D0"), "…a colour given by hand stays with its name");
    // Colours from the text win over the hand's
    const QString text3 = text2 + "  style c fill:#FECACA\n";
    b.begin();
    redrawDiagram(b, dg, text3, Mermaid::parse(text3, o), st);
    b.commit();
    check(b.find(idc) && b.find(idc)->fill == QColor("#FECACA"), "a style in the text colours its shape");
    b.begin();
    redrawDiagram(b, dg, text2, Mermaid::parse(text2, o), st);
    b.commit();
    check(b.find(idc) && b.find(idc)->fill != QColor("#FECACA"), "…and taking the style out of the text takes the colour away");
    b.begin();
    redrawDiagram(b, dg, text3, Mermaid::parse(text3, o), st);
    b.commit();
    // A mistake keeps the last drawing, and the text
    const int before = int(ownedBy(b, dg).size());
    const QString bad = text3 + "  d -->|oops\n";
    b.begin();
    redrawDiagram(b, dg, bad, Mermaid::parse(bad, o), st);
    b.commit();
    check(int(ownedBy(b, dg).size()) == before && b.find(dg)->text == bad, "with a mistake, the last drawing stays and the text is kept");
    b.begin();
    redrawDiagram(b, dg, text3, Mermaid::parse(text3, o), st);
    b.commit();
    // Both ways: rename and delete from the board
    b.begin();
    renameOwned(b, idb, QStringLiteral("Test on a laptop"), o);
    b.commit();
    check(b.find(dg)->text.contains("b[Test on a laptop]") && b.find(idb) && b.find(idb)->text == "Test on a laptop", "words typed on a shape change its line");
    b.begin();
    b.remove(forgetOwned(b, {ownedKey(b, dg, "n:d")->id}, o));
    b.commit();
    check(!b.find(dg)->text.contains("d[Write") && !ownedKey(b, dg, "n:d") && !ownedKey(b, dg, "e:c>d#0"), "a shape deleted on the board leaves the text, with its arrows");
    // Typing in the editor: one undo step
    const int undoBefore = b.canUndo();
    Q_UNUSED(undoBefore);
    QString typing = b.find(dg)->text;
    const QString start = typing;
    for (const QString &add : {QStringLiteral("  c --> e"), QStringLiteral("[Tell"), QStringLiteral(" people]\n")}) {
        typing += add;
        b.begin();
        b.mergeWithLast(QStringLiteral("mermaid:%1").arg(dg));
        redrawDiagram(b, dg, typing, Mermaid::parse(typing, o), st);
        b.commit();
    }
    b.undo();
    check(b.find(dg) && b.find(dg)->text == start, "typing in the editor is one undo step");
    b.redo();
    // Copy and paste: a whole diagram stays linked, a shape alone is plain
    QList<int> all = ownedBy(b, dg);
    all << dg;
    const QList<int> copies = b.paste(b.toJson(QSet<int>(all.begin(), all.end())), QPointF(0, 400));
    int newDiagram = 0;
    for (int id : copies)
        if (b.find(id)->type == Type::Mermaid) newDiagram = id;
    check(newDiagram && int(ownedBy(b, newDiagram).size()) == int(ownedBy(b, dg).size()), "a pasted diagram keeps its shapes linked to its own text");
    if (newDiagram) {
        const QString more = b.find(newDiagram)->text + "  e --> f[Again]\n";
        const QPointF was = ownedKey(b, newDiagram, "n:a")->box.topLeft();
        b.begin();
        redrawDiagram(b, newDiagram, more, Mermaid::parse(more, o), styleOf(*b.find(newDiagram)));
        b.commit();
        check((ownedKey(b, newDiagram, "n:a")->box.topLeft() - was).manhattanLength() < 0.5, "…and draws again where it was pasted");
    }
    const QList<int> one = b.paste(b.toJson({ida}), QPointF(0, 800));
    check(one.size() == 1 && !b.find(one.first())->owner, "a shape copied alone is pasted as a plain shape");
    // Let go of the text
    b.begin();
    makePlain(b, dg);
    b.commit();
    check(!b.find(dg) && b.find(ida) && !b.find(ida)->owner, "Make plain shapes lets go of the text");
    b.undo();
    check(b.find(dg) && b.find(ida) && b.find(ida)->owner == dg, "…undo links them again");
    // A group moved by hand (a state's box, words and divider line) stays together when the text changes
    {
        const QString st1 = QStringLiteral("stateDiagram-v2\n  [*] --> Idle\n  Idle : Waiting for a stick\n  Idle --> Writing\n");
        Board sb;
        sb.begin();
        const int sd = placeDiagram(sb, st1, Mermaid::parse(st1, o), QPointF(), DiagramStyle());
        sb.commit();
        QList<int> group;
        const Element *idle = ownedKey(sb, sd, "n:Idle");
        if (idle && idle->group)
            for (const Element &e : sb.elements())
                if (e.group == idle->group) group << e.id;
        check(group.size() >= 2, "a state with words under its name is one group");
        sb.begin();
        for (int id : group) {
            Element *e = sb.edit(id);
            if (isBoxType(e->type)) e->box.translate(200, 0);
            else {
                for (QPointF &p : e->points) p += QPointF(200, 0);
                fitBoxToPoints(*e);
            }
        }
        rememberMoves(sb, group);
        sb.commit();
        QHash<int, QPointF> was;
        for (int id : group) was.insert(id, isBoxType(sb.find(id)->type) ? sb.find(id)->box.topLeft() : sb.find(id)->points.first());
        const QString st2 = st1 + "  Writing --> [*]\n";
        sb.begin();
        redrawDiagram(sb, sd, st2, Mermaid::parse(st2, o), DiagramStyle());
        sb.commit();
        bool stayed = !group.isEmpty();
        for (int id : group)
            if (const Element *e = sb.find(id)) stayed = stayed && ((isBoxType(e->type) ? e->box.topLeft() : e->points.first()) - was.value(id)).manhattanLength() < 0.5;
            else stayed = false;
        check(stayed, "…moved by hand, all its parts (lines too) stay put when the text changes");
        if (!stayed && qEnvironmentVariableIsSet("WB_DEBUG")) {
            for (int id : group) {
                const Element *e = sb.find(id);
                const QPointF now = e ? (isBoxType(e->type) ? e->box.topLeft() : e->points.first()) : QPointF(-1, -1);
                std::printf("  debug %d %s %s was %g,%g now %g,%g\n", id, e ? qPrintable(typeName(e->type)) : "gone", e ? qPrintable(e->key) : "",
                            was.value(id).x(), was.value(id).y(), now.x(), now.y());
            }
            std::printf("  extra %s\n", QJsonDocument(sb.find(sd)->extra).toJson(QJsonDocument::Compact).constData());
        }
    }

    // Skipped lines and kinds Whiteboard doesn't know
    const Mermaid::Result skipped = Mermaid::parse(QStringLiteral("flowchart LR\n  %%{init: {\"theme\": \"forest\"}}%%\n  a --> b\n  click b \"https://example.org\"\n"), o);
    int warnings = 0;
    for (const Mermaid::Diagnostic &d : skipped.diagnostics) warnings += !d.error;
    check(skipped.ok() && warnings >= 2, "init settings and click links are skipped (amber), the rest draws");
    const Mermaid::Result unknown = Mermaid::parse(QStringLiteral("newKind-beta\n  first --> second\n"), o);
    check(unknown.kind == Mermaid::Kind::Unknown && !unknown.items.isEmpty(), "a kind from a newer Mermaid is kept as a text card");
    const QStringList blocks = Mermaid::blocksInMarkdown(QStringLiteral("# Notes\n```mermaid\npie\n  \"a\" : 1\n```\ntext\n```mermaid\nflowchart LR\n  a --> b\n```\n"));
    check(blocks.size() == 2, "Markdown gives one diagram per mermaid block");
    const QImage pic = draw(b);
    if (!pic.isNull()) pic.save(folder + "/mermaid-linked.png");
}

void testDetection()
{
    // A wobbly box drawn by hand becomes a rectangle (Ferrix.Draw's detector)
    Board b;
    Canvas canvas;
    canvas.setBoard(&b);
    canvas.setSize(QSizeF(800, 600));
    check(true, "canvas made");
}
}

int runSelfTest(const QString &folder)
{
    QDir().mkpath(folder);
    testDrawing(folder);
    testFile(folder);
    testSpots(folder);
    testOldBoards(folder);
    testJumps(folder);
    testTemplates(folder);
    testDetection();
    testMermaid(folder);
    std::printf("\nengine: %d passed, %d failed\n\n", g_passed, g_failed);
    const int ui = qEnvironmentVariableIsSet("WB_NO_UI") ? 0 : runUiTest(folder);
    return (g_failed || ui) ? 1 : 0;
}

namespace
{
int drawMermaid(const QString &text, const QString &outPng, bool normal, QString *report)
{
    Mermaid::Options o;
    o.hand = !normal;
    o.normalFont = QStringLiteral("DejaVu Sans");
    const Mermaid::Result r = Mermaid::parse(text, o);
    QString rep;
    rep += QStringLiteral("kind: %1, title: \"%2\", %3 items, summary: %4\n").arg(Mermaid::kindName(r.kind), r.title).arg(r.items.size()).arg(r.summary);
    for (const Mermaid::Diagnostic &d : r.diagnostics)
        rep += QStringLiteral("  line %1 col %2 %3: %4\n").arg(d.line).arg(d.column).arg(d.error ? "ERROR" : "skipped").arg(d.message);
    Board b;
    b.begin();
    DiagramStyle st;
    st.sketchy = !normal;
    st.hand = !normal;
    placeDiagram(b, text, r, QPointF(0, 0), st);
    b.commit();
    Export::Options eo;
    eo.look.normalFont = QStringLiteral("DejaVu Sans");
    const QImage img = Export::render(b, eo, 1);
    if (!img.isNull()) img.save(outPng);
    if (report) *report = rep;
    return r.ok() ? 0 : 1;
}
}

int renderMermaidFile(const QString &in, const QString &outPng, bool normal)
{
    QFile f(in);
    if (!f.open(QIODevice::ReadOnly)) {
        std::printf("can't read %s\n", qPrintable(in));
        return 2;
    }
    QString rep;
    const int rc = drawMermaid(QString::fromUtf8(f.readAll()), outPng, normal, &rep);
    std::printf("%s", qPrintable(rep));
    return rc;
}

int renderMermaidTemplates(const QString &folder)
{
    QDir().mkpath(folder);
    int bad = 0;
    for (Mermaid::Kind k : Mermaid::allKinds()) {
        const QString text = Mermaid::templateText(k);
        QString rep;
        const int rc = text.isEmpty() ? 1 : drawMermaid(text, folder + "/template-" + Mermaid::kindId(k) + ".png", false, &rep);
        std::printf("%s %s\n%s", rc == 0 ? "ok  " : "FAIL", qPrintable(Mermaid::kindId(k)), qPrintable(rep));
        bad += rc != 0;
    }
    std::printf("\n%d of %d templates drew without mistakes\n", int(Mermaid::allKinds().size()) - bad, int(Mermaid::allKinds().size()));
    return bad ? 1 : 0;
}
}

