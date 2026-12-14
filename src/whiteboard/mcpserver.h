#pragma once
// Whiteboard for AI apps, from the command line (aitools.h has the tools).
//
//   Whiteboard --mcp [--board FILE] [--client NAME]
//       An MCP server on stdin and stdout (JSON-RPC, a message a line), as AI
//       apps start it: Claude Desktop, Claude Code, Codex, Kiro, Cursor, VS Code,
//       LM Studio (local Llama, Qwen… models), Gemini CLI, Goose… Connect to AI…
//       adds it to them. With Whiteboard open it changes the board in the window
//       (aibridge.h: the person sees it and can stop it); otherwise it opens the
//       board file (--board, or the one last open), changes it and saves it.
//   Whiteboard --ai-call TOOL [--args JSON] [--board FILE]
//       One tool, its answer as JSON on stdout: for scripts, and for AI apps that
//       call programs rather than MCP servers.
//   Whiteboard --ai-schema
//       The tools as JSON function definitions ({"tools": [{"type": "function",
//       "function": {name, description, parameters}}], "instructions"}), the shape
//       OpenAI's, Ollama's and llama.cpp's function calling take.
//   Whiteboard --ai-skills FOLDER
//       The Agent Skills (FOLDER/whiteboard-…/SKILL.md), for apps that read them.
//
// No network: the window is reached on a local socket only this account can
// open, and an organization can turn it all off (policy.h, AllowAI).
#include <QCommandLineOption>
#include <QList>

class QCommandLineParser;

namespace Wb::Mcp
{
// Before the QGuiApplication: these run with no window (and on the Mac no Dock icon)
void prepare(int argc, char **argv);
QList<QCommandLineOption> options();
// After parsing: runs what was asked and gives the exit code; -1 when none of these was asked
int runIfAsked(const QCommandLineParser &parser);
// The server itself, on the given streams (the tests drive it with files)
int serve(const QString &board, const QString &client, FILE *in, FILE *out);
}
