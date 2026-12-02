#include "mermaid.h"

#include "render.h"

#include <QFont>
#include <QRegularExpression>
#include <algorithm>

namespace Wb::Mermaid
{
namespace
{
struct KindInfo {
    Kind kind;
    const char *id;
    const char *name;
    const char *group;
    QStringList words;      // first words that name it
};

const QList<KindInfo> &kinds()
{
    static const QList<KindInfo> k = {
        {Kind::Flowchart, "flowchart", "Flowchart", "Diagram", {"flowchart", "graph", "flowchart-elk"}},
        {Kind::Sequence, "sequence", "Sequence", "Diagram", {"sequenceDiagram"}},
        {Kind::Class, "class", "Class", "Diagram", {"classDiagram", "classDiagram-v2"}},
        {Kind::State, "state", "State", "Diagram", {"stateDiagram", "stateDiagram-v2"}},
        {Kind::ER, "er", "Entity relationship", "Diagram", {"erDiagram"}},
        {Kind::Mindmap, "mindmap", "Mind map", "Diagram", {"mindmap"}},
        {Kind::Requirement, "requirement", "Requirement", "Diagram", {"requirementDiagram"}},
        {Kind::C4, "c4", "C4", "Diagram", {"C4Context", "C4Container", "C4Component", "C4Dynamic", "C4Deployment"}},
        {Kind::Block, "block", "Block", "Diagram", {"block-beta", "block"}},
        {Kind::Architecture, "architecture", "Architecture", "Diagram", {"architecture-beta", "architecture"}},
        {Kind::Git, "git", "Git graph", "Diagram", {"gitGraph"}},
        {Kind::ZenUML, "zenuml", "ZenUML", "Diagram", {"zenuml"}},
        {Kind::Pie, "pie", "Pie chart", "Chart", {"pie"}},
        {Kind::Quadrant, "quadrant", "Quadrant", "Chart", {"quadrantChart"}},
        {Kind::XY, "xy", "XY chart", "Chart", {"xychart-beta", "xychart"}},
        {Kind::Sankey, "sankey", "Sankey", "Chart", {"sankey-beta", "sankey"}},
        {Kind::Radar, "radar", "Radar", "Chart", {"radar-beta", "radar"}},
        {Kind::Treemap, "treemap", "Treemap", "Chart", {"treemap-beta", "treemap"}},
        {Kind::Packet, "packet", "Packet", "Chart", {"packet-beta", "packet"}},
        {Kind::Gantt, "gantt", "Gantt", "Plan", {"gantt"}},
        {Kind::Timeline, "timeline", "Timeline", "Plan", {"timeline"}},
        {Kind::Journey, "journey", "User journey", "Plan", {"journey"}},
        {Kind::Kanban, "kanban", "Kanban", "Plan", {"kanban"}},
    };
    return k;
}

const KindInfo *infoFor(Kind kind)
{
    for (const KindInfo &k : kinds())
        if (k.kind == kind) return &k;
    return nullptr;
}

// The first word of a line (letters, digits, - and _)
QString firstWord(const QString &line)
{
    static const QRegularExpression re(QStringLiteral("^\\s*([A-Za-z][A-Za-z0-9_-]*)"));
    const auto m = re.match(line);
    return m.hasMatch() ? m.captured(1) : QString();
}
}

bool Result::ok() const { return errorCount() == 0; }
int Result::errorCount() const { return int(std::count_if(diagnostics.begin(), diagnostics.end(), [](const Diagnostic &d) { return d.error; })); }
int Result::warningCount() const { return int(diagnostics.size()) - errorCount(); }

QList<Kind> allKinds()
{
    QList<Kind> out;
    for (const KindInfo &k : kinds()) out << k.kind;
    return out;
}

QString kindName(Kind kind)
{
    const KindInfo *i = infoFor(kind);
    return i ? QObject::tr(i->name) : QObject::tr("Mermaid");
}

QString kindId(Kind kind)
{
    const KindInfo *i = infoFor(kind);
    return i ? QString::fromLatin1(i->id) : QStringLiteral("unknown");
}

QString kindGroup(Kind kind)
{
    const KindInfo *i = infoFor(kind);
    return i ? QString::fromLatin1(i->group) : QString();
}

// ---- the text, made ready for the readers -----------------------------------------------

Source::Source(const QString &textIn)
{
    QString text = textIn;
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    text.replace(QLatin1Char('\t'), QStringLiteral("    "));
    lines = text.split(QLatin1Char('\n'));
    if (lines.size() > 5000) lines = lines.mid(0, 5000);
    code = lines;
    int i = 0;
    // Front matter: --- … --- before everything else
    while (i < code.size() && code[i].trimmed().isEmpty()) ++i;
    if (i < code.size() && code[i].trimmed() == QLatin1String("---")) {
        const int open = i;
        int close = -1;
        for (int j = open + 1; j < code.size(); ++j)
            if (code[j].trimmed() == QLatin1String("---")) { close = j; break; }
        if (close > 0) {
            bool warned = false;
            for (int j = open; j <= close; ++j) {
                const QString t = code[j].trimmed();
                if (t.startsWith(QLatin1String("title:"))) title = cleanLabel(t.mid(6).trimmed());
                else if (!warned && j != open && j != close && !t.isEmpty() && !t.startsWith(QLatin1String("#"))
                         && !t.endsWith(QLatin1Char(':'))                         // a heading (config:, kanban:)
                         && !t.startsWith(QLatin1String("ticketBaseUrl"))) {      // links never run anyway
                    // One mark for the settings: the board's own look is used
                    diagnostics << Diagnostic{j + 1, int(code[j].indexOf(t)), 0, false,
                                              QObject::tr("Skipped: Whiteboard draws in the board’s own look, sketchy or normal.")};
                    warned = true;
                }
                code[j] = QString(code[j].size(), QLatin1Char(' '));
            }
        }
    }
    // %% comments and %%{ directives }%%
    for (int j = 0; j < code.size(); ++j) {
        QString &l = code[j];
        const int at = l.indexOf(QLatin1String("%%"));
        if (at < 0) continue;
        if (l.mid(at).startsWith(QLatin1String("%%{")))
            diagnostics << Diagnostic{j + 1, at, 0, false, QObject::tr("Skipped: Whiteboard draws in the board’s own look, sketchy or normal.")};
        // A %% inside quotes isn't a comment
        bool quoted = false;
        int cut = -1;
        for (int k = 0; k < l.size(); ++k) {
            if (l[k] == QLatin1Char('"')) quoted = !quoted;
            if (!quoted && l.mid(k, 2) == QLatin1String("%%")) { cut = k; break; }
        }
        if (cut >= 0) l = l.left(cut) + QString(l.size() - cut, QLatin1Char(' '));
    }
    for (int j = 0; j < code.size(); ++j)
        if (!code[j].trimmed().isEmpty()) { header = j; break; }
}

Kind kindOf(const QString &text, int *headerLine, int *headerColumn)
{
    const Source s(text);
    if (headerLine) *headerLine = s.header;
    if (s.header < 0) return Kind::Unknown;
    const QString w = firstWord(s.code[s.header]);
    if (headerColumn) *headerColumn = int(s.code[s.header].indexOf(w));
    for (const KindInfo &k : kinds())
        for (const QString &word : k.words)
            if (w == word) return k.kind;
    return Kind::Unknown;
}

bool looksLikeMermaid(const QString &text)
{
    if (text.size() > 400000) return false;
    int line = -1;
    if (kindOf(text, &line) != Kind::Unknown) return true;
    return false;
}

QStringList blocksInMarkdown(const QString &markdown)
{
    QStringList out;
    static const QRegularExpression re(QStringLiteral("(^|\\n)[ ]{0,3}(```|~~~)[ \\t]*mermaid[^\\n]*\\n(.*?)\\n[ ]{0,3}\\2"),
                                       QRegularExpression::DotMatchesEverythingOption);
    auto it = re.globalMatch(markdown);
    while (it.hasNext()) out << it.next().captured(3);
    return out;
}

// ---- sizes and shared builders ------------------------------------------------------------

QSizeF textSize(const QString &text, qreal fontSize, const Options &o, qreal wrapWidth)
{
    Element e;
    e.type = Type::Text;
    e.hand = o.hand;
    e.fontSize = fontSize;
    Look look;
    look.handFont = o.handFont;
    look.normalFont = o.normalFont;
    return Renderer::measure(text, Renderer::font(e, look), wrapWidth);
}

QSizeF fitLabel(const QString &label, const Options &o, qreal fontSize, QSizeF minimum, qreal wrap)
{
    const QSizeF t = textSize(label, fontSize, o, wrap);
    return QSizeF(std::max(minimum.width(), t.width() + 36), std::max(minimum.height(), t.height() + 22));
}

Item box(Type type, const QString &key, const QRectF &rect, const QString &label, qreal fontSize)
{
    Item it;
    it.key = key;
    it.e.type = type;
    it.e.box = rect;
    it.e.text = label;
    it.e.fontSize = fontSize;
    return it;
}

Item words(const QString &key, QPointF topLeft, const QString &text, const Options &o, qreal fontSize, bool bold)
{
    Item it;
    it.key = key;
    it.e.type = Type::Text;
    it.e.text = text;
    it.e.fontSize = fontSize;
    it.e.hand = o.hand;
    Q_UNUSED(bold);
    it.e.box = QRectF(topLeft, textSize(text, fontSize, o));
    return it;
}

Item arrow(const QString &key, const QString &from, const QString &to, const QString &label, bool head)
{
    Item it;
    it.key = key;
    it.e.type = head ? Type::Arrow : Type::Line;
    it.e.ends = head ? Ends::End : Ends::None;
    it.e.text = label;
    it.e.fontSize = kSmall;
    it.joinFrom = from;
    it.joinTo = to;
    it.e.points = {QPointF(), QPointF(1, 1)};
    return it;
}

Item line(const QString &key, QPointF a, QPointF b, Dash dash)
{
    Item it;
    it.key = key;
    it.e.type = Type::Line;
    it.e.ends = Ends::None;
    it.e.points = {a, b};
    it.e.dash = dash;
    it.e.box = QRectF(a, b).normalized();
    return it;
}

QColor colourFrom(QString css)
{
    css = css.trimmed();
    if (css.isEmpty()) return {};
    static const QRegularExpression rgb(QStringLiteral("^rgba?\\(\\s*(\\d+)\\s*,\\s*(\\d+)\\s*,\\s*(\\d+)"));
    const auto m = rgb.match(css);
    if (m.hasMatch()) return QColor(m.captured(1).toInt(), m.captured(2).toInt(), m.captured(3).toInt());
    const QColor c = QColor::fromString(css);
    return c.isValid() ? c : QColor();
}

QString cleanLabel(QString s)
{
    s = s.trimmed();
    if (s.size() >= 2 && ((s.startsWith('"') && s.endsWith('"')) || (s.startsWith('\'') && s.endsWith('\''))))
        s = s.mid(1, s.size() - 2);
    if (s.startsWith(QLatin1String("`")) && s.endsWith(QLatin1String("`")) && s.size() >= 2) s = s.mid(1, s.size() - 2);
    static const QRegularExpression br(QStringLiteral("<br\\s*/?>"), QRegularExpression::CaseInsensitiveOption);
    s.replace(br, QStringLiteral("\n"));
    s.replace(QStringLiteral("\\n"), QStringLiteral("\n"));
    static const QRegularExpression tags(QStringLiteral("</?[a-zA-Z][^>]*>"));
    s.remove(tags);
    s.replace(QStringLiteral("**"), QString());
    s.replace(QStringLiteral("#quot;"), QStringLiteral("\""));
    s.replace(QStringLiteral("#59;"), QStringLiteral(";"));
    s.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    s.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    s.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    // Font Awesome icons (fa:fa-car) are dropped: the board has no such type
    static const QRegularExpression fa(QStringLiteral("\\bfa[bsrl]?:fa-[a-z0-9-]+\\s*"));
    s.remove(fa);
    return s.trimmed();
}

const QList<QColor> &softFills()
{
    static const QList<QColor> c = {QColor("#BFDBFE"), QColor("#BBF7D0"), QColor("#FDE68A"), QColor("#FECACA"),
                                    QColor("#E9D5FF"), QColor("#E2E8F0"), QColor("#A5F3FC"), QColor("#FBCFE8")};
    return c;
}

QString summaryOf(const QList<Item> &items)
{
    int shapes = 0, arrows = 0;
    for (const Item &i : items) {
        if (isLinear(i.e.type) && (!i.joinFrom.isEmpty() || !i.joinTo.isEmpty())) ++arrows;
        else if (i.e.type != Type::Text && i.e.type != Type::Line && isBoxType(i.e.type)) ++shapes;
    }
    QStringList parts;
    if (shapes) parts << (shapes == 1 ? QObject::tr("1 shape") : QObject::tr("%1 shapes").arg(shapes));
    if (arrows) parts << (arrows == 1 ? QObject::tr("1 arrow") : QObject::tr("%1 arrows").arg(arrows));
    return parts.join(QStringLiteral(" · "));
}

// ---- reading -------------------------------------------------------------------------------

namespace
{
// A kind from a newer Mermaid (or not Mermaid at all): kept as a text card
Result textCard(const Source &s, const Options &o)
{
    Result r;
    r.kind = Kind::Unknown;
    QStringList shown;
    for (const QString &l : s.lines) shown << l;
    while (!shown.isEmpty() && shown.last().trimmed().isEmpty()) shown.removeLast();
    if (shown.size() > 40) {
        shown = shown.mid(0, 40);
        shown << QStringLiteral("…");
    }
    Options mono = o;
    mono.hand = false;
    const QString body = shown.join('\n');
    const QSizeF size = textSize(body, kSmall, mono, 600);
    Item card = box(Type::Rect, QStringLiteral("card"), QRectF(0, 0, std::max(260.0, size.width() + 40), size.height() + 40));
    card.e.dash = Dash::Dashed;
    card.e.stroke = QColor("#64748B");
    card.e.fillKind = Fill::Solid;
    card.e.fill = QColor("#F1F5F9");
    card.styled = true;
    r.items << card;
    Item t = words(QStringLiteral("card/text"), QPointF(20, 20), body, mono, kSmall);
    t.groupKey = QStringLiteral("card");
    t.e.stroke = QColor("#334155");
    t.styled = true;
    card.groupKey = QStringLiteral("card");
    r.items[0].groupKey = QStringLiteral("card");
    r.items << t;
    if (s.header >= 0) {
        const QString w = s.code[s.header].trimmed().section(QLatin1Char(' '), 0, 0);
        r.diagnostics << Diagnostic{s.header + 1, int(s.code[s.header].indexOf(w)), int(w.size()), false,
                                    QObject::tr("Whiteboard doesn’t know “%1” yet: kept as a text card, never lost.").arg(w)};
    }
    r.summary = QObject::tr("Kept as text");
    return r;
}
}

Result parse(const QString &text, const Options &o)
{
    const Source s(text);
    Result r;
    if (s.header < 0) {
        r.diagnostics << Diagnostic{1, 0, 0, true, QObject::tr("Start with the kind of diagram, for example: flowchart TD")};
        return r;
    }
    const Kind kind = kindOf(text);
    switch (kind) {
    case Kind::Flowchart: r = readFlowchart(s, o); break;
    case Kind::Sequence: r = readSequence(s, o); break;
    case Kind::Class: r = readClass(s, o); break;
    case Kind::State: r = readState(s, o); break;
    case Kind::ER: r = readER(s, o); break;
    case Kind::Mindmap: r = readMindmap(s, o); break;
    case Kind::Requirement: r = readRequirement(s, o); break;
    case Kind::C4: r = readC4(s, o); break;
    case Kind::Block: r = readBlock(s, o); break;
    case Kind::Architecture: r = readArchitecture(s, o); break;
    case Kind::Git: r = readGit(s, o); break;
    case Kind::ZenUML: r = readZenUML(s, o); break;
    case Kind::Pie: r = readPie(s, o); break;
    case Kind::Quadrant: r = readQuadrant(s, o); break;
    case Kind::XY: r = readXY(s, o); break;
    case Kind::Sankey: r = readSankey(s, o); break;
    case Kind::Radar: r = readRadar(s, o); break;
    case Kind::Treemap: r = readTreemap(s, o); break;
    case Kind::Packet: r = readPacket(s, o); break;
    case Kind::Gantt: r = readGantt(s, o); break;
    case Kind::Timeline: r = readTimeline(s, o); break;
    case Kind::Journey: r = readJourney(s, o); break;
    case Kind::Kanban: r = readKanban(s, o); break;
    case Kind::Unknown: r = textCard(s, o); break;
    }
    r.kind = kind;
    // What the text said before the kind (front matter, directives) comes first
    QList<Diagnostic> all = s.diagnostics;
    all << r.diagnostics;
    std::stable_sort(all.begin(), all.end(), [](const Diagnostic &a, const Diagnostic &b) { return a.line < b.line; });
    r.diagnostics = all;
    if (r.title.isEmpty()) r.title = s.title;
    if (r.summary.isEmpty()) r.summary = summaryOf(r.items);
    // Never a runaway drawing
    if (r.items.size() > 4000) {
        r.items = r.items.mid(0, 4000);
        r.diagnostics << Diagnostic{1, 0, 0, false, QObject::tr("Only the first 4000 shapes are drawn.")};
    }
    return r;
}

QString templateText(Kind kind)
{
    switch (kind) {
    case Kind::Flowchart: return templateFlowchart();
    case Kind::Sequence: return templateSequence();
    case Kind::Class: return templateClass();
    case Kind::State: return templateState();
    case Kind::ER: return templateER();
    case Kind::Mindmap: return templateMindmap();
    case Kind::Requirement: return templateRequirement();
    case Kind::C4: return templateC4();
    case Kind::Block: return templateBlock();
    case Kind::Architecture: return templateArchitecture();
    case Kind::Git: return templateGit();
    case Kind::ZenUML: return templateZenUML();
    case Kind::Pie: return templatePie();
    case Kind::Quadrant: return templateQuadrant();
    case Kind::XY: return templateXY();
    case Kind::Sankey: return templateSankey();
    case Kind::Radar: return templateRadar();
    case Kind::Treemap: return templateTreemap();
    case Kind::Packet: return templatePacket();
    case Kind::Gantt: return templateGantt();
    case Kind::Timeline: return templateTimeline();
    case Kind::Journey: return templateJourney();
    case Kind::Kanban: return templateKanban();
    case Kind::Unknown: break;
    }
    return {};
}
}
