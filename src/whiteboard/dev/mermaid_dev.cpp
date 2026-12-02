// wb-mermaid-dev (not installed): the Mermaid readers without the app.
//   wb-mermaid-dev draw IN.mmd OUT.png [--normal]   draw a file, print what was skipped or wrong
//   wb-mermaid-dev templates DIR                    every kind's template into DIR/template-<kind>.png
//   wb-mermaid-dev fuzz [ROUNDS]                     feed mangled templates and garbage to every reader
#include "board.h"
#include "export.h"
#include "mermaid.h"
#include "mermaidboard.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QRandomGenerator>
#include <cstdio>

using namespace Wb;

namespace
{
int draw(const QString &text, const QString &out, bool normal)
{
    Mermaid::Options o;
    o.hand = !normal;
    o.normalFont = QStringLiteral("DejaVu Sans");
    QElapsedTimer t;
    t.start();
    const Mermaid::Result r = Mermaid::parse(text, o);
    const qint64 ms = t.elapsed();
    std::printf("kind: %s, title: \"%s\", %d items, summary: %s, read in %lld ms\n", qPrintable(Mermaid::kindName(r.kind)),
                qPrintable(r.title), int(r.items.size()), qPrintable(r.summary), ms);
    for (const Mermaid::Diagnostic &d : r.diagnostics)
        std::printf("  line %d col %d len %d %s: %s\n", d.line, d.column, d.length, d.error ? "ERROR" : "skipped", qPrintable(d.message));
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
    if (!img.isNull()) img.save(out);
    return r.ok() ? 0 : 1;
}

QString mangle(QString s, QRandomGenerator &g)
{
    const int n = int(g.bounded(1, 8));
    for (int i = 0; i < n && !s.isEmpty(); ++i) {
        const int at = int(g.bounded(s.size()));
        switch (g.bounded(5)) {
        case 0: s.remove(at, int(g.bounded(1, 6))); break;
        case 1: s.insert(at, QString(QChar(ushort(g.bounded(32, 127))))); break;
        case 2: s.insert(at, QStringLiteral("[[({|\"--> :::").mid(int(g.bounded(10)))); break;
        case 3: s.insert(at, s.mid(int(g.bounded(s.size())), int(g.bounded(30)))); break;
        default: s[at] = QChar(ushort(g.bounded(32, 0x2FF))); break;
        }
    }
    return s;
}
}

int main(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    const QStringList a = app.arguments();
    if (a.size() >= 4 && a[1] == "draw") {
        QFile f(a[2]);
        if (!f.open(QIODevice::ReadOnly)) { std::printf("can't read %s\n", qPrintable(a[2])); return 2; }
        return draw(QString::fromUtf8(f.readAll()), a[3], a.contains("--normal"));
    }
    if (a.size() >= 3 && a[1] == "templates") {
        QDir().mkpath(a[2]);
        int bad = 0;
        for (Mermaid::Kind k : Mermaid::allKinds()) {
            const QString text = Mermaid::templateText(k);
            std::printf("---- %s\n", qPrintable(Mermaid::kindId(k)));
            const int rc = text.isEmpty() ? (std::printf("  no template yet\n"), 1) : draw(text, a[2] + "/template-" + Mermaid::kindId(k) + ".png", false);
            bad += rc != 0;
        }
        std::printf("\n%d of %d templates drew without mistakes\n", int(Mermaid::allKinds().size()) - bad, int(Mermaid::allKinds().size()));
        return bad ? 1 : 0;
    }
    if (a.size() >= 2 && a[1] == "fuzz") {
        const int rounds = a.size() >= 3 ? a[2].toInt() : 300;
        QRandomGenerator g(12345);
        qint64 worst = 0;
        QString worstKind;
        for (int i = 0; i < rounds; ++i)
            for (Mermaid::Kind k : Mermaid::allKinds()) {
                const QString text = i == 0 ? Mermaid::templateText(k) : mangle(Mermaid::templateText(k), g);
                QElapsedTimer t;
                t.start();
                const Mermaid::Result r = Mermaid::parse(text);
                Board b;
                placeDiagram(b, text, r, QPointF(0, 0), DiagramStyle());
                if (t.elapsed() > worst) { worst = t.elapsed(); worstKind = Mermaid::kindId(k); }
            }
        // Edge cases found while writing the readers
        {
            QString many = QStringLiteral("gitGraph\n");
            for (int j = 0; j < 150; ++j) many += QStringLiteral("  branch b%1\n").arg(j);
            QString commits = QStringLiteral("gitGraph\n");
            for (int j = 0; j < 1600; ++j) commits += QStringLiteral("  commit\n");
            const QStringList edge = {QStringLiteral("gitGraph\n"), many, commits,
                                      QStringLiteral("gitGraph\n  branch a order: 1e20\n  branch b order: -3\n  branch c order: 1e308\n  commit\n"),
                                      QStringLiteral("gitGraph TB:\n  checkout nowhere\n  merge main\n  cherry-pick id: \"x\"\n")};
            for (const QString &text : edge) {
                Board b;
                placeDiagram(b, text, Mermaid::parse(text), QPointF(0, 0), DiagramStyle());
            }
        }
        // Garbage, and very long lines
        for (int i = 0; i < rounds; ++i) {
            QString junk;
            for (int j = 0; j < 200; ++j) junk += QChar(ushort(g.bounded(1, 0x7F)));
            for (Mermaid::Kind k : Mermaid::allKinds()) {
                const QString header = Mermaid::templateText(k).section('\n', 0, 0);
                Mermaid::parse(header + "\n" + junk);
            }
        }
        std::printf("fuzz: %d rounds over %d kinds, no crash; slowest %lld ms (%s)\n", rounds, int(Mermaid::allKinds().size()), worst, qPrintable(worstKind));
        return 0;
    }
    std::printf("wb-mermaid-dev draw IN.mmd OUT.png [--normal] | templates DIR | fuzz [ROUNDS]\n");
    return 2;
}
