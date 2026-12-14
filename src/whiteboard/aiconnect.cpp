#include "aiconnect.h"

#include "aitools.h"
#include "policy.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace Wb
{
namespace
{
enum class Format { Json, VsCode, ClaudeCode, Toml };

struct App {
    const char *id;
    const char *name;
    Format format;
    QString config;                 // its MCP servers' file
    QString skills;                 // where it reads Agent Skills (empty: it doesn't, from files)
    QStringList bundles;            // Mac apps
    QStringList programs;           // on the PATH
    QStringList folders;            // its own settings folders: it's been used here
    bool onLinux = true;            // there is a Linux version
    const char *note = nullptr;
};

QString home() { return QDir::homePath(); }

QList<App> knownApps()
{
    const QString h = home();
#ifdef Q_OS_MACOS
    const QString support = h + QStringLiteral("/Library/Application Support");
    const QString code = support + QStringLiteral("/Code/User/mcp.json");
#else
    const QString config = qEnvironmentVariable("XDG_CONFIG_HOME", h + QStringLiteral("/.config"));
    const QString support = config;
    const QString code = config + QStringLiteral("/Code/User/mcp.json");
#endif
    return {
        {"claude", "Claude", Format::Json, support + "/Claude/claude_desktop_config.json", {}, {"Claude.app"}, {}, {support + "/Claude"}, false,
         QT_TRANSLATE_NOOP("Ai", "Quit and reopen Claude to use it. Its know-how comes with the server.")},
        {"claude-code", "Claude Code", Format::ClaudeCode, h + "/.claude.json", h + "/.claude/skills", {}, {"claude"}, {h + "/.claude"}, true,
         QT_TRANSLATE_NOOP("Ai", "Start a new Claude Code session to use it.")},
        {"codex", "Codex", Format::Toml, h + "/.codex/config.toml", h + "/.agents/skills", {"Codex.app"}, {"codex"}, {h + "/.codex"}, true,
         QT_TRANSLATE_NOOP("Ai", "Start a new Codex session to use it.")},
        {"kiro", "Kiro", Format::Json, h + "/.kiro/settings/mcp.json", h + "/.kiro/skills", {"Kiro.app"}, {"kiro", "kiro-cli"}, {h + "/.kiro"}, true, nullptr},
        {"cursor", "Cursor", Format::Json, h + "/.cursor/mcp.json", {}, {"Cursor.app"}, {"cursor"}, {h + "/.cursor"}, true, nullptr},
        {"vscode", "VS Code", Format::VsCode, code, {}, {"Visual Studio Code.app"}, {"code"}, {QFileInfo(code).absolutePath()}, true,
         QT_TRANSLATE_NOOP("Ai", "In Copilot Chat's agent mode.")},
        {"windsurf", "Windsurf", Format::Json, h + "/.codeium/windsurf/mcp_config.json", {}, {"Windsurf.app"}, {"windsurf"}, {h + "/.codeium/windsurf"}, true, nullptr},
        {"lmstudio", "LM Studio", Format::Json, h + "/.lmstudio/mcp.json", {}, {"LM Studio.app"}, {"lms"}, {h + "/.lmstudio"}, true,
         QT_TRANSLATE_NOOP("Ai", "Local models (Llama, Qwen, Gemma…): pick one that can use tools.")},
        {"gemini", "Gemini CLI", Format::Json, h + "/.gemini/settings.json", {}, {}, {"gemini"}, {h + "/.gemini"}, true, nullptr},
    };
}

bool onlyHome() { return qEnvironmentVariableIntValue("WB_AI_ONLY_HOME") > 0; }   // (the tests: nothing outside their HOME)

bool found(const App &a)
{
    for (const QString &f : a.folders)
        if (QFileInfo(f).isDir()) return true;
    if (QFileInfo::exists(a.config)) return true;
    if (onlyHome()) return false;
#ifdef Q_OS_MACOS
    for (const QString &b : a.bundles)
        if (QFileInfo(QStringLiteral("/Applications/") + b).isDir() || QFileInfo(home() + QStringLiteral("/Applications/") + b).isDir()) return true;
#endif
    const QStringList extra{home() + "/.local/bin", home() + "/.claude/local", "/opt/homebrew/bin", "/usr/local/bin", home() + "/.npm-global/bin"};
    for (const QString &p : a.programs)
        if (!QStandardPaths::findExecutable(p).isEmpty() || !QStandardPaths::findExecutable(p, extra).isEmpty()) return true;
    return false;
}

QString readAll(const QString &path, bool *ok)
{
    QFile f(path);
    *ok = true;
    if (!f.exists()) return {};
    if (!f.open(QIODevice::ReadOnly)) {
        *ok = false;
        return {};
    }
    return QString::fromUtf8(f.readAll());
}

bool writeAll(const QString &path, const QByteArray &data, QString *error)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly) && f.write(data) >= 0 && f.commit()) return true;
    *error = QCoreApplication::translate("Ai", "%1 can't be written: %2").arg(path, f.errorString());
    return false;
}

QString serversKey(Format f) { return f == Format::VsCode ? QStringLiteral("servers") : QStringLiteral("mcpServers"); }

QJsonObject entry(const App &a, const QString &command)
{
    QJsonObject o{{"command", command}, {"args", QJsonArray{"--mcp", "--client", QString::fromLatin1(a.name)}}};
    if (a.format == Format::VsCode || a.format == Format::ClaudeCode) o.insert("type", "stdio");
    return o;
}

// TOML: Codex's [mcp_servers.whiteboard] table, and any of its own sub-tables
static const QRegularExpression kTomlHead(QStringLiteral("^\\s*\\[\\s*mcp_servers\\s*\\.\\s*(?:whiteboard|\"whiteboard\")\\s*(?:\\]|\\.)"));

QString tomlWithout(const QString &text)
{
    QStringList out;
    bool inside = false;
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        if (line.trimmed().startsWith(QLatin1Char('['))) inside = kTomlHead.match(line).hasMatch();
        if (!inside) out << line;
    }
    while (out.size() > 1 && out.last().trimmed().isEmpty() && out[out.size() - 2].trimmed().isEmpty()) out.removeLast();
    return out.join(QLatin1Char('\n'));
}

QString tomlString(const QString &s)
{
    QString e = s;
    e.replace(QLatin1Char('\\'), QStringLiteral("\\\\")).replace(QLatin1Char('"'), QStringLiteral("\\\""));
    return QLatin1Char('"') + e + QLatin1Char('"');
}

bool added(const App &a)
{
    bool ok;
    const QString text = readAll(a.config, &ok);
    if (text.isEmpty()) return false;
    if (a.format == Format::Toml) {
        for (const QString &line : text.split(QLatin1Char('\n')))
            if (kTomlHead.match(line).hasMatch()) return true;
        return false;
    }
    return QJsonDocument::fromJson(text.toUtf8()).object().value(serversKey(a.format)).toObject().contains("whiteboard");
}

bool skillsThere(const App &a)
{
    if (a.skills.isEmpty()) return false;
    for (const Ai::Skill &s : Ai::skills())
        if (!QFileInfo::exists(a.skills + QLatin1Char('/') + s.name + QStringLiteral("/SKILL.md"))) return false;
    return true;
}

const App *appOf(const QList<App> &apps, const QString &id)
{
    for (const App &a : apps)
        if (id == QLatin1String(a.id)) return &a;
    return nullptr;
}
}

AiConnect::AiConnect(QObject *parent) : QObject(parent)
{
    connect(Policy::instance(), &Policy::changed, this, &AiConnect::appsChanged);
}

bool AiConnect::allowed() const { return Policy::instance()->allowAI(); }

QString AiConnect::command() const
{
    const QString given = qEnvironmentVariable("WB_AI_COMMAND");
    return given.isEmpty() ? QCoreApplication::applicationFilePath() : given;
}

void AiConnect::refresh()
{
    QVariantList list, missing;
    for (const App &a : knownApps()) {
#ifndef Q_OS_MACOS
        if (!a.onLinux) continue;
#endif
        const bool f = found(a);
        const QVariantMap m{{"id", QString::fromLatin1(a.id)},
                            {"name", QString::fromLatin1(a.name)},
                            {"found", f},
                            {"added", added(a)},
                            {"skills", skillsThere(a)},
                            {"takesSkills", !a.skills.isEmpty()},
                            {"note", a.note ? QCoreApplication::translate("Ai", a.note) : QString()},
                            {"where", QDir::toNativeSeparators(a.config).replace(home(), QStringLiteral("~"))}};
        (f ? list : missing) << m;
    }
    m_apps = list + missing;
    emit appsChanged();
}

QString AiConnect::add(const QString &id)
{
    if (!allowed()) return tr("Your organization has turned off AI apps' access to Whiteboard.");
    const QList<App> apps = knownApps();
    const App *a = appOf(apps, id);
    if (!a) return tr("Whiteboard doesn't know that app.");
    bool ok;
    const QString text = readAll(a->config, &ok);
    if (!ok) return tr("%1 can't be read.").arg(a->config);
    QString error;
    if (a->format == Format::Toml) {
        QString t = tomlWithout(text);
        if (!t.isEmpty() && !t.endsWith(QLatin1Char('\n'))) t += QLatin1Char('\n');
        if (!t.trimmed().isEmpty()) t += QLatin1Char('\n');
        t += QStringLiteral("[mcp_servers.whiteboard]\ncommand = %1\nargs = [\"--mcp\", \"--client\", %2]\n")
                 .arg(tomlString(command()), tomlString(QString::fromLatin1(a->name)));
        if (!writeAll(a->config, t.toUtf8(), &error)) return error;
    } else {
        QJsonParseError perr;
        QJsonObject root;
        if (!text.trimmed().isEmpty()) {
            const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8(), &perr);
            if (!doc.isObject())
                return tr("%1 has something Whiteboard can't read safely (comments, or a mistake), so it was left as it is. "
                          "Add Whiteboard there by hand: Other app… has the lines.").arg(a->config);
            root = doc.object();
        }
        QJsonObject servers = root.value(serversKey(a->format)).toObject();
        servers.insert("whiteboard", entry(*a, command()));
        root.insert(serversKey(a->format), servers);
        if (!writeAll(a->config, QJsonDocument(root).toJson(QJsonDocument::Indented), &error)) return error;
    }
    if (!a->skills.isEmpty()) {
        for (const Ai::Skill &s : Ai::skills())
            if (!writeAll(a->skills + QLatin1Char('/') + s.name + QStringLiteral("/SKILL.md"), Ai::skillFile(s).toUtf8(), &error)) return error;
    }
    refresh();
    return {};
}

QString AiConnect::remove(const QString &id)
{
    const QList<App> apps = knownApps();
    const App *a = appOf(apps, id);
    if (!a) return tr("Whiteboard doesn't know that app.");
    bool ok;
    const QString text = readAll(a->config, &ok);
    if (!ok) return tr("%1 can't be read.").arg(a->config);
    QString error;
    if (!text.isEmpty()) {
        if (a->format == Format::Toml) {
            const QString t = tomlWithout(text);
            if (t != text && !writeAll(a->config, t.toUtf8(), &error)) return error;
        } else {
            const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8());
            if (!doc.isObject()) return tr("%1 has something Whiteboard can't read safely, so it was left as it is.").arg(a->config);
            QJsonObject root = doc.object();
            QJsonObject servers = root.value(serversKey(a->format)).toObject();
            if (servers.contains("whiteboard")) {
                servers.remove("whiteboard");
                root.insert(serversKey(a->format), servers);
                if (!writeAll(a->config, QJsonDocument(root).toJson(QJsonDocument::Indented), &error)) return error;
            }
        }
    }
    // Only the skill files Whiteboard wrote, and their folders if nothing else is in them
    if (!a->skills.isEmpty()) {
        for (const Ai::Skill &s : Ai::skills()) {
            const QString dir = a->skills + QLatin1Char('/') + s.name;
            QFile::remove(dir + QStringLiteral("/SKILL.md"));
            QDir().rmdir(dir);
        }
    }
    refresh();
    return {};
}

QVariantMap AiConnect::snippets() const
{
    const QJsonObject server{{"command", command()}, {"args", QJsonArray{"--mcp", "--client", "My AI app"}}};
    const QString mcp = QString::fromUtf8(QJsonDocument(QJsonObject{{"mcpServers", QJsonObject{{"whiteboard", server}}}}).toJson(QJsonDocument::Indented));
    const QString toml = QStringLiteral("[mcp_servers.whiteboard]\ncommand = %1\nargs = [\"--mcp\"]\n").arg(tomlString(command()));
    QString quoted = command();
    if (quoted.contains(QLatin1Char(' '))) quoted = QLatin1Char('"') + quoted + QLatin1Char('"');
    return {{"mcp", mcp.trimmed()},
            {"toml", toml.trimmed()},
            {"command", quoted + QStringLiteral(" --mcp")},
            {"schema", quoted + QStringLiteral(" --ai-schema")},
            {"call", quoted + QStringLiteral(" --ai-call add_shape --args '{\"shape\":\"rectangle\",\"text\":\"Hello\"}'")}};
}

void AiConnect::copy(const QString &text) const
{
    if (QClipboard *c = QGuiApplication::clipboard()) c->setText(text);
}
}
