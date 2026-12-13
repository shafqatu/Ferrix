#include "askapp.h"
#include "opener.h"

#include <QClipboard>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJSEngine>
#include <QLocale>
#include <QMimeDatabase>
#include <QQmlEngine>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QUrl>

namespace {
// Kinds of text people hand over by name, besides what the MIME database calls text
const QStringList kTextSuffixes{
    "txt", "text", "md", "markdown", "rst", "org", "adoc", "tex", "log", "csv", "tsv", "json", "jsonl", "xml", "yaml", "yml", "toml",
    "ini", "conf", "cfg", "env", "properties", "sh", "bash", "zsh", "fish", "py", "js", "mjs", "ts", "tsx", "jsx", "c", "h", "cc",
    "cpp", "cxx", "hpp", "rs", "go", "java", "kt", "swift", "rb", "php", "pl", "lua", "r", "sql", "html", "htm", "css", "scss",
    "qml", "cmake", "mk", "diff", "patch", "srt", "vtt", "desktop", "service"};
const QStringList kTextTypes{"application/json", "application/xml", "application/x-yaml", "application/toml", "application/x-shellscript",
                             "application/javascript", "application/x-desktop", "application/sql", "application/x-subrip"};

QString pathOf(const QString &pathOrUrl)
{
    if (pathOrUrl.startsWith(QLatin1String("file:"))) return QUrl(pathOrUrl).toLocalFile();
    return pathOrUrl;
}

// Where a file is, in the words Files uses: "Documents", "home", or the folder's path
QString folderWords(const QFileInfo &fi)
{
    const QString home = QDir::homePath();
    const QString dir = fi.absolutePath();
    if (dir == home) return QObject::tr("home");
    if (dir.startsWith(home + u'/')) return dir.mid(home.size() + 1);
    return dir;
}

// Text: what the MIME database calls text, or a suffix people use for text
bool looksLikeText(const QFileInfo &fi)
{
    static const QMimeDatabase db;
    const QMimeType t = db.mimeTypeForFile(fi);
    if (t.inherits(QStringLiteral("text/plain"))) return true;
    for (const QString &k : kTextTypes)
        if (t.inherits(k)) return true;
    return kTextSuffixes.contains(fi.suffix().toLower());
}

// Cut text to `room` characters, at the end of a line when one is near
QString cutTo(const QString &text, int room, bool *cut)
{
    *cut = text.size() > room;
    if (!*cut) return text;
    const int nl = text.lastIndexOf(u'\n', room);
    return text.left(nl > room * 4 / 5 ? nl : room);
}

QString shellCall(const QString &method, const QVariantList &args)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface()->isServiceRegistered(QStringLiteral("org.ferrix.Shell")))
        return QObject::tr("The Ferrix desktop isn’t running here, so the setting can’t change now. Control Panel has it too.");
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.ferrix.Shell"), QStringLiteral("/org/ferrix/Shell"),
                                                    QStringLiteral("org.ferrix.Shell"), method);
    m.setArguments(args);
    const QDBusMessage r = bus.call(m, QDBus::Block, 4000);
    if (r.type() == QDBusMessage::ErrorMessage) return QObject::tr("The desktop didn’t take the change: %1").arg(r.errorMessage());
    // Some of the shell's setters answer with why not ("" when done)
    if (!r.arguments().isEmpty() && r.arguments().first().typeId() == QMetaType::QString) return r.arguments().first().toString();
    return {};
}
}   // namespace

AskApp::AskApp(QObject *parent) : QObject(parent) {}

AskApp *AskApp::instance()
{
    static AskApp *app = new AskApp;
    return app;
}

AskApp *AskApp::create(QQmlEngine *, QJSEngine *)
{
    AskApp *app = instance();
    QJSEngine::setObjectOwnership(app, QJSEngine::CppOwnership);
    return app;
}

void AskApp::setFromApp(const QString &name)
{
    const QString n = name.simplified().left(60);
    if (n == m_fromApp) return;
    m_fromApp = n;
    emit fromAppChanged();
}

QVariantMap AskApp::peekFile(const QString &pathOrUrl) const
{
    const QFileInfo fi(pathOf(pathOrUrl));
    QVariantMap out{{"name", fi.fileName()}, {"bytes", double(fi.size())}, {"folder", folderWords(fi)}, {"why", QString()}};
    if (fi.isDir()) out.insert("why", tr("%1 is a folder. Ask Professor takes one text file at a time.").arg(fi.fileName()));
    else if (!fi.isFile() || !fi.isReadable()) out.insert("why", tr("%1 can’t be read.").arg(fi.fileName()));
    else if (fi.size() > kFileLimit) out.insert("why", tr("%1 is %2. Ask Professor takes text files up to 1 MB.").arg(fi.fileName(), bytes(fi.size())));
    else if (!looksLikeText(fi))
        out.insert("why", tr("%1 isn’t a text file. Ask Professor reads text, Markdown and code; for a PDF or a picture, copy the words you need and paste them here.")
                              .arg(fi.fileName()));
    return out;
}

QVariantMap AskApp::readFile(const QString &pathOrUrl, int room) const
{
    const QString path = pathOf(pathOrUrl);
    QVariantMap out = peekFile(path);
    const QFileInfo fi(path);
    out.insert("ok", false);
    out.insert("kind", QStringLiteral("file"));
    out.insert("label", fi.fileName());
    if (!out.value("why").toString().isEmpty()) return out;
    if (room <= 0) {
        out.insert("why", tr("There’s no room for more: the assistant can read about %1 characters at once. Take something back first.")
                              .arg(QLocale().toString(kHandLimit)));
        return out;
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        out.insert("why", tr("%1 can’t be read.").arg(fi.fileName()));
        return out;
    }
    const QByteArray data = f.read(kFileLimit + 1);
    if (data.size() > kFileLimit) {
        out.insert("why", tr("%1 is bigger than 1 MB.").arg(fi.fileName()));
        return out;
    }
    if (data.contains('\0')) {
        out.insert("why", tr("%1 isn’t plain text inside, though its name says so.").arg(fi.fileName()));
        return out;
    }
    QStringDecoder utf8(QStringDecoder::Utf8);
    QString text = utf8(data);
    if (utf8.hasError()) text = QString::fromLatin1(data);   // older text files
    if (text.trimmed().isEmpty()) {
        out.insert("why", tr("%1 is empty.").arg(fi.fileName()));
        return out;
    }
    bool cut = false;
    text = cutTo(text, room, &cut);
    out.insert("ok", true);
    out.insert("text", text);
    out.insert("size", int(text.size()));
    out.insert("cut", cut);
    return out;
}

QVariantMap AskApp::selection(int room) const
{
    QClipboard *cb = QGuiApplication::clipboard();
    QString text, from;
    if (cb->supportsSelection()) {
        text = cb->text(QClipboard::Selection);
        from = QStringLiteral("selection");
    }
    if (text.trimmed().isEmpty()) {
        text = cb->text(QClipboard::Clipboard);
        from = QStringLiteral("clipboard");
    }
    text = text.trimmed();
    QVariantMap out{{"ok", false}, {"kind", QStringLiteral("text")}, {"from", from}};
    if (text.isEmpty()) {
        out.insert("why", tr("Nothing is selected, and nothing was copied. Select some text first, then press Super+Shift+Space."));
        return out;
    }
    bool cut = false;
    text = cutTo(text, qMax(0, room), &cut);
    out.insert("ok", !text.isEmpty());
    out.insert("text", text);
    out.insert("size", int(text.size()));
    out.insert("cut", cut);
    out.insert("label", from == QLatin1String("selection") ? (m_fromApp.isEmpty() ? tr("Selected text") : tr("Selected in %1").arg(m_fromApp))
                                                           : tr("Copied text"));
    return out;
}

QVariantList AskApp::findFiles() const
{
    QList<QFileInfo> found;
    const QStringList roots{QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
                            QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),
                            QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)};
    QSet<QString> seen;
    for (const QString &root : roots) {
        if (root.isEmpty() || root == QDir::homePath() || seen.contains(root)) continue;
        seen.insert(root);
        QStringList dirs{root};
        for (const QFileInfo &d : QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) dirs << d.filePath();
        for (const QString &dir : std::as_const(dirs))
            for (const QFileInfo &fi : QDir(dir).entryInfoList(QDir::Files | QDir::NoSymLinks))
                if (fi.size() > 0 && fi.size() <= kFileLimit && looksLikeText(fi)) found << fi;
    }
    std::sort(found.begin(), found.end(), [](const QFileInfo &a, const QFileInfo &b) { return a.lastModified() > b.lastModified(); });
    QVariantList out;
    for (const QFileInfo &fi : std::as_const(found)) {
        if (out.size() >= 40) break;
        out << QVariantMap{{"path", fi.absoluteFilePath()}, {"name", fi.fileName()}, {"folder", folderWords(fi)},
                           {"bytes", double(fi.size())}, {"when", fi.lastModified().toSecsSinceEpoch()}};
    }
    return out;
}

bool AskApp::openPage(const QString &id) const
{
    static const QRegularExpression ok(QStringLiteral("^[a-z][a-z0-9-]{0,30}$"));
    if (!ok.match(id).hasMatch()) return false;
    return ferrix::launchApp(QStringLiteral("org.ferrix.ControlPanel"), {QStringLiteral("--page"), id});
}

bool AskApp::openApp(const QString &id) const
{
    if (id.isEmpty() || id.contains(u'/')) return false;
    return ferrix::launchApp(id);
}

QString AskApp::applySetting(const QString &key, const QString &value) const
{
    const bool on = value == QLatin1String("on");
    const bool onOff = value == QLatin1String("on") || value == QLatin1String("off");
    if (key == QLatin1String("theme")) {
        static const QStringList themes{"Frosted", "Glass", "Gel", "Unix Classic", "Gray Classic", "Mono"};
        if (!themes.contains(value)) return tr("That isn’t one of Ferrix’s themes.");
        return shellCall(QStringLiteral("SetTheme"), {value});
    }
    if (key == QLatin1String("dockPosition")) {
        if (value != QLatin1String("bottom") && value != QLatin1String("left") && value != QLatin1String("right")) return tr("The dock sits at the bottom, left or right.");
        return shellCall(QStringLiteral("SetDockPosition"), {value});
    }
    if (key == QLatin1String("topBarSize")) {
        const QString size = value.toLower();
        if (size != QLatin1String("compact") && size != QLatin1String("standard") && size != QLatin1String("large")) return tr("The top bar is Compact, Standard or Large.");
        return shellCall(QStringLiteral("SetTopBar"), {QStringLiteral("size"), size});
    }
    if (!onOff) return tr("That isn’t a choice for this setting.");
    if (key == QLatin1String("dark")) return shellCall(QStringLiteral("SetDark"), {on});
    if (key == QLatin1String("nightLight")) return shellCall(QStringLiteral("SetNightLight"), {on});
    if (key == QLatin1String("reduceMotion")) return shellCall(QStringLiteral("SetReduceMotion"), {on});
    // Accessibility › Reduce transparency (everything solid)
    if (key == QLatin1String("reduceTransparency"))
        return shellCall(QStringLiteral("SetPref"), {QStringLiteral("a11y.solid"), on ? QStringLiteral("true") : QStringLiteral("false")});
    if (key == QLatin1String("doNotDisturb"))
        return shellCall(QStringLiteral("SetNotificationSetting"), {QStringLiteral("doNotDisturb"), on ? QStringLiteral("on") : QStringLiteral("off")});
    return tr("Ask Professor can’t change that setting.");
}

QString AskApp::chars(int n) const
{
    return n == 1 ? tr("1 character") : tr("%1 characters").arg(QLocale().toString(n));
}

QString AskApp::bytes(double n) const
{
    if (n >= 1e6) return QStringLiteral("%1 MB").arg(QString::number(n / 1e6, 'f', 1));
    if (n >= 1e3) return QStringLiteral("%1 KB").arg(qMax(1, qRound(n / 1e3)));
    return n == 1 ? tr("1 byte") : tr("%1 bytes").arg(qRound(n));
}

void AskApp::handle(const QStringList &args)
{
    QVariantMap what{{"question", QString()}, {"selection", false}, {"history", false}, {"stop", false}};
    QStringList words;
    bool rest = false;
    for (int i = 0; i < args.size(); ++i) {
        const QString &a = args.at(i);
        if (rest) { words << a; continue; }
        if (a == QLatin1String("--")) rest = true;
        else if (a == QLatin1String("--selection")) what.insert("selection", true);
        else if (a == QLatin1String("--history")) what.insert("history", true);
        else if (a == QLatin1String("--stop")) what.insert("stop", true);
        else if (a == QLatin1String("--from") && i + 1 < args.size()) setFromApp(args.at(++i));
        else words << a;
    }
    what.insert("question", words.join(u' ').trimmed());
    emit request(what);
}
