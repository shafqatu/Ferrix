#include "inputsettings.h"

#include "shortcuts.h"
#include "wayfireini.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

#include <linux/input-event-codes.h>

namespace {
QString sessionPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/ferrix/session.json");
}

// evdev key codes and Wayfire's names for them
const QHash<int, QString> &keyNames()
{
    static const QHash<int, QString> names = [] {
        QHash<int, QString> n;
#define K(x) n.insert(KEY_##x, QStringLiteral("KEY_" #x));
        K(A) K(B) K(C) K(D) K(E) K(F) K(G) K(H) K(I) K(J) K(K) K(L) K(M) K(N) K(O) K(P) K(Q) K(R) K(S) K(T) K(U) K(V) K(W) K(X) K(Y) K(Z)
        K(1) K(2) K(3) K(4) K(5) K(6) K(7) K(8) K(9) K(0)
        K(F1) K(F2) K(F3) K(F4) K(F5) K(F6) K(F7) K(F8) K(F9) K(F10) K(F11) K(F12)
        K(LEFT) K(RIGHT) K(UP) K(DOWN) K(HOME) K(END) K(PAGEUP) K(PAGEDOWN) K(INSERT) K(DELETE)
        K(SPACE) K(TAB) K(ENTER) K(BACKSPACE) K(MINUS) K(EQUAL) K(LEFTBRACE) K(RIGHTBRACE) K(SEMICOLON)
        K(APOSTROPHE) K(GRAVE) K(BACKSLASH) K(COMMA) K(DOT) K(SLASH) K(SYSRQ) K(PAUSE)
        K(KP0) K(KP1) K(KP2) K(KP3) K(KP4) K(KP5) K(KP6) K(KP7) K(KP8) K(KP9) K(KPPLUS) K(KPMINUS) K(KPENTER)
#undef K
        return n;
    }();
    return names;
}

// How a key shows on a key cap
QString capFor(const QString &token)
{
    static const QHash<QString, QString> special{
        {"<super>", "Super"}, {"<ctrl>", "Ctrl"}, {"<alt>", "Alt"}, {"<shift>", "Shift"},
        {"KEY_LEFT", "←"}, {"KEY_RIGHT", "→"}, {"KEY_UP", "↑"}, {"KEY_DOWN", "↓"}, {"KEY_SPACE", "Space"}, {"KEY_TAB", "Tab"},
        {"KEY_ENTER", "Enter"}, {"KEY_BACKSPACE", "Backspace"}, {"KEY_DELETE", "Delete"}, {"KEY_INSERT", "Insert"},
        {"KEY_PAGEUP", "Page Up"}, {"KEY_PAGEDOWN", "Page Down"}, {"KEY_GRAVE", "`"}, {"KEY_MINUS", "-"}, {"KEY_EQUAL", "="},
        {"KEY_LEFTBRACE", "["}, {"KEY_RIGHTBRACE", "]"}, {"KEY_SEMICOLON", ";"}, {"KEY_APOSTROPHE", "'"}, {"KEY_BACKSLASH", "\\"},
        {"KEY_COMMA", ","}, {"KEY_DOT", "."}, {"KEY_SLASH", "/"}, {"KEY_SYSRQ", "Print"}, {"BTN_LEFT", "drag"}, {"BTN_RIGHT", "right-drag"},
        {"KEY_POWER", "Power"}};
    if (special.contains(token)) return special.value(token);
    if (token.startsWith(QLatin1String("KEY_KP"))) return QStringLiteral("Num ") + token.mid(6);
    if (token.startsWith(QLatin1String("KEY_"))) return token.mid(4);
    return token;
}

// Wayfire options that hold key bindings but aren't in the table, by section
// (so new keys that would clash with them are refused too)
bool isBindingOption(const QString &key, const QString &value)
{
    return value.contains(QLatin1String("KEY_")) || value.contains(QLatin1String("BTN_")) || value.startsWith(u'<');
}
}   // namespace

InputSettings::InputSettings(QObject *parent) : QObject(parent)
{
    load();
    readStartupLayout();
    // The shell writes the file as settings change (from here, or Quick settings)
    QDir().mkpath(QFileInfo(sessionPath()).path());
    m_watch.addPath(QFileInfo(sessionPath()).path());
    connect(&m_watch, &QFileSystemWatcher::directoryChanged, this, [this] { load(); emit changed(); });
    // A touchpad: udev marks it (/run/udev/data/c13:*)
    const QDir udev(QStringLiteral("/run/udev/data"));
    for (const QString &name : udev.entryList({QStringLiteral("c13:*")}, QDir::Files)) {
        QFile f(udev.filePath(name));
        if (f.open(QIODevice::ReadOnly) && f.readAll().contains("E:ID_INPUT_TOUCHPAD=1")) { m_touchpad = true; break; }
    }
}

void InputSettings::load()
{
    QFile f(sessionPath());
    const QJsonObject o = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
    m_options = o.value(QLatin1String("options")).toObject();
    m_shortcuts = o.value(QLatin1String("shortcuts")).toObject();
}

QString InputSettings::value(const QString &key) const
{
    return m_options.contains(key) ? m_options.value(key).toString() : WayfireIni::shipped(key);
}

QString InputSettings::callShell(const QString &method, const QVariantList &args)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface()->isServiceRegistered(QStringLiteral("org.ferrix.Shell"))) return QStringLiteral("no-shell");
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.ferrix.Shell"), QStringLiteral("/org/ferrix/Shell"),
                                                    QStringLiteral("org.ferrix.Shell"), method);
    m.setArguments(args);
    const QDBusMessage r = bus.call(m, QDBus::Block, 3000);
    if (r.type() == QDBusMessage::ErrorMessage) return r.errorMessage();
    return r.arguments().isEmpty() ? QString() : r.arguments().first().toString();
}

QString InputSettings::setOption(const QString &key, const QString &v)
{
    // Back to Ferrix's own value: no override at all
    const QString stored = v == WayfireIni::shipped(key) ? QString() : v;
    QString why = callShell(QStringLiteral("SetCompositorOption"), {key, stored});
    if (why == QLatin1String("no-shell")) {
        // No desktop running (a test on its own): keep it for the next login
        if (stored.isEmpty()) m_options.remove(key); else m_options.insert(key, stored);
        QFile in(sessionPath());
        QJsonObject o = in.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.readAll()).object() : QJsonObject();
        in.close();
        o.insert(QStringLiteral("options"), m_options);
        QSaveFile out(sessionPath());
        if (out.open(QIODevice::WriteOnly)) { out.write(QJsonDocument(o).toJson()); out.commit(); }
        why.clear();
    }
    load();
    emit changed();
    return why;
}

void InputSettings::set(const QString &name, const QVariant &v)
{
    static const QHash<QString, QString> keys{
        {"repeatDelay", "input/kb_repeat_delay"}, {"repeatRate", "input/kb_repeat_rate"}, {"numLock", "input/kb_numlock_default_state"},
        {"mouseSpeed", "input/mouse_cursor_speed"}, {"mouseNatural", "input/mouse_natural_scroll"}, {"leftHanded", "input/left_handed_mode"},
        {"cursorSize", "input/cursor_size"}, {"tapToClick", "input/tap_to_click"}, {"touchNatural", "input/natural_scroll"},
        {"typingOff", "input/disable_touchpad_while_typing"}, {"touchSpeed", "input/touchpad_cursor_speed"}};
    if (name == QLatin1String("twoFingerRightClick")) { setOption(QStringLiteral("input/click_method"), v.toBool() ? QStringLiteral("clickfinger") : QStringLiteral("button-areas")); return; }
    const QString key = keys.value(name);
    if (key.isEmpty()) return;
    QString s;
    switch (v.typeId()) {
    case QMetaType::Bool: s = v.toBool() ? QStringLiteral("true") : QStringLiteral("false"); break;
    case QMetaType::Double: case QMetaType::Float: s = QString::number(qBound(-1.0, v.toDouble(), 1.0), 'f', 2); break;
    default: s = QString::number(v.toInt()); break;
    }
    if (name == QLatin1String("repeatDelay")) s = QString::number(qBound(150, v.toInt(), 1000));
    if (name == QLatin1String("repeatRate")) s = QString::number(qBound(5, v.toInt(), 60));
    if (name == QLatin1String("cursorSize")) s = QString::number(QList<int>{24, 32, 48}.contains(v.toInt()) ? v.toInt() : 24);
    setOption(key, s);
}

// ---- layouts ----

QVariantList InputSettings::allLayouts() const
{
    static QVariantList list;
    if (!list.isEmpty()) return list;
    QFile f(QStringLiteral("/usr/share/X11/xkb/rules/evdev.lst"));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return list;
    bool inLayouts = false;
    QList<QPair<QString, QString>> found;
    for (const QByteArray &raw : f.readAll().split('\n')) {
        const QString line = QString::fromUtf8(raw);
        if (line.startsWith(u'!')) { inLayouts = line.trimmed() == QLatin1String("! layout"); continue; }
        if (!inLayouts || line.trimmed().isEmpty()) continue;
        const QString t = line.trimmed();
        const int sp = t.indexOf(u' ');
        if (sp > 0) found << qMakePair(t.left(sp), t.mid(sp).trimmed());
    }
    std::sort(found.begin(), found.end(), [](const auto &a, const auto &b) { return a.second.localeAwareCompare(b.second) < 0; });
    for (const auto &p : found) list << QVariantMap{{"value", p.first}, {"label", p.second}, {"sub", p.first}};
    return list;
}

QVariantList InputSettings::layouts() const
{
    QHash<QString, QString> names;
    for (const QVariant &v : allLayouts()) names.insert(v.toMap().value("value").toString(), v.toMap().value("label").toString());
    QVariantList out;
    for (const QString &code : value(QStringLiteral("input/xkb_layout")).split(u',', Qt::SkipEmptyParts))
        out << QVariantMap{{"code", code.trimmed()}, {"name", names.value(code.trimmed(), code.trimmed())}};
    return out;
}

void InputSettings::addLayout(const QString &code)
{
    QStringList codes = value(QStringLiteral("input/xkb_layout")).split(u',', Qt::SkipEmptyParts);
    static const QRegularExpression ok(QStringLiteral("^[a-z]{2,8}$"));
    if (!ok.match(code).hasMatch() || codes.contains(code) || codes.size() >= 4) return;
    codes << code;
    setOption(QStringLiteral("input/xkb_layout"), codes.join(u','));
    // Two or more: Alt+Shift switches between them
    QStringList opts = value(QStringLiteral("input/xkb_options")).split(u',', Qt::SkipEmptyParts);
    if (!opts.contains(QLatin1String("grp:alt_shift_toggle"))) {
        opts.removeIf([](const QString &o) { return o.startsWith(QLatin1String("grp:")); });
        opts << QStringLiteral("grp:alt_shift_toggle");
        setOption(QStringLiteral("input/xkb_options"), opts.join(u','));
    }
}

void InputSettings::removeLayout(const QString &code)
{
    QStringList codes = value(QStringLiteral("input/xkb_layout")).split(u',', Qt::SkipEmptyParts);
    if (codes.size() <= 1 || !codes.removeOne(code)) return;
    setOption(QStringLiteral("input/xkb_layout"), codes.join(u','));
    if (codes.size() == 1) {
        QStringList opts = value(QStringLiteral("input/xkb_options")).split(u',', Qt::SkipEmptyParts);
        opts.removeIf([](const QString &o) { return o.startsWith(QLatin1String("grp:")); });
        setOption(QStringLiteral("input/xkb_options"), opts.join(u','));
    }
}

// ---- shortcuts ----

QString InputSettings::shortcutValue(const QString &id) const
{
    const Shortcuts::Entry *e = Shortcuts::byId(id);
    if (!e) return {};
    if (*e->option) return value(QString::fromLatin1(e->option));
    return m_shortcuts.contains(id) ? m_shortcuts.value(id).toString() : QString::fromLatin1(e->keys);
}

QStringList InputSettings::labelsFor(const QString &binding) const
{
    QStringList out;
    for (const QString &tok : binding.section(u'|', 0, 0).split(u' ', Qt::SkipEmptyParts)) out << capFor(tok);
    return out;
}

QVariantList InputSettings::shortcutGroups() const
{
    static const QList<QPair<const char *, QString>> titles{
        {"apps", tr("APPS AND THE SCREEN")}, {"switching", tr("SWITCHING")}, {"windows", tr("WINDOWS")}, {"mouse", tr("WITH THE MOUSE")}};
    QVariantList groups;
    for (const auto &t : titles) {
        QVariantList items;
        for (const Shortcuts::Entry &e : Shortcuts::all()) {
            if (qstrcmp(e.group, t.first) != 0) continue;
            const QString id = QString::fromLatin1(e.id);
            const QString b = shortcutValue(id);
            const QStringList alts = b.split(u'|', Qt::SkipEmptyParts);
            QString also;
            if (alts.size() > 1) {
                QStringList caps;
                for (const QString &tok : alts.at(1).split(u' ', Qt::SkipEmptyParts)) caps << capFor(tok);
                also = tr("or %1").arg(caps.join(u'+'));
            }
            const QString shipped = *e.option ? WayfireIni::shipped(QString::fromLatin1(e.option)) : QString::fromLatin1(e.keys);
            items << QVariantMap{{"id", id}, {"what", tr(e.what)}, {"keys", b == QLatin1String("none") ? QStringList() : labelsFor(b)},
                                 {"also", also}, {"binding", b}, {"editable", e.editable}, {"changed", normalized(b) != normalized(shipped)}};
        }
        groups << QVariantMap{{"title", t.second}, {"items", items}};
    }
    return groups;
}

bool InputSettings::anyShortcutChanged() const
{
    for (const Shortcuts::Entry &e : Shortcuts::all()) {
        const QString id = QString::fromLatin1(e.id);
        const QString shipped = *e.option ? WayfireIni::shipped(QString::fromLatin1(e.option)) : QString::fromLatin1(e.keys);
        if (normalized(shortcutValue(id)) != normalized(shipped)) return true;
    }
    return false;
}

QString InputSettings::normalized(const QString &binding)
{
    // "<super> <shift> KEY_A" and "<shift> <super> KEY_A" are the same keys
    QStringList alts;
    for (const QString &alt : binding.split(u'|', Qt::SkipEmptyParts)) {
        QStringList toks = alt.split(u' ', Qt::SkipEmptyParts);
        std::sort(toks.begin(), toks.end());
        alts << toks.join(u' ');
    }
    return alts.join(u'|');
}

QString InputSettings::bindingFor(int nativeScanCode, int modifiers) const
{
    const QString key = keyNames().value(nativeScanCode - 8);   // XKB keycodes are evdev's plus 8
    if (key.isEmpty()) return {};
    QStringList parts;
    if (modifiers & Qt::MetaModifier) parts << QStringLiteral("<super>");
    if (modifiers & Qt::ControlModifier) parts << QStringLiteral("<ctrl>");
    if (modifiers & Qt::AltModifier) parts << QStringLiteral("<alt>");
    if (modifiers & Qt::ShiftModifier) parts << QStringLiteral("<shift>");
    parts << key;
    return parts.join(u' ');
}

QString InputSettings::setShortcut(const QString &id, const QString &binding)
{
    const Shortcuts::Entry *e = Shortcuts::byId(id);
    if (!e || !e->editable) return tr("This one can’t be changed.");
    // A letter on its own would stop that letter from typing
    if (!binding.contains(u'<') && !binding.startsWith(QLatin1String("KEY_F")))
        return tr("Use Super, Ctrl or Alt with it, or a function key: on its own it would stop typing.");
    const QString want = normalized(binding);
    // Already used by another of the desktop's shortcuts?
    for (const Shortcuts::Entry &o : Shortcuts::all()) {
        if (o.id == e->id) continue;
        for (const QString &alt : shortcutValue(QString::fromLatin1(o.id)).split(u'|', Qt::SkipEmptyParts))
            if (normalized(alt) == want) return tr("Already used for “%1”.").arg(tr(o.what));
    }
    // Or by one of Wayfire's own that isn't listed (quarters of the screen, …)
    const QHash<QString, QString> ini = WayfireIni::read();
    for (auto it = ini.begin(); it != ini.end(); ++it) {
        if (!isBindingOption(it.key(), it.value())) continue;
        bool listed = false;
        for (const Shortcuts::Entry &o : Shortcuts::all()) if (it.key() == QLatin1String(o.option)) listed = true;
        if (listed) continue;
        for (const QString &alt : value(it.key()).split(u'|', Qt::SkipEmptyParts))
            if (normalized(alt) == want) return tr("Already used by another of the desktop’s shortcuts.");
    }
    const QString why = callShell(QStringLiteral("SetShortcut"), {id, binding});
    load();
    emit changed();
    return why == QLatin1String("no-shell") ? tr("The desktop isn’t running, so shortcuts can’t change now.") : why;
}

void InputSettings::resetShortcuts()
{
    for (const Shortcuts::Entry &e : Shortcuts::all())
        if (e.editable) callShell(QStringLiteral("SetShortcut"), {QString::fromLatin1(e.id), QString()});
    load();
    emit changed();
}

void InputSettings::waitForKeys(bool on) { callShell(QStringLiteral("SuspendShortcuts"), {on}); }

// ---- the keyboard at start-up and on the login screen ----

void InputSettings::readStartupLayout()
{
    // localed's X11 layout: the login screen's keyboard, and (sealed Ferrix
    // on a disk) the start-up screen's, which ferrix-settings-helper keeps the same
    auto prop = [](const char *name) {
        QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.locale1"), QStringLiteral("/org/freedesktop/locale1"),
                                                        QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
        m << QStringLiteral("org.freedesktop.locale1") << QString::fromLatin1(name);
        const QDBusMessage r = QDBusConnection::systemBus().call(m, QDBus::Block, 3000);
        return r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty()
                   ? r.arguments().first().value<QDBusVariant>().variant().toString() : QString();
    };
    const QString layout = prop("X11Layout").section(u',', 0, 0).trimmed();
    m_startupLayout = layout.isEmpty() ? QStringLiteral("us") : layout;
    m_startupVariant = prop("X11Variant").section(u',', 0, 0).trimmed();
}

QString InputSettings::startupLayoutName() const
{
    for (const QVariant &v : allLayouts())
        if (v.toMap().value("value").toString() == m_startupLayout) return v.toMap().value("label").toString();
    return m_startupLayout;
}

void InputSettings::useAtStartup(const QString &code)
{
    static const QRegularExpression ok(QStringLiteral("^[a-z]{2,8}$"));
    if (m_startupBusy || !ok.match(code).hasMatch()) return;
    m_startupBusy = true;
    m_startupError.clear();
    emit changed();
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus st) {
        m_startupBusy = false;
        if (st != QProcess::NormalExit || code != 0) {
            const QStringList lines = QString::fromUtf8(p->readAllStandardError()).trimmed().split(u'\n');
            m_startupError = code == 126 || code == 127 ? tr("That needs an administrator’s password.")
                           : lines.isEmpty() || lines.last().isEmpty() ? tr("The keyboard at start-up wasn’t changed.") : lines.last();
        }
        p->deleteLater();
        readStartupLayout();
        emit changed();
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        m_startupBusy = false;
        m_startupError = tr("The keyboard at start-up wasn’t changed: pkexec isn’t there.");
        p->deleteLater();
        emit changed();
    });
    p->start(QStringLiteral("pkexec"), {QStringLiteral("/usr/libexec/ferrix/ferrix-settings-helper"), QStringLiteral("keyboard"), code});
}
