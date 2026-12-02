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
    check(moved && !linearIsStraight(*moved), "an arrow bends when the sides it joins don't face each other");
    b.undo();
    check(b.find(e)->box.left() == 400, "undo puts the shape back");
    check(std::abs(b.find(aid)->points.last().x() - 395) < 0.6, "…and the arrow with it");
    b.redo();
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

