#pragma once
// What an AI app can do to a board (Whiteboard › Connect to AI…): the tools it
// is given, forgiving about how it asks ("U1.Q", "the box that says Start",
// "nand3", "red"), and the know-how that goes with them. The same tools serve
//   the board open in Whiteboard   aibridge.h: over a local socket, with the bot's sign
//   a board file, Whiteboard shut  mcpserver.h: the file opened, changed and saved
//   a script                       Whiteboard --ai-call (JSON in, JSON out)
// Each call is one undo step, named for the app that made it ("Claude: added a
// NAND gate").
#include "element.h"
#include "mermaid.h"

#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QRectF>
#include <QString>

namespace Wb
{
class Board;

namespace Ai
{
struct Context {
    QString client = QStringLiteral("AI");   // the app's name, as the person sees it ("Claude", "Codex")
    bool live = false;                       // the board open in Whiteboard (else a file)
    QString file;                            // a file's path
    QRectF view;                             // live: the part of the board in sight (board pixels)
    QList<int> selection;                    // live: what the person has selected
    Element style;                           // the look new things take
    Mermaid::Options mermaid;
    // What the call did, for the bot's sign and the undo step
    QList<int> touched;
    QString step;                            // "added a NAND gate"
    QList<int> show;                         // live: select these and bring them into sight
    int showPage = -1;                       // live: go to this page
};

struct Reply {
    QJsonObject result;     // the answer, as JSON
    QString error;          // what went wrong (said so the AI can put it right)
    QImage image;           // view_board: the picture
    bool changes = false;   // it changed the board (one undo step; saved, for a file)
};

// The tools: [{name, title, description, inputSchema, annotations}] (MCP's shape)
QJsonArray tools();
bool changesBoard(const QString &tool);
// Whether the caller wraps the call in one undo step of its own (Board::begin…commit; undo takes steps back instead)
bool ownStep(const QString &tool);
Reply call(Board &board, const QString &tool, const QJsonObject &args, Context &ctx);

// The know-how: the server's instructions, a guide by topic, and the Agent Skills
QString instructions();
QString guide(const QString &topic);
QStringList guideTopics();
struct Skill {
    QString name;           // whiteboard-circuits
    QString title;
    QString description;
    QString body;           // markdown
};
QList<Skill> skills();
QString skillFile(const Skill &s);           // SKILL.md: front matter, then the body

// For any AI that calls functions (OpenAI's, Llama's and others' function calling)
QJsonObject functionSchema();
}
}
