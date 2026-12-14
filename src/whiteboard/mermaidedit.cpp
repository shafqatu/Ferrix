#include "mermaidedit.h"
#include "mermaidcomplete.h"

#include "mermaidboard.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextDocument>
#include <QUrl>
#include <algorithm>

namespace Wb
{
// ---- colours -----------------------------------------------------------------------------

namespace
{
const QSet<QString> &keywords()
{
    static const QSet<QString> k = {
        // kinds
        "flowchart", "graph", "flowchart-elk", "sequenceDiagram", "classDiagram", "classDiagram-v2", "stateDiagram", "stateDiagram-v2",
        "erDiagram", "mindmap", "requirementDiagram", "C4Context", "C4Container", "C4Component", "C4Dynamic", "C4Deployment",
        "block-beta", "block", "architecture-beta", "gitGraph", "zenuml", "pie", "quadrantChart", "xychart-beta", "xychart",
        "sankey-beta", "sankey", "radar-beta", "radar", "treemap-beta", "treemap", "packet-beta", "packet", "gantt", "timeline",
        "journey", "kanban",
        // words inside them
        "subgraph", "end", "direction", "participant", "actor", "Note", "note", "over", "left", "right", "of", "as", "loop", "alt",
        "else", "opt", "par", "and", "critical", "option", "break", "rect", "autonumber", "activate", "deactivate", "create",
        "destroy", "box", "class", "namespace", "state", "title", "dateFormat", "axisFormat", "tickInterval", "excludes",
        "includes", "todayMarker", "weekday", "section", "showData", "click", "style", "classDef", "linkStyle", "cssClass",
        "x-axis", "y-axis", "quadrant-1", "quadrant-2", "quadrant-3", "quadrant-4", "bar", "line", "horizontal", "axis", "curve",
        "max", "min", "ticks", "showLegend", "graticule", "requirement", "functionalRequirement", "interfaceRequirement",
        "performanceRequirement", "physicalRequirement", "designConstraint", "element", "satisfies", "traces", "contains",
        "copies", "derives", "verifies", "refines", "Person", "Person_Ext", "System", "System_Ext", "SystemDb", "SystemQueue",
        "Container", "ContainerDb", "Component", "Boundary", "System_Boundary", "Container_Boundary", "Enterprise_Boundary",
        "Deployment_Node", "Node", "Rel", "BiRel", "Rel_U", "Rel_D", "Rel_L", "Rel_R", "Rel_Back", "columns", "space", "group",
        "service", "junction", "in", "commit", "branch", "checkout", "switch", "merge", "cherry-pick", "if", "while", "for",
        "return", "new", "try", "catch", "finally", "accTitle", "accDescr", "root", "link", "links", "href", "call", "callback"};
    return k;
}

const QSet<QString> &directions()
{
    static const QSet<QString> d = {"LR", "RL", "TB", "TD", "BT"};
    return d;
}

QTextCharFormat formatOf(const QVariant &colour, bool bold, bool italic)
{
    QTextCharFormat f;
    const QColor c = QColor::fromString(colour.toString());
    if (c.isValid()) f.setForeground(c);
    if (bold) f.setFontWeight(QFont::Bold);
    if (italic) f.setFontItalic(true);
    return f;
}

QString localPath(const QString &pathOrUrl)
{
    return pathOrUrl.startsWith(QLatin1String("file:")) ? QUrl(pathOrUrl).toLocalFile() : pathOrUrl;
}

QString describe(Mermaid::Kind k)
{
    using K = Mermaid::Kind;
    switch (k) {
    case K::Flowchart: return QObject::tr("Steps, decisions and arrows");
    case K::Sequence: return QObject::tr("Who sends what, in order");
    case K::Class: return QObject::tr("Classes, what they hold and how they relate");
    case K::State: return QObject::tr("States and what moves between them");
    case K::ER: return QObject::tr("Tables and how they relate");
    case K::Mindmap: return QObject::tr("One idea in the middle, branches out");
    case K::Requirement: return QObject::tr("Requirements and what meets them");
    case K::C4: return QObject::tr("People, systems and how they talk");
    case K::Block: return QObject::tr("Blocks in columns, joined");
    case K::Architecture: return QObject::tr("Services, groups and their links");
    case K::Git: return QObject::tr("Branches, commits and merges");
    case K::ZenUML: return QObject::tr("A sequence written like code");
    case K::Pie: return QObject::tr("Parts of a whole");
    case K::Quadrant: return QObject::tr("Things placed on two scales");
    case K::XY: return QObject::tr("Bars and lines over a range");
    case K::Sankey: return QObject::tr("How much flows where");
    case K::Radar: return QObject::tr("Scores on several axes");
    case K::Treemap: return QObject::tr("Sizes nested in boxes");
    case K::Packet: return QObject::tr("The bits and fields of a header");
    case K::Gantt: return QObject::tr("Tasks over dates");
    case K::Timeline: return QObject::tr("What happened when");
    case K::Journey: return QObject::tr("Steps, and how they felt");
    case K::Kanban: return QObject::tr("Cards in columns");
    case K::Unknown: break;
    }
    return {};
}

QVariantList marksOf(const Mermaid::Result &r)
{
    QVariantList out;
    QSet<int> lines;
    for (const Mermaid::Diagnostic &d : r.diagnostics) {
        // One mark a line: a mistake over a skipped line
        if (lines.contains(d.line)) {
            if (!d.error) continue;
            for (int i = 0; i < out.size(); ++i)
                if (out[i].toMap().value("line").toInt() == d.line && !out[i].toMap().value("error").toBool()) out.removeAt(i--);
        }
        lines.insert(d.line);
        out << QVariantMap{{"line", d.line}, {"error", d.error}, {"column", d.column}, {"length", d.length}, {"message", d.message}};
    }
    return out;
}
}

MermaidHighlighter::MermaidHighlighter(QTextDocument *doc) : QSyntaxHighlighter(doc) {}

void MermaidHighlighter::setColours(const QVariantMap &c)
{
    m_kw = formatOf(c.value("keyword", "#6D28D9"), true, false);
    m_dir = formatOf(c.value("direction", "#9A3412"), true, false);
    m_arrow = formatOf(c.value("arrow", "#1D4ED8"), true, false);
    m_label = formatOf(c.value("label", "#047857"), false, false);
    m_id = formatOf(c.value("name", "#0F172A"), false, false);
    m_punct = formatOf(c.value("punctuation", "#475569"), false, false);
    m_comment = formatOf(c.value("comment", "#64748B"), false, true);
    rehighlight();
}

void MermaidHighlighter::highlightBlock(const QString &text)
{
    if (text.size() > 4000) {   // a runaway line: plain
        setFormat(0, int(text.size()), m_id);
        return;
    }
    // comments; "labels"; arrows; |labels|; [shapes] (labels) {decisions}; ": the rest"; names; spaces; anything else
    static const QRegularExpression re(QStringLiteral(
        R"((%%.*$)|("[^"]*")|((?:<<)?(?:[<|}o*x](?=[-=.~]))?(?:-{2,}|={2,}|\.{2,}|-\.+-?|~{3,}|->>?|-[)x])[-.=>|{o*x)]*)|(\|[^|]*\|)|(\(\[[^\]]*\]\)|\[[^\]]*\]|\(\([^)]*\)\)|\{[^}]*\}|\([^)]*\))|(:\s.*$)|([A-Za-z_][\w$]*(?:-[A-Za-z0-9]\w*)*)|(\s+)|(.))"));
    auto it = re.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const int from = int(m.capturedStart()), len = int(m.capturedLength());
        if (len <= 0) continue;
        if (m.capturedLength(1)) setFormat(from, len, m_comment);
        else if (m.capturedLength(2) || m.capturedLength(4) || m.capturedLength(5) || m.capturedLength(6)) setFormat(from, len, m_label);
        else if (m.capturedLength(3)) setFormat(from, len, m_arrow);
        else if (m.capturedLength(7)) {
            const QString w = m.captured(7);
            setFormat(from, len, keywords().contains(w) ? m_kw : directions().contains(w) ? m_dir : m_id);
        } else if (m.capturedLength(8)) continue;
        else setFormat(from, len, m_punct);
    }
}

// ---- the editor ------------------------------------------------------------------------------

MermaidEditor::MermaidEditor(QObject *parent) : QObject(parent)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(160);
    connect(&m_timer, &QTimer::timeout, this, &MermaidEditor::flush);
}

void MermaidEditor::setCanvas(Canvas *c)
{
    if (m_canvas == c) return;
    if (m_board) disconnect(m_board, nullptr, this, nullptr);
    m_canvas = c;
    m_board = c ? c->board() : nullptr;
    if (m_board) connect(m_board, &Board::changed, this, &MermaidEditor::boardChanged);
    if (c)
        connect(c, &Canvas::boardChanged, this, [this] {
            if (m_board) disconnect(m_board, nullptr, this, nullptr);
            m_board = m_canvas ? m_canvas->board() : nullptr;
            if (m_board) connect(m_board, &Board::changed, this, &MermaidEditor::boardChanged);
            close();
        });
    emit canvasChanged();
}

QString MermaidEditor::name() const
{
    const Element *d = m_board && m_id ? m_board->find(m_id) : nullptr;
    return d ? d->name : QString();
}

void MermaidEditor::setColours(const QVariantMap &c)
{
    m_colours = c;
    for (const auto &h : m_highlighters)
        if (h) h->setColours(c);
    emit coloursChanged();
}

void MermaidEditor::open(int diagramId)
{
    if (!m_board) return;
    const Element *d = m_board->find(diagramId);
    if (!d || d->type != Type::Mermaid) return;
    if (m_id && m_id != diagramId) flush();
    m_id = diagramId;
    m_text = d->text;
    m_hasPending = false;
    analyse(m_text);
    emit diagramChanged();
    emit textChanged();
}

void MermaidEditor::close()
{
    flush();
    if (!m_id) return;
    m_id = 0;
    m_text.clear();
    m_marks.clear();
    m_errors = m_warnings = m_firstError = 0;
    emit diagramChanged();
    emit textChanged();
    emit stateChanged();
}

void MermaidEditor::typed(const QString &text)
{
    if (!m_id) return;
    if (text == m_text) {
        m_hasPending = false;
        m_timer.stop();
        analyse(text);
        return;
    }
    m_pending = text;
    m_hasPending = true;
    analyse(text);
    m_timer.start();
}

void MermaidEditor::flush()
{
    m_timer.stop();
    if (!m_hasPending || !m_id || !m_canvas) return;
    m_hasPending = false;
    m_text = m_pending;        // before the board says it changed, so it isn't loaded back
    m_canvas->redrawDiagram(m_id, m_pending);
    emit stateChanged();       // the name may have changed
}

void MermaidEditor::boardChanged()
{
    if (!m_id || !m_board) return;
    const Element *d = m_board->find(m_id);
    if (!d || d->type != Type::Mermaid) {
        // Deleted, undone, or let go of its text
        m_hasPending = false;
        m_timer.stop();
        close();
        return;
    }
    if (d->text != m_text && !m_hasPending) {
        // Changed from the board (renamed or deleted a shape, undo): the editor shows it
        m_text = d->text;
        analyse(m_text);
        emit textChanged();
    } else {
        emit stateChanged();
    }
}

void MermaidEditor::analyse(const QString &text)
{
    Mermaid::Options o = m_canvas ? m_canvas->mermaidOptions() : Mermaid::Options();
    if (m_board && m_id)
        if (const Element *d = m_board->find(m_id)) o.hand = d->hand;
    const Mermaid::Result r = Mermaid::parse(text, o);
    m_kindName = r.kind == Mermaid::Kind::Unknown ? tr("Not known yet") : Mermaid::kindName(r.kind);
    m_summary = r.summary;
    m_errors = r.errorCount();
    m_warnings = r.warningCount();
    m_firstError = 0;
    for (const Mermaid::Diagnostic &d : r.diagnostics)
        if (d.error) {
            m_firstError = d.line;
            break;
        }
    m_marks = marksOf(r);
    emit stateChanged();
}

void MermaidEditor::attach(QQuickTextDocument *doc)
{
    if (!doc || !doc->textDocument()) return;
    for (const auto &h : m_highlighters)
        if (h && h->document() == doc->textDocument()) return;
    auto *h = new MermaidHighlighter(doc->textDocument());
    h->setColours(m_colours);
    m_highlighters << h;
}

int MermaidEditor::positionOf(QQuickTextDocument *doc, int line, int column) const
{
    if (!doc || !doc->textDocument()) return 0;
    const QTextBlock b = doc->textDocument()->findBlockByNumber(std::max(0, line - 1));
    if (!b.isValid()) return std::max(0, doc->textDocument()->characterCount() - 1);
    return b.position() + std::clamp(column, 0, std::max(0, b.length() - 1));
}

QVariantMap MermaidEditor::complete(const QString &text, int position, bool forced) const
{
    const MermaidComplete::Result r = MermaidComplete::complete(text, position, forced);
    QVariantList items;
    for (const MermaidComplete::Item &it : r.items)
        items << QVariantMap{{"label", it.label}, {"insert", it.insert}, {"caret", it.caret}, {"detail", it.detail}, {"kind", it.kind}};
    return {{"from", r.from}, {"to", r.to}, {"context", r.context}, {"items", items}};
}

QVariantList MermaidEditor::lineColumnOf(QQuickTextDocument *doc, int position) const
{
    if (!doc || !doc->textDocument()) return {1, 0};
    const QTextBlock b = doc->textDocument()->findBlock(position);
    if (!b.isValid()) return {1, 0};
    return {b.blockNumber() + 1, position - b.position()};
}

QVariantList MermaidEditor::templates() const
{
    QVariantList out;
    for (Mermaid::Kind k : Mermaid::allKinds())
        out << QVariantMap{{"id", Mermaid::kindId(k)}, {"name", Mermaid::kindName(k)}, {"group", Mermaid::kindGroup(k)},
                           {"description", describe(k)}, {"text", Mermaid::templateText(k)}};
    return out;
}

QVariantMap MermaidEditor::check(const QString &text) const
{
    Mermaid::Options o = m_canvas ? m_canvas->mermaidOptions() : Mermaid::Options();
    const Mermaid::Result r = Mermaid::parse(text, o);
    return {{"ok", r.ok()}, {"kind", Mermaid::kindId(r.kind)}, {"kindName", Mermaid::kindName(r.kind)}, {"summary", r.summary},
            {"errors", r.errorCount()}, {"warnings", r.warningCount()}, {"marks", marksOf(r)}, {"title", r.title},
            {"description", describe(r.kind)}};
}

bool MermaidEditor::isMermaidFile(const QString &pathOrUrl)
{
    const QString suffix = QFileInfo(localPath(pathOrUrl)).suffix().toLower();
    return suffix == QLatin1String("mmd") || suffix == QLatin1String("mermaid") || suffix == QLatin1String("md")
           || suffix == QLatin1String("markdown");
}

int MermaidEditor::openFile(const QString &pathOrUrl, qreal x, qreal y)
{
    if (!m_canvas) return 0;
    const QString path = localPath(pathOrUrl);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        emit m_canvas->message(tr("Couldn’t open %1").arg(QFileInfo(path).fileName()));
        return 0;
    }
    const QString text = QString::fromUtf8(f.read(4 * 1024 * 1024));
    const QString suffix = QFileInfo(path).suffix().toLower();
    QStringList diagrams;
    if (suffix == QLatin1String("md") || suffix == QLatin1String("markdown")) {
        diagrams = Mermaid::blocksInMarkdown(text);
        if (diagrams.isEmpty()) {
            emit m_canvas->message(tr("%1 has no mermaid blocks").arg(QFileInfo(path).fileName()));
            return 0;
        }
    } else {
        diagrams << text;
    }
    int count = 0, last = 0;
    qreal px = x, py = y;
    for (const QString &d : diagrams.mid(0, 40)) {
        if (const int id = m_canvas->addDiagram(d, px, py)) {
            last = id;
            ++count;
        }
        if (px >= 0) {
            px += 40;
            py += 40;
        }
    }
    if (count > 1) {
        // Side by side would be tidier, but they're each where they landed: show them all
        m_canvas->showEverything();
        emit m_canvas->message(tr("%n diagrams from %1", nullptr, count).arg(QFileInfo(path).fileName()));
    }
    if (last) m_canvas->selectDiagram(last);
    return count;
}

QVariantList MermaidEditor::mermaidFiles() const
{
    struct Found { QString path; QDateTime when; };
    QList<Found> found;
    QSet<QString> seen;
    const QString home = QDir::homePath();
    const QList<std::pair<QString, int>> places = {
        {QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation), 3},
        {QStandardPaths::writableLocation(QStandardPaths::DownloadLocation), 1},
        {QStandardPaths::writableLocation(QStandardPaths::DesktopLocation), 1},
        {home, 0}};
    for (const auto &[folder, depth] : places) {
        if (folder.isEmpty() || !QFileInfo(folder).isDir()) continue;
        QDirIterator it(folder, {"*.mmd", "*.mermaid", "*.md", "*.markdown"}, QDir::Files | QDir::Readable,
                        depth > 0 ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags);
        int looked = 0;
        while (it.hasNext() && looked < 2000) {
            ++looked;
            const QString p = it.next();
            const QString rel = QDir(folder).relativeFilePath(p);
            if (rel.count('/') > depth || rel.startsWith('.') || rel.contains(QLatin1String("/."))) continue;
            if (seen.contains(p)) continue;
            const QFileInfo fi(p);
            const QString suffix = fi.suffix().toLower();
            if (suffix == QLatin1String("md") || suffix == QLatin1String("markdown")) {
                // Markdown only when it has a diagram in it
                QFile f(p);
                if (fi.size() > 2 * 1024 * 1024 || !f.open(QIODevice::ReadOnly)) continue;
                if (!f.read(512 * 1024).contains("```mermaid")) continue;
            }
            seen.insert(p);
            found << Found{p, fi.lastModified()};
        }
    }
    std::sort(found.begin(), found.end(), [](const Found &a, const Found &b) { return a.when > b.when; });
    QVariantList out;
    for (const Found &f : found.mid(0, 200)) {
        QString folder = QFileInfo(f.path).absolutePath();
        if (folder.startsWith(home)) folder = QStringLiteral("~") + folder.mid(home.size());
        out << QVariantMap{{"path", f.path}, {"name", QFileInfo(f.path).fileName()}, {"folder", folder},
                           {"when", f.when.toString(QStringLiteral("d MMM, HH:mm"))}};
    }
    return out;
}

// ---- the wavy line ----------------------------------------------------------------------------

WaveLine::WaveLine(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    connect(this, &WaveLine::changed, this, [this] { update(); });
}

void WaveLine::paint(QPainter *p)
{
    p->setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    const qreal mid = height() / 2, amp = std::min(1.6, height() / 2 - 0.4), step = 2.5;
    path.moveTo(0, mid);
    bool up = true;
    for (qreal x = step; x < width() + step; x += step) {
        path.lineTo(std::min(x, width()), up ? mid - amp : mid + amp);
        up = !up;
    }
    p->setPen(QPen(m_color, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->drawPath(path);
}
}
