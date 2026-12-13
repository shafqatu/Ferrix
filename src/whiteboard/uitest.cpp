// The real Whiteboard window, driven by synthetic pointer, tablet and keys
// (part of --selftest). Pictures of each step go to the test folder.
#include "app.h"
#include "board.h"
#include "canvas.h"
#include "export.h"
#include "ferrixapp.h"
#include "mermaidboard.h"
#include "mermaidedit.h"

#include <QClipboard>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QPointer>
#include <QPointingDevice>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTimer>
#include <cmath>
#include <cstdio>
#include <functional>
#include <qpa/qwindowsysteminterface.h>

namespace Wb
{
namespace
{
using Sync = QWindowSystemInterface::SynchronousDelivery;
int g_failed = 0, g_passed = 0;
QString g_dir;

void check(bool ok, const QString &what)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", qPrintable(what));
    std::fflush(stdout);
    (ok ? g_passed : g_failed)++;
}

void wait(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

struct Driver {
    QQuickWindow *win = nullptr;
    Canvas *canvas = nullptr;
    QPointF origin;      // the canvas's top-left in the window

    QPointF at(QPointF p) const { return origin + p; }
    void mouse(QPointF p, Qt::MouseButtons state, Qt::MouseButton button, QEvent::Type type, Qt::KeyboardModifiers mods = {})
    {
        const QPointF w = at(p);
        QWindowSystemInterface::handleMouseEvent<Sync>(win, w, win->mapToGlobal(w), state, button, type, mods);
    }
    void move(QPointF p, Qt::KeyboardModifiers mods = {}) { mouse(p, Qt::NoButton, Qt::NoButton, QEvent::MouseMove, mods); }
    void click(QPointF p, Qt::KeyboardModifiers mods = {})
    {
        move(p, mods);
        mouse(p, Qt::LeftButton, Qt::LeftButton, QEvent::MouseButtonPress, mods);
        mouse(p, Qt::NoButton, Qt::LeftButton, QEvent::MouseButtonRelease, mods);
        wait(20);
    }
    void doubleClick(QPointF p)
    {
        click(p);
        mouse(p, Qt::LeftButton, Qt::LeftButton, QEvent::MouseButtonPress);
        mouse(p, Qt::LeftButton, Qt::LeftButton, QEvent::MouseButtonDblClick);
        mouse(p, Qt::NoButton, Qt::LeftButton, QEvent::MouseButtonRelease);
        wait(30);
    }
    void path(const QList<QPointF> &pts, Qt::KeyboardModifiers mods = {})
    {
        move(pts.first(), mods);
        mouse(pts.first(), Qt::LeftButton, Qt::LeftButton, QEvent::MouseButtonPress, mods);
        for (const QPointF &p : pts) mouse(p, Qt::LeftButton, Qt::NoButton, QEvent::MouseMove, mods);
        mouse(pts.last(), Qt::NoButton, Qt::LeftButton, QEvent::MouseButtonRelease, mods);
        wait(30);
    }
    void drag(QPointF a, QPointF b, Qt::KeyboardModifiers mods = {}, int steps = 12)
    {
        QList<QPointF> pts;
        for (int i = 0; i <= steps; ++i) pts << a + (b - a) * (qreal(i) / steps);
        path(pts, mods);
    }
    void key(const QString &combo, const QString &text = QString())
    {
        const QKeyCombination k = QKeySequence(combo)[0];
        QWindowSystemInterface::handleKeyEvent<Sync>(win, QEvent::KeyPress, int(k.key()), k.keyboardModifiers(), text);
        QWindowSystemInterface::handleKeyEvent<Sync>(win, QEvent::KeyRelease, int(k.key()), k.keyboardModifiers(), text);
        wait(20);
    }
    void type(const QString &text)
    {
        for (const QChar ch : text) {
            QWindowSystemInterface::handleKeyEvent<Sync>(win, QEvent::KeyPress, 0, Qt::NoModifier, QString(ch));
            QWindowSystemInterface::handleKeyEvent<Sync>(win, QEvent::KeyRelease, 0, Qt::NoModifier, QString(ch));
        }
        wait(20);
    }
    void tablet(const QList<QPointF> &pts, const QList<qreal> &pressure)
    {
        const QPointingDevice *pen = nullptr;
        for (const QInputDevice *d : QInputDevice::devices())
            if (d->type() == QInputDevice::DeviceType::Stylus) pen = static_cast<const QPointingDevice *>(d);
        if (!pen) {
            auto *dev = new QPointingDevice("Test pen", 9001, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                                            QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 3);
            QWindowSystemInterface::registerInputDevice(dev);
            pen = dev;
        }
        for (int i = 0; i < pts.size(); ++i) {
            const QPointF w = at(pts[i]);
            const Qt::MouseButtons buttons = i == pts.size() - 1 ? Qt::NoButton : Qt::LeftButton;
            QWindowSystemInterface::handleTabletEvent(win, pen, w, win->mapToGlobal(w), buttons, pressure[i], 0, 0, 0, 0, 0);
            QWindowSystemInterface::flushWindowSystemEvents();
        }
        wait(30);
    }
    void shot(const QString &name)
    {
        wait(60);
        win->grabWindow().save(g_dir + "/ui-" + name + ".png");
    }
};

QList<QPointF> wobblyLoop(QPointF c, qreal rx, qreal ry, bool box)
{
    QList<QPointF> pts;
    for (int i = 0; i <= 160; ++i) {
        const qreal a = -M_PI / 2 + 2 * M_PI * 1.03 * i / 160;
        qreal x = std::cos(a), y = std::sin(a);
        if (box) {   // a square-ish loop: push towards the corners
            const qreal m = std::max(std::abs(x), std::abs(y));
            x /= m;
            y /= m;
        }
        pts << c + QPointF(x * rx + std::sin(i * 0.7) * 2.5, y * ry + std::cos(i * 0.9) * 2.5);
    }
    return pts;
}

const Element *lastOf(const Board *b, Type t)
{
    const Element *found = nullptr;
    for (const Element &e : b->elements())
        if (e.type == t) found = &e;
    return found;
}

int countOf(const Board *b, Type t)
{
    int n = 0;
    for (const Element &e : b->elements()) n += e.type == t;
    return n;
}

void setLook(const QString &theme, bool dark)
{
    const QString path = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/ferrix/shell.json";
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    f.open(QIODevice::WriteOnly | QIODevice::Truncate);
    f.write(QJsonDocument(QJsonObject{{"theme", theme}, {"dark", dark}, {"night", dark}}).toJson());
    f.close();
}
const Element *byKey(const Board *b, int diagram, const QString &key)
{
    for (const Element &e : b->elements())
        if (e.owner == diagram && e.key == key) return &e;
    return nullptr;
}

QString textOf(const Board *b, int diagram)
{
    const Element *d = b->find(diagram);
    return d ? d->text : QString();
}

// ---- Mermaid: the menu, the editor, the block, both-way edits, templates, paste ------------------
void mermaidUi(Driver &d, QObject *root, WhiteboardApp *app, Board *b)
{
    app->newBoard(QString());
    wait(200);
    auto *ed = root->findChild<MermaidEditor *>("mermaidEditor");
    auto *menu = root->findChild<QQuickItem *>("mermaidMenu");
    auto *panel = root->findChild<QQuickItem *>("mermaidPanel");
    auto *bar = root->findChild<QQuickItem *>("diagramBar");
    auto *sheet = root->findChild<QQuickItem *>("mermaidSheet");
    auto *chip = root->findChild<QQuickItem *>("pastedChip");
    check(ed && menu && panel && bar && sheet && chip, "the Mermaid pieces are in the window");
    if (!ed || !menu || !panel || !bar || !sheet || !chip) return;

    d.click(QPointF(600, 380));
    d.key("M");
    check(menu->isVisible(), "M opens the Mermaid menu");
    d.shot("mm-01-menu");
    d.key("M");
    wait(400);
    const int dg = ed->diagramId();
    check(dg && !menu->isVisible(), "…M again starts a new diagram, its text in the editor");
    check(panel->isVisible() && panel->width() > 400, "the editor docks beside the board");
    const int shapes = int(ownedBy(*b, dg).size());
    check(shapes == 5, QString("the starter flowchart is drawn: 3 shapes, 2 arrows (got %1)").arg(shapes));

    // Typing draws
    d.key("Ctrl+End");
    d.key("Return");
    d.type("  done --> review[Review it]");
    wait(600);
    check(int(ownedBy(*b, dg).size()) == shapes + 2, "typing a line draws its shape and arrow");
    check(textOf(b, dg).contains("review[Review it]"), "…and the board keeps the text");
    check(byKey(b, dg, "n:review") && byKey(b, dg, "n:review")->text == "Review it", "…with its words");
    d.shot("mm-02-typed");

    // A mistake: marked, and the last good drawing stays
    d.key("Return");
    d.type("  review -->|yes");
    wait(600);
    check(ed->errorCount() >= 1 && ed->firstErrorLine() == 6, QString("a label that never ends is a mistake on line 6 (%1 on %2)").arg(ed->errorCount()).arg(ed->firstErrorLine()));
    check(int(ownedBy(*b, dg).size()) == shapes + 2, "…and the board keeps the last drawing that worked");
    d.shot("mm-03-mistake");
    for (int i = 0; i < 17; ++i) d.key("Backspace");
    wait(600);
    check(ed->errorCount() == 0, "…put right, the mark goes");
    const QString typed = textOf(b, dg);

    // Typing was one undo step
    d.key("Escape");
    d.canvas->undo();
    check(!b->find(dg) || !textOf(b, dg).contains("review"), "one undo takes back the typing (not one key at a time)");
    d.canvas->redo();
    check(textOf(b, dg) == typed, "…redo brings it back");

    // On the board: the whole diagram, then one of its shapes
    const Element *step = byKey(b, dg, "n:step");
    check(step != nullptr, "the shapes carry their names from the text");
    if (!step) return;
    const int stepId = step->id;
    QRectF r = d.canvas->itemRectOf(stepId);
    d.canvas->clearSelection();
    d.click(QPointF(r.center().x(), r.center().y()));
    check(d.canvas->diagramWhole(), "a click on a diagram takes all of it");
    wait(120);
    check(bar->isVisible(), "…and shows its toolbar");
    d.shot("mm-04-block");
    wait(600);   // not a double-click
    d.click(r.center());
    wait(600);
    check(!d.canvas->diagramWhole() && d.canvas->selectionCount() == 1 && d.canvas->selectedIds().value(0) == stepId,
          "a second click takes just that shape");
    if (qEnvironmentVariableIsSet("WB_DEBUG"))
        std::printf("debug: before drag sel %d editing %d tool %s r %g,%g\n", int(d.canvas->selectionCount()), d.canvas->editingId(), qPrintable(d.canvas->tool()), r.center().x(), r.center().y());
    d.drag(r.center(), r.center() + QPointF(170, 0));
    if (qEnvironmentVariableIsSet("WB_DEBUG")) d.shot("mm-debug-drag");
    const QPointF moved = b->find(stepId)->box.topLeft();
    check(b->find(dg)->extra.value("pins").toObject().contains("n:step"), "a shape moved by hand is remembered");
    if (qEnvironmentVariableIsSet("WB_DEBUG")) {
        std::printf("debug: step at %g,%g; extra %s\n", moved.x(), moved.y(), QJsonDocument(b->find(dg)->extra).toJson(QJsonDocument::Compact).constData());
        for (int o : ownedBy(*b, dg)) if (const Element *e = b->find(o)) std::printf("  %d %s %s group %d\n", o, qPrintable(typeName(e->type)), qPrintable(e->key), e->group);
    }
    ed->typed(textOf(b, dg) + "\n  start --> done");
    ed->flush();
    wait(100);
    check(b->find(stepId) && (b->find(stepId)->box.topLeft() - moved).manhattanLength() < 1, "…and stays put when the text changes");

    // Both ways: words typed on a shape, a shape deleted
    d.canvas->selectIds({stepId});
    d.canvas->editText(stepId);
    d.canvas->finishEdit("Build it");
    check(textOf(b, dg).contains("step[Build it]"), "words typed on a shape rename it in the text");
    check(ed->text().contains("step[Build it]"), "…and the editor shows it");
    const Element *review = byKey(b, dg, "n:review");
    if (review) {
        d.canvas->selectIds({review->id});
        d.canvas->deleteSelected();
        check(!textOf(b, dg).contains("review"), "deleting a shape takes its lines out of the text");
        d.canvas->undo();
        check(textOf(b, dg).contains("review"), "…undone, they're back");
    }

    // Style, and the editor below
    d.canvas->setDiagramStyle(dg, false);
    check(byKey(b, dg, "n:start") && !byKey(b, dg, "n:start")->sketchy, "Normal draws it in the normal style");
    d.canvas->selectDiagram(dg);
    d.shot("mm-05-normal");
    d.canvas->setDiagramStyle(dg, true);
    app->set("mermaidPlace", "below");
    wait(300);
    check(panel->width() > panel->height(), "the editor can sit below the board");
    d.shot("mm-06-below");
    app->set("mermaidPlace", "side");

    // Copy as Mermaid, make plain shapes, undo links them again
    d.canvas->copyDiagramText(dg);
    check(QGuiApplication::clipboard()->text() == textOf(b, dg), "Copy as Mermaid puts the text on the clipboard");
    d.canvas->makeDiagramPlain(dg);
    check(!b->find(dg) && b->find(stepId) && !b->find(stepId)->owner, "Make plain shapes lets go of the text");
    d.canvas->undo();
    check(b->find(dg) && b->find(stepId) && b->find(stepId)->owner == dg, "…one undo links them again");

    // Templates: the gallery, a preview, added
    QMetaObject::invokeMethod(root, "mermaidChosen", Q_ARG(QVariant, QVariant(QStringLiteral("template"))));
    wait(500);
    check(sheet->isVisible(), "From a template… opens the gallery");
    d.shot("mm-07-gallery");
    sheet->setProperty("chosen", "sequence");
    QMetaObject::invokeMethod(sheet, "preview");
    wait(400);
    d.shot("mm-08-preview");
    const int before = countOf(b, Type::Mermaid);
    QMetaObject::invokeMethod(sheet, "add");
    wait(500);
    check(countOf(b, Type::Mermaid) == before + 1 && ed->diagramId() && ed->diagramId() != dg, "Add to board draws it and opens its text");
    d.shot("mm-09-added");

    // Ctrl+V of Mermaid text: a diagram, or words instead
    ed->close();
    wait(200);
    QGuiApplication::clipboard()->setText(QStringLiteral("pie title Where the image goes\n  \"Desktop\" : 40\n  \"Apps\" : 35\n  \"Kernel\" : 25\n"));
    d.canvas->clearSelection();
    d.click(QPointF(200, 500));
    d.key("Ctrl+V");
    wait(200);
    check(countOf(b, Type::Mermaid) == before + 2, "pasting Mermaid text makes a diagram");
    check(chip->isVisible(), "…with Paste as text instead");
    d.shot("mm-10-pasted");
    d.canvas->pasteAsTextInstead();
    const Element *words = lastOf(b, Type::Text);
    check(countOf(b, Type::Mermaid) == before + 1 && words && words->text.startsWith("pie title"), "Paste as text instead gives the words");

    // A kind Whiteboard doesn't know: kept as a card
    const int card = d.canvas->addDiagram("newKind-beta\n  first --> second\n");
    check(card && byKey(b, card, "card") != nullptr, "a kind from a newer Mermaid is kept as a text card");

    // The editor in other looks
    ed->open(dg);
    d.canvas->selectDiagram(dg);
    for (const auto &[theme, dark] : {std::pair<QString, bool>{"Frosted", true}, {"Mono", false}, {"Unix Classic", false}}) {
        setLook(theme, dark);
        wait(700);
        d.shot("mm-theme-" + QString(theme).replace(' ', '-').toLower() + (dark ? "-dark" : ""));
    }
    setLook("Frosted", false);
    wait(400);
    ed->close();
}
}

// ---- arrows keep the spots they're drawn from ---------------------------------------------
// One box, three arrows drawn with the arrow tool from three spots on its right
// side to three other boxes; then the box is moved. Pictures of the board go to
// arrows-drawn.png and arrows-moved.png.
void arrowsUi(Driver &d, WhiteboardApp *app, Board *b)
{
    app->newBoard(QString());
    d.win->requestActivate();
    wait(200);
    d.click(QPointF(900, 60));
    // The default style (earlier steps changed it), in the normal style both before and after
    d.canvas->setDefaults(QVariantMap{{"style", "normal"}});
    auto box = [&](QRectF r, const QString &words) {
        d.key("R");
        d.drag(r.topLeft(), r.bottomRight());
        const Element *e = lastOf(b, Type::Rect);
        if (!e) return 0;
        const int id = e->id;
        b->begin();
        b->edit(id)->text = words;
        b->commit();
        return id;
    };
    const int hub = box(QRectF(160, 180, 170, 150), QStringLiteral("Router"));
    const int t1 = box(QRectF(560, 110, 140, 60), QStringLiteral("Laptop"));
    const int t2 = box(QRectF(560, 250, 140, 60), QStringLiteral("Phone"));
    const int t3 = box(QRectF(560, 390, 140, 60), QStringLiteral("Printer"));
    if (!hub || !t1 || !t2 || !t3) {
        check(false, "four boxes for the arrows");
        return;
    }
    // Pointing with the arrow tool: the spot it would join, and well inside, the whole outline
    d.key("A");
    d.move(QPointF(329, 228));
    d.shot("arrows-hover-edge");
    d.move(QPointF(245, 255));
    d.shot("arrows-hover-inside");
    QList<int> arrows;
    const QList<std::pair<qreal, int>> drawn = {{210, t1}, {255, t2}, {300, t3}};
    for (const auto &[y, to] : drawn) {
        d.key("A");
        const QRectF tr = d.canvas->itemRectOf(to);
        d.drag(QPointF(328, y), QPointF(tr.left() + 10, tr.center().y()));
        const Element *a = lastOf(b, Type::Arrow);
        if (a && !arrows.contains(a->id)) arrows << a->id;
    }
    bool joined = arrows.size() == 3;
    for (int id : arrows) joined = joined && b->find(id)->start.id == hub && b->find(id)->end.id != 0;
    check(joined, "three arrows drawn from one box to three others join both ends");
    auto apart = [&]() {
        qreal closest = 1e9;
        for (int i = 0; i < arrows.size(); ++i)
            for (int j = i + 1; j < arrows.size(); ++j)
                closest = std::min(closest, std::hypot(b->find(arrows[i])->points.first().x() - b->find(arrows[j])->points.first().x(),
                                                       b->find(arrows[i])->points.first().y() - b->find(arrows[j])->points.first().y()));
        return closest;
    };
    check(joined && apart() > 25, QStringLiteral("…each from the spot it was drawn from, apart (closest %1 px)").arg(apart(), 0, 'f', 1));
    Export::Options o;
    o.look.normalFont = QStringLiteral("DejaVu Sans");
    o.scale = 1;
    Export::render(*b, o, 1).save(g_dir + "/arrows-drawn.png");
    QList<QPointF> spots;
    for (int id : arrows) spots << b->find(id)->start.at;
    // Move the box down and to the left: the arrows go with it, each from its own spot
    d.key("V");
    const QRectF hr = d.canvas->itemRectOf(hub);
    d.drag(hr.center(), hr.center() + QPointF(-40, 170));
    const Element *h = b->find(hub);
    bool kept = joined && h && h->box.top() > 0;
    for (int i = 0; kept && i < arrows.size(); ++i) {
        const Element *a = b->find(arrows[i]);
        const QPointF n = anchorNormal(*h, a->start.at);
        const QPointF want = anchorPoint(*h, a->start.at) + n * (4 + a->width / 2);
        kept = a->start.id == hub && a->start.at == spots[i] && std::hypot(a->points.first().x() - want.x(), a->points.first().y() - want.y()) < 0.6;
    }
    check(kept, "the box moved, each arrow keeps its own spot on it");
    check(joined && apart() > 25, QStringLiteral("…and they stay apart (closest %1 px)").arg(apart(), 0, 'f', 1));
    Export::render(*b, o, 1).save(g_dir + "/arrows-moved.png");
    d.shot("arrows-moved");
    // Drawn from the very spot another arrow starts at, the two share it
    if (joined) {
        const QPointF from = d.canvas->toItem(b->find(arrows[0])->points.first().x(), b->find(arrows[0])->points.first().y());
        d.key("A");
        const QRectF tr = d.canvas->itemRectOf(t2);
        d.drag(from, QPointF(tr.left() + 10, tr.center().y() + 12));
        const Element *a = lastOf(b, Type::Arrow);
        check(a && a->id != arrows[0] && a->start.id == hub && a->start.at == b->find(arrows[0])->start.at,
              "an arrow drawn from the spot another starts at shares it");
        // Wire jumps from the Style card: it hops over the arrow it crosses
        if (a) {
            const int fourth = a->id;
            d.canvas->selectIds({fourth});
            d.canvas->setStyle("jumps", "on");
            check(b->find(fourth)->jumps && b->find(fourth)->hops.size() == 1, "Wire jumps: the arrow hops over the one it crosses");
            d.shot("arrows-wire-jumps");
            Export::render(*b, o, 1).save(g_dir + "/arrows-jumps.png");
        }
    }
    d.key("V");
}

int runUiTest(const QString &folder)
{
    g_dir = folder;
    setLook("Frosted", false);
    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    WhiteboardApp *app = WhiteboardApp::instance();
    app->start(QString(), {}, true);
    engine.loadFromModule("Ferrix.Whiteboard", "Main");
    if (engine.rootObjects().isEmpty()) {
        check(false, "the window loads");
        return 1;
    }
    QObject *root = engine.rootObjects().first();
    auto *win = qobject_cast<QQuickWindow *>(root);
    Driver d;
    d.win = win;
    d.canvas = root->findChild<Canvas *>();
    win->requestActivate();
    wait(600);
    check(win && d.canvas, "the window and its board are there");
    if (!d.canvas) return 1;
    d.origin = d.canvas->mapToScene(QPointF(0, 0));
    Board *b = app->board();
    d.shot("01-empty");
    if (qEnvironmentVariable("WB_UI_ONLY") == QLatin1String("mermaid")) {
        mermaidUi(d, root, app, b);
        std::printf("\nwindow: %d passed, %d failed\n", g_passed, g_failed);
        return g_failed ? 1 : 0;
    }
    if (qEnvironmentVariable("WB_UI_ONLY") == QLatin1String("arrows")) {
        arrowsUi(d, app, b);
        std::printf("\nwindow: %d passed, %d failed\n", g_passed, g_failed);
        return g_failed ? 1 : 0;
    }

    // ---- a rectangle, drawn with the tool --------------------------------------------------
    d.click(QPointF(500, 40));   // focus the board
    d.key("R");
    check(d.canvas->tool() == "rect", "R picks the rectangle");
    d.drag(QPointF(120, 140), QPointF(290, 205));
    const Element *rect = lastOf(b, Type::Rect);
    check(rect && std::abs(rect->box.width() - 170 / d.canvas->zoom()) < 2, "a rectangle is drawn by dragging");
    check(d.canvas->tool() == "select" && d.canvas->selectionCount() == 1, "…then it's selected, back on Select");
    const int rectId = rect ? rect->id : 0;
    d.canvas->setStyle("fillKind", "solid");
    check(b->find(rectId) && b->find(rectId)->fillKind == Fill::Solid, "Fill: Solid on the selection");
    d.canvas->setStyle("fill", "#BFDBFE");
    d.shot("02-rect-style");

    // ---- shape detection: a wobbly loop becomes an ellipse; Ctrl+Z brings the drawing back ----
    d.key("P");
    d.path(wobblyLoop(QPointF(520, 180), 70, 45, false));
    const Element *ell = lastOf(b, Type::Ellipse);
    check(ell != nullptr, "a loop drawn with the pen becomes an ellipse");
    d.shot("03-detected");
    d.key("Ctrl+Z");
    check(!lastOf(b, Type::Ellipse) && lastOf(b, Type::Pen), "Ctrl+Z gives back the drawing as it was drawn");
    d.key("Ctrl+Shift+Z");
    check(lastOf(b, Type::Ellipse) && !lastOf(b, Type::Pen), "…and redo tidies it again");
    // A wobbly box becomes a rectangle; with Shift, a square
    d.path(wobblyLoop(QPointF(820, 380), 60, 60, true), Qt::ShiftModifier);
    const Element *sq = lastOf(b, Type::Rect);
    const Element *top = b->elements().isEmpty() ? nullptr : &b->elements().last();
    check(sq && sq->id != rectId && std::abs(sq->box.width() - sq->box.height()) < 1,
          "a box drawn with Shift becomes a perfect square (got " + (top ? typeName(top->type) : QString()) + ")");
    d.canvas->setDetectShapes(false);
    d.path(wobblyLoop(QPointF(880, 160), 40, 30, false));
    check(lastOf(b, Type::Pen) != nullptr, "with detection off, the drawing stays as drawn");
    d.canvas->setDetectShapes(true);

    // ---- tablet pressure ---------------------------------------------------------------------
    {
        QList<QPointF> pts;
        QList<qreal> pr;
        for (int i = 0; i <= 30; ++i) {
            pts << QPointF(100 + i * 10, 420 + std::sin(i / 5.0) * 12);
            pr << 0.15 + 0.85 * std::sin(M_PI * i / 30);
        }
        const int before = countOf(b, Type::Pen);
        d.canvas->setDetectShapes(false);
        d.tablet(pts, pr);
        d.canvas->setDetectShapes(true);
        const Element *stroke = lastOf(b, Type::Pen);
        check(countOf(b, Type::Pen) == before + 1 && stroke && stroke->pressure.size() == stroke->points.size(),
              "a tablet pen's stroke keeps its pressure");
        bool varies = false;
        if (stroke)
            for (qreal p : stroke->pressure) varies = varies || std::abs(p - stroke->pressure.first()) > 0.3;
        check(varies, "…and the pressure changes along it");
    }

    // ---- an arrow joining the rectangle to the ellipse --------------------------------------
    ell = lastOf(b, Type::Ellipse);
    const int ellId = ell ? ell->id : 0;
    d.key("Escape");
    d.key("A");
    const QPointF from = d.canvas->toItem(b->find(rectId)->box.right() - 3, b->find(rectId)->box.center().y());
    const QPointF to = d.canvas->toItem(ell->box.left() + 6, ell->box.center().y());
    d.drag(from, to);
    const Element *arrow = lastOf(b, Type::Arrow);
    check(arrow && arrow->start.id == rectId && arrow->end.id == ellId, "an arrow drawn between shapes joins both");
    d.shot("04-arrow");
    // Move the ellipse: the arrow follows
    const QPointF ellAt = d.canvas->toItem(ell->box.center().x(), ell->box.center().y());
    d.drag(ellAt, ellAt + QPointF(60, 120));
    const Element *ell2 = b->find(ellId);
    arrow = lastOf(b, Type::Arrow);
    check(ell2 && arrow && std::abs(arrow->points.last().x() - (ell2->box.left() - 5)) < 1.5, "the arrow follows the shape it joins");
    check(arrow && linearIsStraight(*arrow), "…in a straight line, as drawn");
    if (arrow) {
        const int arrowId = arrow->id;
        d.canvas->selectIds({arrowId});
        d.canvas->setStyle("path", "curved");
        check(!linearIsStraight(*b->find(arrowId)), "Path: Curved bends it to leave each shape square to its edge");
        d.shot("05-arrow-follows");
        d.canvas->setStyle("path", "straight");
        check(linearIsStraight(*b->find(arrowId)), "…Straight puts it back");
        d.canvas->clearSelection();
    }

    // ---- words, sticky notes -----------------------------------------------------------------------
    d.key("T");
    d.click(QPointF(130, 60));
    check(d.canvas->editingId() > 0, "the Text tool starts typing where it's clicked");
    d.type("Release plan");
    d.key("Escape");
    const Element *words = lastOf(b, Type::Text);
    check(words && words->text == "Release plan" && d.canvas->editingId() == 0, "typed words land on the board");
    d.key("N");
    d.click(QPointF(1000, 120));
    d.type("Ship it by Friday");
    d.key("Escape");
    const int noteId = lastOf(b, Type::Sticky) ? lastOf(b, Type::Sticky)->id : 0;
    check(noteId && b->find(noteId)->text == "Ship it by Friday", "a sticky note with words");
    // Double-click a shape: its label
    d.doubleClick(d.canvas->toItem(b->find(rectId)->box.center().x(), b->find(rectId)->box.center().y()));
    d.type("Build images");
    d.key("Escape");
    check(b->find(rectId) && b->find(rectId)->text == "Build images", "double-click a shape to write in it");
    d.shot("06-words");

    // ---- mind map: Tab adds a branch, Enter one beside it -------------------------------------
    d.click(d.canvas->toItem(b->find(ellId)->box.center().x(), b->find(ellId)->box.center().y()));
    d.key("Tab");
    check(d.canvas->editingId() > 0, "Tab adds a branch and starts typing in it");
    d.type("Apps");
    d.key("Escape");
    const QList<int> kids = b->children(ellId);
    check(kids.size() == 1 && b->find(kids.first())->text == "Apps", "the branch hangs off its idea");
    d.key("Return");
    d.type("Security");
    d.key("Escape");
    check(b->children(ellId).size() == 2, "Enter adds one beside it");
    d.key("Tab");
    d.type("Firewall");
    d.key("Escape");
    d.shot("07-mindmap");

    // ---- copy, paste, group, lock, eraser ---------------------------------------------------------
    const int before = b->count();
    d.canvas->selectIds({rectId});
    d.key("Ctrl+C");
    d.move(QPointF(400, 520));
    d.key("Ctrl+V");
    check(b->count() == before + 1, "copy and paste");
    d.key("Ctrl+D");
    check(b->count() == before + 2, "duplicate");
    d.key("Ctrl+A");
    d.key("Ctrl+G");
    check(d.canvas->selectionGrouped(), "Ctrl+G groups");
    d.key("Ctrl+Shift+G");
    check(!d.canvas->selectionGrouped(), "Ctrl+Shift+G ungroups");
    d.canvas->selectIds({noteId});
    d.key("Ctrl+Shift+L");
    check(b->find(noteId)->locked, "Lock");
    d.key("Delete");
    check(b->find(noteId) != nullptr, "a locked note can't be deleted");
    d.key("Ctrl+Shift+L");
    d.key("Escape");
    const QPointF noteAt = d.canvas->toItem(b->find(noteId)->box.center().x(), b->find(noteId)->box.center().y());
    d.key("E");
    d.drag(noteAt - QPointF(120, 0), noteAt + QPointF(120, 0));
    check(!b->find(noteId), "the eraser takes away what it touches");
    d.key("Ctrl+Z");
    check(b->find(noteId) != nullptr, "…and undo brings it back");

    // ---- a frame, and the frames list -------------------------------------------------------------
    d.key("F");
    check(d.canvas->tool() == "frame", "F picks the frame tool");
    d.drag(QPointF(300, 100), QPointF(1000, 500));
    check(b->slides().size() == 1, "the Frame tool draws a frame");
    d.shot("08-frame");
    QMetaObject::invokeMethod(root, "run", Q_ARG(QVariant, QVariant(QStringLiteral("frames"))));
    wait(100);
    d.shot("09-frames-panel");
    QMetaObject::invokeMethod(root, "run", Q_ARG(QVariant, QVariant(QStringLiteral("frames"))));

    // ---- pictures: added, cropped ------------------------------------------------------------------------
    QImage pic(320, 200, QImage::Format_RGB32);
    pic.fill(QColor("#93B4E8"));
    for (int y = 30; y < 170; ++y)
        for (int x = 30; x < 260; ++x) pic.setPixel(x, y, 0xFFFFFFFF);
    d.canvas->addPictureImage(pic, 900, 560);
    const int picId = lastOf(b, Type::Picture) ? lastOf(b, Type::Picture)->id : 0;
    check(picId && d.canvas->selectionType() == "picture", "a picture is added and selected");
    d.shot("10-picture");
    d.canvas->startCrop();
    const QRectF pr = d.canvas->itemRectOf(picId);
    d.drag(pr.bottomRight() + QPointF(6, 6), pr.bottomRight() - QPointF(60, 40));
    d.key("Return");
    const Element *p1 = lastOf(b, Type::Picture);
    check(p1 && !p1->crop.isEmpty() && p1->crop.width() < 320, "cropping keeps part of the picture");

    // ---- library shapes ---------------------------------------------------------------------------------
    d.canvas->setTool("library");
    wait(80);
    d.shot("11-library");
    d.canvas->addSymbol("server", 1100, 400);
    check(lastOf(b, Type::Symbol) && lastOf(b, Type::Symbol)->symbol == "server", "a library shape lands on the board");

    // ---- zoom -----------------------------------------------------------------------------------------
    const qreal z0 = d.canvas->zoom();
    QWindowSystemInterface::handleWheelEvent(win, d.at(QPointF(400, 300)), win->mapToGlobal(d.at(QPointF(400, 300))),
                                             QPoint(), QPoint(0, 240), Qt::ControlModifier);
    QWindowSystemInterface::flushWindowSystemEvents();
    wait(30);
    check(d.canvas->zoom() > z0, "Ctrl+wheel zooms in");
    d.canvas->showEverything();
    d.shot("12-everything");

    // ---- the sheets ---------------------------------------------------------------------------------
    QMetaObject::invokeMethod(root, "run", Q_ARG(QVariant, QVariant(QStringLiteral("export"))));
    wait(500);
    d.shot("13-export");
    d.key("Escape");
    QMetaObject::invokeMethod(root, "run", Q_ARG(QVariant, QVariant(QStringLiteral("new"))));
    wait(300);
    d.shot("14-new-board");
    d.key("Escape");

    // ---- present ---------------------------------------------------------------------------------------
    QMetaObject::invokeMethod(root, "present");
    wait(400);
    QPointer<QQuickWindow> pres;   // ending the show deletes its window
    for (QWindow *w : QGuiApplication::topLevelWindows())
        if (w != win && w->isVisible()) pres = qobject_cast<QQuickWindow *>(w);
    check(pres != nullptr, "Present opens full screen");
    if (pres) {
        const QPointF mid(pres->width() / 2.0, pres->height() / 2.0);
        for (int i = 0; i < 8; ++i) {
            const QPointF p = mid + QPointF(i * 20, std::sin(i) * 20);
            QWindowSystemInterface::handleMouseEvent<Sync>(pres, p, pres->mapToGlobal(p), Qt::NoButton, Qt::NoButton, QEvent::MouseMove);
        }
        wait(60);
        pres->grabWindow().save(g_dir + "/ui-15-present.png");
        QWindowSystemInterface::handleKeyEvent<Sync>(pres, QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        wait(200);
        check(!pres || !pres->isVisible(), "Esc ends presenting");
    }

    // ---- the board saved itself -------------------------------------------------------------------
    wait(1500);
    check(!b->path().isEmpty() && QFile::exists(b->path()), "the board saved itself to Documents › Boards");
    check(b->path().startsWith(Board::boardsFolder()), "…in the Boards folder");

    // ---- more tools on a fresh board --------------------------------------------------------------
    app->newBoard(QString());
    win->requestActivate();
    wait(200);
    d.click(QPointF(700, 600));
    d.key("D");
    d.drag(QPointF(100, 100), QPointF(250, 200));
    check(lastOf(b, Type::Diamond) != nullptr, "the Diamond tool");
    d.canvas->setTool("triangle");
    d.drag(QPointF(300, 100), QPointF(420, 210));
    check(lastOf(b, Type::Triangle) != nullptr, "the Triangle tool");
    d.key("O");
    d.drag(QPointF(460, 100), QPointF(600, 200));
    check(lastOf(b, Type::Ellipse) != nullptr, "the Ellipse tool");
    d.key("L");
    d.drag(QPointF(100, 260), QPointF(400, 300), Qt::ShiftModifier);
    const Element *ln = lastOf(b, Type::Line);
    const qreal lineAngle = ln ? std::atan2(ln->points.last().y() - ln->points.first().y(), ln->points.last().x() - ln->points.first().x()) * 180 / M_PI : 1;
    check(ln && std::abs(lineAngle - std::round(lineAngle / 15) * 15) < 0.5,
          QStringLiteral("Shift keeps a line to 15° steps (%1°)").arg(lineAngle, 0, 'f', 1));
    d.canvas->setTool("highlighter");
    d.drag(QPointF(100, 340), QPointF(400, 345));
    check(lastOf(b, Type::Highlighter) != nullptr, "the highlighter");
    // Style: normal, very sketchy, dashed, round corners, see-through
    if (!lastOf(b, Type::Diamond) || !lastOf(b, Type::Triangle) || !lastOf(b, Type::Ellipse)) {
        std::printf("\nwindow: %d passed, %d failed (stopped)\n", g_passed, g_failed);
        return 1;
    }
    const int di = lastOf(b, Type::Diamond)->id;
    d.key("V");
    d.canvas->selectIds({di});
    check(!b->find(di)->sketchy && !b->find(di)->hand, "new shapes start in the normal style, their words in the normal type");
    d.canvas->setStyle("style", "sketchy");
    check(b->find(di)->sketchy, "Style: Sketchy");
    d.canvas->setStyle("style", "normal");
    check(!b->find(di)->sketchy, "Style: Normal");
    d.canvas->setStyle("style", "sketchy");
    d.canvas->setStyle("rough", "very");
    check(b->find(di)->sketchy && b->find(di)->rough > 1.5, "How sketchy: Very");
    d.canvas->setStyle("dash", "dotted");
    d.canvas->setStyle("corners", "round");
    d.canvas->setStyle("opacity", 60);
    d.canvas->setStyle("fillKind", "hatched");
    d.canvas->setStyle("stroke", "#DC2626");
    const Element *de = b->find(di);
    check(de->dash == Dash::Dotted && de->round && std::abs(de->opacity - 0.6) < 0.01 && de->fillKind == Fill::Hatched
              && de->stroke == QColor("#DC2626"), "dotted, round corners, 60% opacity, hatched, red");
    d.shot("16-styles");
    // Turn it with the turn handle
    const QRectF dr = d.canvas->itemRectOf(di);
    const QPointF turn(dr.center().x(), dr.top() - 6 - 22);
    d.drag(turn, QPointF(dr.right() + 60, dr.center().y()));
    check(std::abs(b->find(di)->angle) > 30, "the turn handle turns a shape");
    d.key("Ctrl+Z");
    check(b->find(di)->angle == 0, "…undone in one step");
    // Resize from the bottom-right handle
    const QRectF dr2 = d.canvas->itemRectOf(di);
    const qreal w0 = b->find(di)->box.width();
    d.drag(dr2.bottomRight() + QPointF(6, 6), dr2.bottomRight() + QPointF(66, 36));
    check(b->find(di)->box.width() > w0 + 40, "a corner handle resizes");
    // Line up and order
    const int tri = lastOf(b, Type::Triangle)->id, el = lastOf(b, Type::Ellipse)->id;
    d.canvas->selectIds({di, tri, el});
    d.canvas->align("top");
    check(std::abs(b->find(tri)->box.top() - b->find(el)->box.top()) < 0.5, "line up tops");
    d.canvas->align("hspread");
    d.canvas->selectIds({di});
    d.key("Ctrl+Shift+]");
    check(b->elements().last().id == di, "Bring to front");
    d.key("Ctrl+Shift+[");
    check(b->elements().first().id == di, "Send to back");
    // The hand pans
    const QPointF o0 = d.canvas->toBoard(0, 0);
    d.key("H");
    d.drag(QPointF(600, 400), QPointF(500, 300));
    check((d.canvas->toBoard(0, 0) - o0).manhattanLength() > 150, "the hand moves the board");
    d.key("V");

    // ---- frames carry what's in them; two slides -------------------------------------------------------
    d.canvas->showEverything();
    d.canvas->selectIds({di, tri});
    d.canvas->addFrame();
    const int f1 = d.canvas->selectedIds().value(0);
    d.canvas->selectIds({el});
    d.canvas->addFrame();
    check(b->slides().size() == 2, "two frames, two slides");
    const QList<int> inside = b->frameContents(f1);
    check(inside.contains(di) && inside.contains(tri), "a frame holds what's inside it");
    const QPointF triBefore = b->find(tri)->box.topLeft();
    const QRectF fr = d.canvas->itemRectOf(f1);
    d.canvas->clearSelection();
    d.drag(QPointF(fr.left() + 20, fr.top() + 2), QPointF(fr.left() + 120, fr.top() + 52));
    check((b->find(tri)->box.topLeft() - triBefore).manhattanLength() > 60, "moving a frame moves what's in it");
    QMetaObject::invokeMethod(root, "present");
    wait(400);
    QQuickWindow *pres2 = nullptr;
    for (QWindow *w : QGuiApplication::topLevelWindows())
        if (w != win && w->isVisible()) pres2 = qobject_cast<QQuickWindow *>(w);
    if (pres2) {
        QWindowSystemInterface::handleKeyEvent<Sync>(pres2, QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);
        wait(100);
        QObject *view = pres2->contentItem()->childItems().value(0);
        check(view && view->property("slide").toInt() == 1, "→ goes to the next frame");
        pres2->grabWindow().save(g_dir + "/ui-17-present-2.png");
        QWindowSystemInterface::handleKeyEvent<Sync>(pres2, QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        wait(200);
    } else {
        check(false, "Present opens again");
    }

    // ---- export from the app: PNG (with the board), SVG, PDF frames ------------------------------------
    QVariantMap ex{{"format", "png"}, {"what", "board"}, {"background", "paper"}, {"paper", "light"}, {"size", 2}, {"embed", true}};
    const QVariantMap r1 = app->exportBoard(ex);
    check(r1.value("ok").toBool() && QFile::exists(r1.value("path").toString()), "Export… PNG to Pictures");
    check(app->pictureHasBoard(r1.value("path").toString()), "…the PNG carries the board");
    ex["format"] = "svg"; ex["paper"] = "dark"; ex["background"] = "clear";
    check(app->exportBoard(ex).value("ok").toBool(), "Export… SVG, dark, see-through");
    ex["format"] = "pdf"; ex["what"] = "frames"; ex["paper"] = "light"; ex["background"] = "paper";
    const QVariantMap r3 = app->exportBoard(ex);
    check(r3.value("ok").toBool() && r3.value("path").toString().endsWith(".pdf"), "Export… frames as PDF pages to Documents");
    check(d.canvas->copyAsPicture(), "Copy as picture");
    // The PNG opens as a board again
    app->saveNow();
    const QString boardBefore = b->path();
    check(app->openBoard(r1.value("path").toString()) && b->fromPicture() && b->count() > 3, "opening the PNG opens its board");
    // Templates
    app->newBoard("flowchart");
    wait(100);
    check(countOf(b, Type::Arrow) >= 5 && countOf(b, Type::Diamond) == 1, "New board from the flowchart template");
    d.shot("18-flowchart");
    app->newBoard("mindmap");
    wait(100);
    d.shot("19-mindmap-template");
    app->newBoard("taskboard");
    wait(100);
    d.shot("20-taskboard");
    app->newBoard("meeting");
    wait(100);
    d.shot("21-meeting");
    check(app->openBoard(boardBefore), "back to the first board");

    // ---- pinch, library drag, frame order, an idea with its branches ------------------------------------
    {
        const qreal z1 = d.canvas->zoom();
        const QPointingDevice *screen = nullptr;
        for (const QInputDevice *dev : QInputDevice::devices())
            if (dev->type() == QInputDevice::DeviceType::TouchScreen) screen = static_cast<const QPointingDevice *>(dev);
        if (!screen) {
            auto *dev = new QPointingDevice("Test screen", 9002, QInputDevice::DeviceType::TouchScreen, QPointingDevice::PointerType::Finger,
                                            QInputDevice::Capability::Position, 10, 0);
            QWindowSystemInterface::registerInputDevice(dev);
            screen = dev;
        }
        auto touch = [&](qreal spread, QEventPoint::State st) {
            QList<QWindowSystemInterface::TouchPoint> pts;
            for (int i = 0; i < 2; ++i) {
                QWindowSystemInterface::TouchPoint tp;
                tp.id = i + 1;
                tp.state = st;
                const QPointF p = d.at(QPointF(600 + (i ? spread : -spread), 350));
                tp.area = QRectF(win->mapToGlobal(p) - QPointF(2, 2), QSizeF(4, 4));
                tp.normalPosition = QPointF(p.x() / win->width(), p.y() / win->height());
                tp.pressure = 1;
                pts << tp;
            }
            QWindowSystemInterface::handleTouchEvent<Sync>(win, screen, pts);
        };
        touch(60, QEventPoint::State::Pressed);
        for (int k = 1; k <= 6; ++k) touch(60 + k * 20, QEventPoint::State::Updated);
        touch(180, QEventPoint::State::Released);
        wait(30);
        check(d.canvas->zoom() > z1 * 1.5, QStringLiteral("two fingers pinch to zoom (%1 → %2)").arg(z1).arg(d.canvas->zoom()));
    }
    d.canvas->showEverything();
    // A shape dragged from the library onto the board
    d.canvas->setTool("library");
    wait(100);
    QQuickItem *tile = nullptr;
    {
        std::function<void(QQuickItem *)> walk = [&](QQuickItem *it) {
            if (it->property("symbol").toString() == "router" && it->isVisible()) tile = it;
            for (QQuickItem *c : it->childItems()) walk(c);
        };
        walk(win->contentItem());
    }
    const int symbolsBefore = countOf(b, Type::Symbol);
    if (tile) {
        const QPointF from = tile->mapToScene(QPointF(tile->width() / 2, tile->height() / 2)) - d.origin;
        d.drag(from, QPointF(900, 400), {}, 20);
        check(countOf(b, Type::Symbol) == symbolsBefore + 1 && lastOf(b, Type::Symbol)->symbol == "router",
              "a library shape dragged onto the board lands there");
    } else {
        check(false, "the library panel shows its shapes");
    }
    // Frames: the second one moved to the front of the list
    d.canvas->setTool("select");
    const QList<int> order = b->slides();
    if (order.size() >= 2) {
        d.canvas->moveFrame(order[1], 0);
        check(b->slides().first() == order[1], "a frame moved first in the list plays first");
        d.key("Ctrl+Z");
        check(b->slides().first() == order[0], "…undone");
    }
    // Mind map from the template: dragging an idea takes its branches along
    app->newBoard("mindmap");
    wait(150);
    int rootId = 0, branch = 0;
    for (const Element &e : b->elements())
        if (!e.parent && e.type == Type::Ellipse) rootId = e.id;
    for (int k : b->children(rootId))
        if (!b->children(k).isEmpty()) branch = k;
    if (branch) {
        const int kid = b->children(branch).first();
        const QPointF kidBefore = b->find(kid)->box.center();
        const QRectF br = d.canvas->itemRectOf(branch);
        d.drag(br.center(), br.center() + QPointF(40, 80));
        check((b->find(kid)->box.center() - kidBefore).manhattanLength() > 60, "dragging an idea takes its branches along");
    } else {
        check(false, "the mind map template has a branch with its own branches");
    }

    arrowsUi(d, app, b);
    mermaidUi(d, root, app, b);

    // ---- every theme, light and dark ---------------------------------------------------------------
    d.canvas->clearSelection();
    d.canvas->selectIds({rectId});
    for (const QString theme : {"Frosted", "Glass", "Gel", "Unix Classic", "Gray Classic", "Mono"})
        for (bool dark : {false, true}) {
            setLook(theme, dark);
            wait(700);
            d.shot("theme-" + QString(theme).replace(' ', '-').toLower() + (dark ? "-dark" : ""));
        }
    setLook("Frosted", false);
    wait(400);

    std::printf("\nwindow: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
}
