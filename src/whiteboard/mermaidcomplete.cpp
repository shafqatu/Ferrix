#include "mermaidcomplete.h"

#include <QCoreApplication>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

#include <algorithm>

namespace Wb::MermaidComplete
{
namespace
{
#define N(s) QT_TRANSLATE_NOOP("MermaidComplete", s)
QString tr(const char *s) { return QCoreApplication::translate("MermaidComplete", s); }

// In an insert: § is where the caret goes, a new line keeps the line's indent
// and a tab is one more step in
constexpr QChar kCaret = QChar(0x00A7);

struct Word {
    const char *label;
    const char *insert;
    const char *detail;
    const char *kind = "keyword";
};

struct KindWord {
    const char *word;
    const char *detail;
    const char *family;
};

const QList<KindWord> &kindWords()
{
    static const QList<KindWord> k = {
        {"flowchart", N("boxes and arrows"), "flowchart"},
        {"graph", N("boxes and arrows (the older word)"), "flowchart"},
        {"sequenceDiagram", N("messages between participants"), "sequence"},
        {"classDiagram", N("classes and how they relate"), "class"},
        {"stateDiagram-v2", N("states and the moves between them"), "state"},
        {"erDiagram", N("entities and their relationships"), "er"},
        {"gantt", N("a plan over time"), "gantt"},
        {"pie", N("a pie chart"), "pie"},
        {"mindmap", N("a mind map"), "mindmap"},
        {"timeline", N("events in order"), "timeline"},
        {"journey", N("a user journey"), "journey"},
        {"gitGraph", N("branches and commits"), "git"},
        {"quadrantChart", N("four quadrants"), "quadrant"},
        {"xychart-beta", N("bars and lines"), "xy"},
        {"requirementDiagram", N("requirements"), "requirement"},
        {"C4Context", N("C4: the system in its context"), "c4"},
        {"block-beta", N("blocks in columns"), "block"},
        {"architecture-beta", N("services and groups"), "architecture"},
        {"sankey-beta", N("flows from one to another"), "sankey"},
        {"radar-beta", N("a radar chart"), "radar"},
        {"treemap-beta", N("a treemap"), "treemap"},
        {"packet-beta", N("a packet's fields"), "packet"},
        {"kanban", N("a kanban board"), "kanban"},
    };
    return k;
}

QString familyOf(const QString &word)
{
    for (const KindWord &k : kindWords())
        if (word == QLatin1String(k.word)) return QString::fromLatin1(k.family);
    static const QHash<QString, QString> more = {
        {"flowchart-elk", "flowchart"}, {"stateDiagram", "state"}, {"classDiagram-v2", "class"},
        {"C4Container", "c4"}, {"C4Component", "c4"}, {"C4Dynamic", "c4"}, {"C4Deployment", "c4"},
        {"xychart", "xy"}, {"block", "block"}, {"architecture", "architecture"}, {"sankey", "sankey"},
        {"radar", "radar"}, {"treemap", "treemap"}, {"packet", "packet"}, {"zenuml", "zenuml"},
    };
    return more.value(word);
}

const QList<Word> &directions()
{
    static const QList<Word> d = {
        {"TD", "TD", N("top down"), "direction"},       {"LR", "LR", N("left to right"), "direction"},
        {"TB", "TB", N("top to bottom"), "direction"},  {"RL", "RL", N("right to left"), "direction"},
        {"BT", "BT", N("bottom to top"), "direction"},
    };
    return d;
}

// The words a line can start with, each kind its own
const QList<Word> &wordsOf(const QString &family)
{
    static const QHash<QString, QList<Word>> all = {
        {"flowchart", {
             {"subgraph", "subgraph §", N("a group of shapes")},
             {"subgraph … end", "subgraph §\n\t\nend", N("a group, closed"), "snippet"},
             {"direction", "direction §", N("inside a group")},
             {"classDef", "classDef § fill:#DBEAFE,stroke:#2563EB", N("a style to give shapes")},
             {"class", "class §", N("give shapes a style")},
             {"style", "style § fill:#FEF3C7", N("colour one shape")},
             {"linkStyle", "linkStyle § stroke:#DC2626", N("colour an arrow (by number)")},
             {"click", "click § \"https://\"", N("a link on a shape")},
             {"%%", "%% §", N("a comment")},
         }},
        {"sequence", {
             {"participant", "participant §", N("one taking part")},
             {"actor", "actor §", N("a person taking part")},
             {"autonumber", "autonumber", N("number the messages")},
             {"activate", "activate §", N("show it busy")},
             {"deactivate", "deactivate §", N("no longer busy")},
             {"Note right of", "Note right of §: ", N("a note beside one")},
             {"Note left of", "Note left of §: ", N("a note beside one")},
             {"Note over", "Note over §: ", N("a note over one or two")},
             {"loop … end", "loop §\n\t\nend", N("repeated"), "snippet"},
             {"alt … else … end", "alt §\n\t\nelse\n\t\nend", N("one or the other"), "snippet"},
             {"opt … end", "opt §\n\t\nend", N("only sometimes"), "snippet"},
             {"par … and … end", "par §\n\t\nand\n\t\nend", N("at the same time"), "snippet"},
             {"critical … end", "critical §\n\t\nend", N("must happen"), "snippet"},
             {"break … end", "break §\n\t\nend", N("stops the flow"), "snippet"},
             {"rect … end", "rect rgb(219, 234, 254)\n\t§\nend", N("a shaded part"), "snippet"},
             {"box … end", "box §\n\t\nend", N("participants in a box"), "snippet"},
             {"title", "title §", N("the diagram's title")},
             {"%%", "%% §", N("a comment")},
         }},
        {"class", {
             {"class", "class §", N("a class")},
             {"class … { }", "class § {\n\t\n}", N("a class and its members"), "snippet"},
             {"namespace … { }", "namespace § {\n\t\n}", N("classes together"), "snippet"},
             {"<<interface>>", "<<interface>> §", N("mark a class")},
             {"note", "note \"§\"", N("a note")},
             {"note for", "note for § \"\"", N("a note on a class")},
             {"direction", "direction §", N("which way it goes")},
             {"classDef", "classDef § fill:#DBEAFE", N("a style")},
             {"%%", "%% §", N("a comment")},
         }},
        {"state", {
             {"[*] -->", "[*] --> §", N("where it starts")},
             {"state", "state §", N("a state")},
             {"state … { }", "state § {\n\t\n}", N("a state with states in it"), "snippet"},
             {"<<choice>>", "state § <<choice>>", N("a choice"), "snippet"},
             {"<<fork>>", "state § <<fork>>", N("a fork"), "snippet"},
             {"<<join>>", "state § <<join>>", N("a join"), "snippet"},
             {"note right of", "note right of § : ", N("a note")},
             {"note left of", "note left of § : ", N("a note")},
             {"direction", "direction §", N("which way it goes")},
             {"--", "--", N("side by side (inside a state)")},
             {"%%", "%% §", N("a comment")},
         }},
        {"er", {
             {"entity { … }", "§ {\n\tstring name\n}", N("an entity and its fields"), "snippet"},
             {"%%", "%% §", N("a comment")},
         }},
        {"gantt", {
             {"title", "title §", N("the plan's title")},
             {"dateFormat", "dateFormat YYYY-MM-DD", N("how dates are written")},
             {"axisFormat", "axisFormat %d %b", N("how dates are shown")},
             {"section", "section §", N("a part of the plan")},
             {"task", "§ :t1, 2026-01-05, 5d", N("a task: name, id, start, length"), "snippet"},
             {"task after", "§ :t2, after t1, 3d", N("a task after another"), "snippet"},
             {"milestone", "§ :milestone, m1, 2026-02-01, 0d", N("a milestone"), "snippet"},
             {"excludes", "excludes weekends", N("days not worked")},
             {"todayMarker", "todayMarker off", N("today's line")},
             {"tickInterval", "tickInterval 1week", N("the axis's steps")},
         }},
        {"pie", {
             {"title", "title §", N("the chart's title")},
             {"showData", "showData", N("show the numbers")},
             {"slice", "\"§\" : 10", N("a slice and its value"), "snippet"},
         }},
        {"journey", {
             {"title", "title §", N("the journey's title")},
             {"section", "section §", N("a stage")},
             {"task", "§: 5: Me", N("a step, how it felt, who"), "snippet"},
         }},
        {"timeline", {
             {"title", "title §", N("the timeline's title")},
             {"section", "section §", N("a period")},
             {"event", "§ : an event", N("a time and what happened"), "snippet"},
         }},
        {"mindmap", {
             {"root", "root((§))", N("the middle"), "snippet"},
             {"::icon", "::icon(fa fa-§)", N("an icon on the one above")},
         }},
        {"git", {
             {"commit", "commit", N("a commit")},
             {"commit id", "commit id: \"§\"", N("a named commit")},
             {"commit tag", "commit tag: \"§\"", N("a tagged commit")},
             {"branch", "branch §", N("a new branch")},
             {"checkout", "checkout §", N("go to a branch")},
             {"merge", "merge §", N("merge a branch in")},
             {"cherry-pick", "cherry-pick id: \"§\"", N("take one commit")},
         }},
        {"quadrant", {
             {"title", "title §", N("the chart's title")},
             {"x-axis", "x-axis § --> ", N("low --> high")},
             {"y-axis", "y-axis § --> ", N("low --> high")},
             {"quadrant-1", "quadrant-1 §", N("top right")},
             {"quadrant-2", "quadrant-2 §", N("top left")},
             {"quadrant-3", "quadrant-3 §", N("bottom left")},
             {"quadrant-4", "quadrant-4 §", N("bottom right")},
             {"point", "§: [0.5, 0.5]", N("a point"), "snippet"},
         }},
        {"xy", {
             {"title", "title \"§\"", N("the chart's title")},
             {"x-axis", "x-axis [§]", N("the categories")},
             {"y-axis", "y-axis \"§\" 0 --> 100", N("the scale")},
             {"bar", "bar [§]", N("bars")},
             {"line", "line [§]", N("a line")},
         }},
        {"requirement", {
             {"requirement { … }", "requirement § {\n\tid: 1\n\ttext: \n\trisk: medium\n\tverifymethod: test\n}", N("a requirement"), "snippet"},
             {"element { … }", "element § {\n\ttype: \n}", N("what meets it"), "snippet"},
         }},
        {"c4", {
             {"title", "title §", N("the diagram's title")},
             {"Person", "Person(§, \"\", \"\")", N("a person"), "snippet"},
             {"System", "System(§, \"\", \"\")", N("a system"), "snippet"},
             {"System_Ext", "System_Ext(§, \"\", \"\")", N("someone else's system"), "snippet"},
             {"Container", "Container(§, \"\", \"\", \"\")", N("a container"), "snippet"},
             {"Rel", "Rel(§, , \"\")", N("a relationship"), "snippet"},
             {"Boundary { }", "Boundary(§, \"\") {\n\t\n}", N("a boundary"), "snippet"},
         }},
        {"block", {
             {"columns", "columns §", N("how many across")},
             {"block … end", "block:§\n\t\nend", N("a block of blocks"), "snippet"},
             {"space", "space", N("a gap")},
         }},
        {"architecture", {
             {"group", "group §(cloud)[]", N("a group"), "snippet"},
             {"service", "service §(server)[]", N("a service"), "snippet"},
             {"junction", "junction §", N("where edges meet")},
         }},
        {"sankey", {
             {"flow", "§,target,10", N("source, target, amount"), "snippet"},
         }},
        {"radar", {
             {"title", "title §", N("the chart's title")},
             {"axis", "axis §", N("the axes")},
             {"curve", "curve §{1, 2, 3}", N("a curve"), "snippet"},
         }},
        {"packet", {
             {"field", "0-15: \"§\"", N("bits and a name"), "snippet"},
         }},
        {"kanban", {
             {"column", "§[To do]", N("a column"), "snippet"},
             {"card", "\tid[§]", N("a card"), "snippet"},
         }},
    };
    static const QList<Word> none;
    const auto it = all.find(family);
    return it == all.end() ? none : *it;
}

const QList<Word> &flowArrows()
{
    static const QList<Word> a = {
        {"-->", "--> ", N("arrow"), "arrow"},
        {"---", "--- ", N("line"), "arrow"},
        {"-->|text|", "-->|§| ", N("arrow with words"), "arrow"},
        {"-.->", "-.-> ", N("dotted arrow"), "arrow"},
        {"==>", "==> ", N("thick arrow"), "arrow"},
        {"<-->", "<--> ", N("both ways"), "arrow"},
        {"--o", "--o ", N("round end"), "arrow"},
        {"--x", "--x ", N("cross end"), "arrow"},
        {"-.-", "-.- ", N("dotted line"), "arrow"},
        {"~~~", "~~~ ", N("unseen link (for layout)"), "arrow"},
    };
    return a;
}

const QList<Word> &sequenceArrows()
{
    static const QList<Word> a = {
        {"->>", "->>", N("message"), "arrow"},
        {"-->>", "-->>", N("reply (dotted)"), "arrow"},
        {"->", "->", N("line, no head"), "arrow"},
        {"-->", "-->", N("dotted line, no head"), "arrow"},
        {"-x", "-x", N("lost (cross)"), "arrow"},
        {"--x", "--x", N("lost, dotted"), "arrow"},
        {"-)", "-)", N("sent, not waited for"), "arrow"},
        {"--)", "--)", N("sent, dotted"), "arrow"},
        {"<<->>", "<<->>", N("both ways"), "arrow"},
    };
    return a;
}

const QList<Word> &classRelations()
{
    static const QList<Word> a = {
        {"<|--", "<|-- ", N("inherits"), "arrow"},
        {"*--", "*-- ", N("is made of (composition)"), "arrow"},
        {"o--", "o-- ", N("has (aggregation)"), "arrow"},
        {"-->", "--> ", N("uses (association)"), "arrow"},
        {"..>", "..> ", N("depends on"), "arrow"},
        {"..|>", "..|> ", N("implements"), "arrow"},
        {"--", "-- ", N("link"), "arrow"},
        {"..", ".. ", N("dashed link"), "arrow"},
    };
    return a;
}

const QList<Word> &erRelations()
{
    static const QList<Word> a = {
        {"||--o{", "||--o{ ", N("one to zero or more"), "arrow"},
        {"||--|{", "||--|{ ", N("one to one or more"), "arrow"},
        {"||--||", "||--|| ", N("one to exactly one"), "arrow"},
        {"|o--o|", "|o--o| ", N("zero or one to zero or one"), "arrow"},
        {"}o--o{", "}o--o{ ", N("many to many"), "arrow"},
        {"||..o{", "||..o{ ", N("one to many, not identifying"), "arrow"},
    };
    return a;
}

const QList<Word> &flowShapes()
{
    static const QList<Word> s = {
        {"[ ]", "[§]", N("rectangle"), "shape"},
        {"( )", "(§)", N("rounded"), "shape"},
        {"{ }", "{§}", N("decision"), "shape"},
        {"(( ))", "((§))", N("circle"), "shape"},
        {"([ ])", "([§])", N("stadium"), "shape"},
        {"[( )]", "[(§)]", N("database"), "shape"},
        {"[[ ]]", "[[§]]", N("subroutine"), "shape"},
        {"{{ }}", "{{§}}", N("hexagon"), "shape"},
        {"[/ /]", "[/§/]", N("input or output"), "shape"},
        {"[/ \\]", "[/§\\]", N("trapezoid"), "shape"},
        {"> ]", ">§]", N("flag"), "shape"},
        {"((( )))", "(((§)))", N("double circle"), "shape"},
    };
    return s;
}

bool wordChar(QChar c) { return c.isLetterOrNumber() || c == QLatin1Char('_'); }
bool isIdent(const QString &s)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z_][\\w]*$"));
    return re.match(s).hasMatch();
}

QString leadingSpace(const QString &line)
{
    int i = 0;
    while (i < line.size() && (line[i] == QLatin1Char(' ') || line[i] == QLatin1Char('\t'))) ++i;
    return line.left(i);
}

// Whether the caret, at the end of `before`, is inside words: quotes, a
// shape's text, an arrow's |label|, a comment
bool inWords(const QString &before, bool pipesAreWords = true)
{
    if (before.trimmed().startsWith(QLatin1String("%%"))) return true;
    bool quote = false;
    int depth = 0, pipes = 0;
    for (int i = 0; i < before.size(); ++i) {
        const QChar c = before[i];
        if (c == QLatin1Char('"')) quote = !quote;
        else if (quote) continue;
        else if (c == QLatin1Char('[') || c == QLatin1Char('(') || c == QLatin1Char('{')) ++depth;
        else if (c == QLatin1Char(']') || c == QLatin1Char(')') || c == QLatin1Char('}')) depth = std::max(0, depth - 1);
        else if (c == QLatin1Char('|') && depth == 0) ++pipes;
    }
    return quote || depth > 0 || (pipesAreWords && (pipes % 2) == 1);
}

struct Name {
    QString name;
    QString label;      // what it shows, when given
    int count = 0;
    int lastLine = -1;  // the last line (before the caret's) it's on
};

// The names a diagram uses so far, with how often and where last
QList<Name> namesIn(const QStringList &lines, int header, int caretLine, const QString &family)
{
    QHash<QString, Name> by;
    QStringList order;
    auto note = [&](const QString &raw, int line, const QString &label = QString()) {
        const QString n = raw.trimmed();
        if (n.isEmpty()) return;
        Name &e = by[n];
        if (e.name.isEmpty()) {
            e.name = n;
            order << n;
        }
        if (e.label.isEmpty() && !label.isEmpty()) e.label = label;
        if (line != caretLine) {
            ++e.count;
            if (line < caretLine) e.lastLine = std::max(e.lastLine, line);
        }
    };
    static const QSet<QString> flowWords = {"end", "subgraph", "direction", "classDef", "class", "style", "linkStyle",
                                            "click", "TD", "TB", "BT", "RL", "LR", "graph", "flowchart"};
    static const QRegularExpression shaped(QStringLiteral(
        "\\b([A-Za-z_]\\w*)\\s*(\\(\\(\\(|\\(\\(|\\[\\[|\\[\\(|\\(\\[|\\{\\{|\\[/|\\[\\\\|\\[|\\(|\\{|>)\"?([^\\]\\)\\}\"/\\\\]*)"));
    static const QRegularExpression inlineText(QStringLiteral("(--|==|-\\.)\\s+[^->=.|]+?\\s+(-->|==>|\\.->|---|-\\.-)"));
    static const QRegularExpression brackets(QStringLiteral("\"[^\"]*\"|\\|[^|]*\\||\\(\\([^)]*\\)\\)|\\[[^\\]]*\\]|\\([^)]*\\)|\\{[^}]*\\}|(?<=\\w)>[^\\]]*\\]"));
    static const QRegularExpression arrows(QStringLiteral("<?(?:-{2,}[>ox]?|={2,}[>]?|-\\.+-[>]?|~{3,})|&|;|:::\\w+"));
    static const QRegularExpression seqMessage(QStringLiteral(
        "^\\s*([^\\s\\-+>:,]+)\\s*(?:<<)?-{1,2}(?:>>|>|x|\\))\\s*[+-]?\\s*([^\\s:,]+)\\s*:"));
    static const QRegularExpression seqDeclare(QStringLiteral("^\\s*(?:participant|actor)\\s+(\\S+)(?:\\s+as\\s+(.+))?$"));
    static const QRegularExpression classRel(QStringLiteral(
        "^\\s*([A-Za-z_]\\w*)\\s*(?:\"[^\"]*\"\\s*)?(?:<\\|--|\\*--|o--|-->|<--|--\\*|--o|--\\|>|\\.\\.>|<\\.\\.|\\.\\.\\|>|<\\|\\.\\.|--|\\.\\.)\\s*(?:\"[^\"]*\"\\s*)?([A-Za-z_]\\w*)"));
    static const QRegularExpression classDecl(QStringLiteral("^\\s*class\\s+([A-Za-z_]\\w*)"));
    static const QRegularExpression classMember(QStringLiteral("^\\s*([A-Za-z_]\\w*)\\s*:"));
    static const QRegularExpression stateMove(QStringLiteral("^\\s*(\\[\\*\\]|[\\w]+)\\s*-->\\s*(\\[\\*\\]|[\\w]+)"));
    static const QRegularExpression stateDecl(QStringLiteral("^\\s*state\\s+(?:\"([^\"]*)\"\\s+as\\s+)?(\\w+)"));
    static const QRegularExpression erRel(QStringLiteral("^\\s*([A-Za-z][\\w-]*)\\s+\\S*(?:--|\\.\\.)\\S*\\s+([A-Za-z][\\w-]*)"));
    static const QRegularExpression erEntity(QStringLiteral("^\\s*([A-Za-z][\\w-]*)\\s*\\{"));
    static const QRegularExpression gitBranch(QStringLiteral("^\\s*branch\\s+([\\w./-]+)"));
    static const QRegularExpression named(QStringLiteral("^\\s*(?:requirement|element|functionalRequirement|performanceRequirement|"
                                                         "service|group|junction)\\s+([\\w-]+)"));
    static const QRegularExpression c4(QStringLiteral("^\\s*\\w+\\(\\s*([\\w-]+)\\s*,"));
    if (family == QLatin1String("git")) note(QStringLiteral("main"), -1);
    for (int i = header + 1; i < lines.size(); ++i) {
        QString line = lines[i];
        const QString t = line.trimmed();
        if (t.isEmpty() || t.startsWith(QLatin1String("%%"))) continue;
        if (family == QLatin1String("flowchart")) {
            const QString first = t.section(QLatin1Char(' '), 0, 0);
            if (first == QLatin1String("classDef") || first == QLatin1String("style") || first == QLatin1String("linkStyle")
                || first == QLatin1String("click") || first == QLatin1String("class") || first == QLatin1String("direction"))
                continue;
            if (first == QLatin1String("subgraph")) {
                const QString id = t.section(QLatin1Char(' '), 1, 1).section(QLatin1Char('['), 0, 0);
                if (isIdent(id)) note(id, i);
                continue;
            }
            QRegularExpressionMatchIterator it = shaped.globalMatch(line);
            QHash<QString, QString> labels;
            while (it.hasNext()) {
                const QRegularExpressionMatch m = it.next();
                if (!labels.contains(m.captured(1))) labels.insert(m.captured(1), m.captured(3).trimmed());
            }
            line.replace(inlineText, QStringLiteral(" --> "));
            line.replace(brackets, QStringLiteral(" "));
            line.replace(arrows, QStringLiteral(" "));
            for (const QString &w : line.split(QLatin1Char(' '), Qt::SkipEmptyParts))
                if (isIdent(w) && !flowWords.contains(w)) note(w, i, labels.value(w));
        } else if (family == QLatin1String("sequence")) {
            QRegularExpressionMatch m = seqDeclare.match(t);
            if (m.hasMatch()) {
                note(m.captured(1), i, m.captured(2).trimmed());
                continue;
            }
            m = seqMessage.match(line);
            if (m.hasMatch()) {
                note(m.captured(1), i);
                note(m.captured(2), i);
            }
        } else if (family == QLatin1String("class")) {
            QRegularExpressionMatch m = classDecl.match(line);
            if (m.hasMatch()) note(m.captured(1), i);
            else if ((m = classRel.match(line)).hasMatch()) {
                note(m.captured(1), i);
                note(m.captured(2), i);
            } else if ((m = classMember.match(line)).hasMatch()) note(m.captured(1), i);
        } else if (family == QLatin1String("state")) {
            QRegularExpressionMatch m = stateMove.match(line);
            if (m.hasMatch()) {
                note(m.captured(1), i);
                note(m.captured(2), i);
            } else if ((m = stateDecl.match(line)).hasMatch()) note(m.captured(2), i, m.captured(1));
        } else if (family == QLatin1String("er")) {
            QRegularExpressionMatch m = erRel.match(line);
            if (m.hasMatch()) {
                note(m.captured(1), i);
                note(m.captured(2), i);
            } else if ((m = erEntity.match(line)).hasMatch()) note(m.captured(1), i);
        } else if (family == QLatin1String("git")) {
            const QRegularExpressionMatch m = gitBranch.match(line);
            if (m.hasMatch()) note(m.captured(1), i);
        } else if (family == QLatin1String("c4")) {
            const QRegularExpressionMatch m = c4.match(line);
            if (m.hasMatch() && !t.startsWith(QLatin1String("Rel"))) note(m.captured(1), i);
        } else {
            const QRegularExpressionMatch m = named.match(line);
            if (m.hasMatch()) note(m.captured(1), i);
        }
    }
    QList<Name> out;
    for (const QString &n : order) out << by.value(n);
    return out;
}

// Blocks still open at the caret's line: what closes them and how far in
// their opening line was
struct Open {
    QString indent;
};

QList<Open> openBlocks(const QStringList &lines, int header, int caretLine, const QString &family)
{
    QList<Open> stack;
    static const QSet<QString> seqOpen = {"loop", "alt", "opt", "par", "critical", "break", "rect", "box"};
    for (int i = header + 1; i < caretLine && i < lines.size(); ++i) {
        const QString t = lines[i].trimmed();
        const QString first = t.section(QLatin1Char(' '), 0, 0).section(QLatin1Char(':'), 0, 0);
        bool opens = false;
        if (family == QLatin1String("flowchart")) opens = first == QLatin1String("subgraph");
        else if (family == QLatin1String("sequence")) opens = seqOpen.contains(first);
        else if (family == QLatin1String("block")) opens = t.startsWith(QLatin1String("block:"));
        if (opens) stack << Open{leadingSpace(lines[i])};
        else if (t == QLatin1String("end") && !stack.isEmpty()) stack.removeLast();
    }
    return stack;
}

Item itemOf(const Word &w, const QString &indent)
{
    Item it;
    it.label = QString::fromUtf8(w.label);
    it.detail = tr(w.detail);
    it.kind = QString::fromLatin1(w.kind);
    QString ins = QString::fromUtf8(w.insert);
    ins.replace(QLatin1String("\n"), QLatin1String("\n") + indent);
    ins.replace(QLatin1Char('\t'), QLatin1String("  "));
    it.caret = int(ins.indexOf(kCaret));
    ins.remove(kCaret);
    it.insert = ins;
    return it;
}
}

int fuzzy(const QString &typed, const QString &candidate)
{
    if (typed.isEmpty()) return 1;
    const QString t = typed.toLower(), c = candidate.toLower();
    if (c == t) return 1000;
    if (c.startsWith(t)) return 800 - int(c.size());
    int score = 0, ti = 0, last = -2;
    for (int i = 0; i < c.size() && ti < t.size(); ++i) {
        if (c[i] != t[ti]) continue;
        int s = 10;
        if (i == 0) s += 30;
        else if (!candidate[i - 1].isLetterOrNumber() || (candidate[i].isUpper() && candidate[i - 1].isLower())) s += 25;
        if (last == i - 1) s += 15;
        score += s;
        last = i;
        ++ti;
    }
    if (ti < t.size()) return -1;
    if (c.contains(t)) score += 100;
    return score - int(c.size() - t.size());
}

Result complete(const QString &text, int position, bool forced, int most)
{
    Result r;
    position = std::clamp(position, 0, int(text.size()));
    const int lineStart = position > 0 ? int(text.lastIndexOf(QLatin1Char('\n'), position - 1)) + 1 : 0;
    const QString before = text.mid(lineStart, position - lineStart);
    const QString indent = leadingSpace(before);
    r.from = r.to = position;

    // The lines, the one the caret's on, and the line naming the kind
    const QStringList lines = text.split(QLatin1Char('\n'));
    const int caretLine = int(text.left(lineStart).count(QLatin1Char('\n')));
    int header = -1;
    bool front = false;
    for (int i = 0; i < lines.size(); ++i) {
        const QString t = lines[i].trimmed();
        if (t == QLatin1String("---")) { front = !front; continue; }
        if (front || t.isEmpty() || t.startsWith(QLatin1String("%%"))) continue;
        header = i;
        break;
    }
    // The word being typed (letters, digits, _; a hyphen inside one counts on
    // the kind's line and for words like x-axis)
    int w = int(before.size());
    while (w > 0 && wordChar(before[w - 1])) --w;
    int hw = w;
    while (hw > 1 && before[hw - 1] == QLatin1Char('-') && before[hw - 2].isLetterOrNumber()) {
        --hw;
        while (hw > 0 && wordChar(before[hw - 1])) --hw;
    }

    QList<Item> items;
    auto add = [&](Item it, int score) {
        it.score = score;
        items << it;
    };
    auto finish = [&]() {
        std::stable_sort(items.begin(), items.end(), [](const Item &a, const Item &b) { return a.score > b.score; });
        QSet<QString> seen;
        const QString typed = text.mid(r.from, r.to - r.from);
        for (const Item &it : std::as_const(items)) {
            if (seen.contains(it.label)) continue;
            if (it.insert == typed && it.caret < 0) continue;    // (already there)
            seen.insert(it.label);
            r.items << it;
            if (r.items.size() >= most) break;
        }
        return r;
    };

    // ---- the kind of diagram ----
    if (header < 0 || caretLine < header || (caretLine == header && !before.mid(indent.size()).contains(QLatin1Char(' ')))) {
        if (inWords(before) || (caretLine == header && before.trimmed().isEmpty() && !forced)) return r;
        const QString typed = before.mid(hw);
        if (typed.isEmpty() && !forced) return r;
        if (before.left(hw).trimmed().size()) return r;
        r.from = lineStart + hw;
        r.context = QStringLiteral("kind");
        for (const KindWord &k : kindWords()) {
            const int f = fuzzy(typed, QString::fromLatin1(k.word));
            if (f < 0) continue;
            Item it;
            it.label = QString::fromLatin1(k.word);
            const bool turns = QLatin1String(k.family) == QLatin1String("flowchart");
            it.insert = it.label + (turns ? QStringLiteral(" ") : QString());
            it.detail = tr(k.detail);
            it.kind = QStringLiteral("kind");
            add(it, f);
        }
        return finish();
    }

    const QString family = familyOf(lines[header].trimmed().section(QLatin1Char(' '), 0, 0));
    const QString typed = before.mid(w);
    const QString lead = before.left(w);

    // ---- a direction ----
    static const QRegularExpression dirRe(QStringLiteral("^\\s*(?:flowchart|graph|flowchart-elk|direction)\\s+(\\w*)$"));
    if (dirRe.match(before).hasMatch()) {
        r.from = lineStart + w;
        r.context = QStringLiteral("direction");
        for (const Word &d : directions()) {
            const QString label = QString::fromLatin1(d.label);
            if (label.startsWith(typed, Qt::CaseInsensitive)) add(itemOf(d, indent), 100 - int(directions().size()));
        }
        return finish();
    }
    if (caretLine == header) return r;

    // ---- a shape, its brackets typed after a name: the caret goes between them ----
    if (family == QLatin1String("flowchart")) {
        static const QRegularExpression open(QStringLiteral("(?:^|[\\s&>|-])([A-Za-z_]\\w*)(\\({1,3}|\\[[\\[\\(/\\\\]?|\\{\\{?|>|\\(\\[)$"));
        const QRegularExpressionMatch m = open.match(before);
        if (m.hasMatch() && !inWords(before.left(before.size() - m.capturedLength(2)))) {
            const QString opened = m.captured(2);
            r.from = position - int(opened.size());
            r.context = QStringLiteral("shape");
            for (int k = 0; k < flowShapes().size(); ++k) {
                const Word &s = flowShapes()[k];
                const QString ins = QString::fromUtf8(s.insert);
                if (!ins.startsWith(opened)) continue;
                // (the shape whose opening is just what's typed, first)
                add(itemOf(s, indent), 500 - k - (ins.indexOf(kCaret) != opened.size() ? 50 : 0));
            }
            return finish();
        }
    }
    {
        QString plain = before;
        static const QRegularExpression erLink(QStringLiteral("[|}][|o](?:--|\\.\\.)[|o][|{]"));
        if (family == QLatin1String("er")) plain.replace(erLink, QStringLiteral("--"));    // (its braces aren't brackets)
        if (inWords(plain, family == QLatin1String("flowchart"))) return r;
    }
    // A message's words, a task's dates: no suggestions after the colon
    if ((family == QLatin1String("sequence") || family == QLatin1String("gantt") || family == QLatin1String("pie")
         || family == QLatin1String("journey") || family == QLatin1String("timeline"))
        && before.contains(QLatin1Char(':')))
        return r;

    const QList<Name> names = namesIn(lines, header, caretLine, family);
    // The name before the arrow on this line (least likely after it)
    auto rankNames = [&](const QString &typedName, const QString &source, bool withStart) {
        for (const Name &n : names) {
            // (a name starts as typed, or what it says holds it: a new name isn't taken for an old one)
            const bool starts = typedName.isEmpty() || n.name.startsWith(typedName.front(), Qt::CaseInsensitive);
            const int f = starts ? fuzzy(typedName, n.name) : -1;
            const int g = n.label.isEmpty() || !n.label.contains(typedName, Qt::CaseInsensitive) ? -1 : fuzzy(typedName, n.label) - 40;
            const int best = std::max(f, g);
            if (best < 0) continue;
            Item it;
            it.label = n.name;
            it.insert = n.name;
            it.detail = n.label.isEmpty() ? QString() : n.label;
            it.kind = QStringLiteral("name");
            int score = best + 12 * std::min(n.count, 5);
            if (n.lastLine >= 0) score += std::max(0, 40 - 4 * (caretLine - n.lastLine));
            if (n.name == source) score -= 300;
            add(it, score);
        }
        if (withStart && fuzzy(typedName, QStringLiteral("[*]")) >= 0) {
            Item it;
            it.label = it.insert = QStringLiteral("[*]");
            it.detail = tr(N("start or end"));
            it.kind = QStringLiteral("name");
            add(it, 60);
        }
    };

    // ---- after an arrow: who it goes to ----
    struct Target {
        const char *family;
        const char *pattern;
    };
    static const QList<Target> targets = {
        {"flowchart", "(?:^|\\s|[\\]\\)\\}>\\w])(?:<?-{2,}[>ox]?|<?={2,}>?|-\\.+->?|~{3,})\\s*(?:\\|[^|]*\\|)?\\s*([A-Za-z_]\\w*)?$"},
        {"flowchart", "&\\s*([A-Za-z_]\\w*)?$"},
        {"sequence", "(?:<<)?-{1,2}(?:>>|>|x|\\))[+-]?\\s*(\\w*)$"},
        {"sequence", "^\\s*(?:Note\\s+(?:left of|right of|over)|activate|deactivate|destroy)\\s+(?:\\w+\\s*,\\s*)?(\\w*)$"},
        {"class", "^\\s*[A-Za-z_]\\w*\\s*(?:\"[^\"]*\"\\s*)?(?:<\\|--|\\*--|o--|-->|<--|--\\*|--o|--\\|>|\\.\\.>|<\\.\\.|\\.\\.\\|>|<\\|\\.\\.|--|\\.\\.)\\s+(?:\"[^\"]*\"\\s*)?(\\w*)$"},
        {"class", "^\\s*(?:note for|cssClass|class)\\s+\"?(\\w*)$"},
        {"state", "-->\\s*(\\[?\\*?\\]?|\\w*)$"},
        {"state", "^\\s*note (?:left|right) of\\s+(\\w*)$"},
        {"er", "[|}][|o](?:--|\\.\\.)[|o][|{]\\s+([\\w-]*)$"},
        {"git", "^\\s*(?:checkout|merge|switch)\\s+([\\w./-]*)$"},
        {"c4", "^\\s*Rel\\w*\\(\\s*(?:[\\w-]+\\s*,\\s*)?([\\w-]*)$"},
    };
    for (const Target &tg : targets) {
        if (family != QLatin1String(tg.family)) continue;
        const QRegularExpression re(QString::fromLatin1(tg.pattern));
        const QRegularExpressionMatch m = re.match(before);
        if (!m.hasMatch()) continue;
        const QString got = m.captured(1);
        r.from = position - int(got.size());
        r.context = QStringLiteral("target");
        static const QRegularExpression sourceRe(QStringLiteral("^\\s*([A-Za-z_][\\w-]*|\\[\\*\\])"));
        const QString source = sourceRe.match(before).captured(1);
        rankNames(got, source, family == QLatin1String("state"));
        return finish();
    }

    // ---- an arrow being typed after a name ----
    {
        int a = int(before.size());
        static const QString arrowChars = QStringLiteral("-=.<>~");
        while (a > 0 && arrowChars.contains(before[a - 1])) --a;
        const QString run = before.mid(a);
        const QString pre = before.left(a).trimmed();
        const bool afterNode = !pre.isEmpty() && (wordChar(pre.back()) || QStringLiteral("])}").contains(pre.back()));
        const QList<Word> *arrows = family == QLatin1String("flowchart") ? &flowArrows()
                                  : family == QLatin1String("sequence") ? &sequenceArrows()
                                  : family == QLatin1String("class") ? &classRelations()
                                  : nullptr;
        if (!run.isEmpty() && afterNode && arrows && !pre.contains(QLatin1String("-->"))) {
            r.from = lineStart + a;
            r.context = QStringLiteral("arrow");
            for (int k = 0; k < arrows->size(); ++k) {
                const Word &x = arrows->at(k);
                const QString label = QString::fromUtf8(x.label);
                if (!label.startsWith(run)) continue;
                add(itemOf(x, indent), 500 - k);
            }
            if (!items.isEmpty()) return finish();
        }
    }

    // ---- a class's or entity's relationships, after its name and a space ----
    if (family == QLatin1String("class") || family == QLatin1String("er")) {
        static const QRegularExpression rel(QStringLiteral("^\\s*([A-Za-z_][\\w-]*)\\s+([<*o.\\-|}{]*)$"));
        const QRegularExpressionMatch m = rel.match(before);
        static const QSet<QString> notNames = {"class", "namespace", "note", "direction", "classDef", "style", "cssClass"};
        if (m.hasMatch() && !notNames.contains(m.captured(1)) && (forced || !m.captured(2).isEmpty())) {
            const QString run = m.captured(2);
            r.from = position - int(run.size());
            r.context = QStringLiteral("relation");
            const QList<Word> &rels = family == QLatin1String("class") ? classRelations() : erRelations();
            for (int k = 0; k < rels.size(); ++k) {
                const QString label = QString::fromUtf8(rels[k].label);
                if (!run.isEmpty() && !label.startsWith(run)) continue;
                add(itemOf(rels[k], indent), 500 - k);
            }
            return finish();
        }
    }

    // ---- words of more than one ("Note right of"), as far as they're typed ----
    {
        const QString whole = before.mid(indent.size());
        if (whole.contains(QLatin1Char(' ')) && !whole.contains(QLatin1Char(':'))) {
            for (const Word &k : wordsOf(family)) {
                const QString label = QString::fromUtf8(k.label);
                if (label.contains(QLatin1Char(' ')) && label.startsWith(whole, Qt::CaseInsensitive) && label.size() > whole.size())
                    add(itemOf(k, indent), 600 - int(label.size()));
            }
            if (!items.isEmpty()) {
                r.from = lineStart + int(indent.size());
                r.context = QStringLiteral("line");
                return finish();
            }
        }
    }

    // ---- the first word of a line ----
    const bool lineStartWord = lead.trimmed().isEmpty() || before.left(hw).trimmed().isEmpty();
    const QString typedHy = before.mid(hw);
    if (lineStartWord && (!typed.isEmpty() || forced)) {
        r.context = QStringLiteral("line");
        const bool hyphened = hw < w && before.left(hw).trimmed().isEmpty();
        const QString word = hyphened ? typedHy : typed;
        r.from = lineStart + (hyphened ? hw : w);
        // The end a block is waiting for, first
        const QList<Open> open = openBlocks(lines, header, caretLine, family);
        if (!open.isEmpty() && fuzzy(word, QStringLiteral("end")) >= 0) {
            Item it;
            it.label = QStringLiteral("end");
            it.insert = open.last().indent + QStringLiteral("end");
            it.detail = tr(N("closes the block above"));
            it.kind = QStringLiteral("end");
            add(it, 2000);
            r.from = lineStart;      // (and lines up with its opening)
        }
        for (const Word &k : wordsOf(family)) {
            const QString label = QString::fromUtf8(k.label);
            int f = fuzzy(word, label);
            if (f < 0) continue;
            add(itemOf(k, indent), f + 20);
        }
        if (family == QLatin1String("flowchart") || family == QLatin1String("sequence") || family == QLatin1String("class")
            || family == QLatin1String("state") || family == QLatin1String("er")) {
            if (!word.isEmpty()) rankNames(word, QString(), family == QLatin1String("state"));
        }
        // The end item replaces from the line's start: so must the rest
        if (r.from == lineStart && !open.isEmpty()) {
            for (Item &it : items)
                if (it.kind != QLatin1String("end")) it.insert = before.left(hyphened ? hw : w) + it.insert,
                                                    it.caret = it.caret < 0 ? -1 : it.caret + int((hyphened ? hw : w));
        }
        return finish();
    }
    return r;
}
}
