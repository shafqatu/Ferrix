#include "book.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QUrl>

#include <algorithm>

namespace
{
constexpr int kMaxChapters = 500;
constexpr int kMaxDepth = 3;
constexpr qint64 kMaxSummary = 1024 * 1024;

QString tr(const char *s) { return QCoreApplication::translate("Book", s); }

bool skipFolder(const QString &name)
{
    static const QSet<QString> skip{QStringLiteral("node_modules"), QStringLiteral("target"), QStringLiteral("build"),
                                    QStringLiteral("book"), QStringLiteral("_book"), QStringLiteral("site"),
                                    QStringLiteral("vendor"), QStringLiteral("dist")};
    return name.startsWith('.') || skip.contains(name);
}

// Markdown files under a folder, at most kMaxDepth folders down, as paths relative to it
QStringList markdownFiles(const QString &root)
{
    QStringList out;
    QList<QPair<QString, int>> dirs{{QString(), 0}};
    while (!dirs.isEmpty() && out.size() < 2000) {
        const auto [rel, depth] = dirs.takeFirst();
        QDir d(rel.isEmpty() ? root : root + "/" + rel);
        const auto entries = d.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable, QDir::Name);
        for (const QFileInfo &fi : entries) {
            const QString r = rel.isEmpty() ? fi.fileName() : rel + "/" + fi.fileName();
            if (fi.isSymLink()) continue;
            if (fi.isDir()) {
                if (depth + 1 < kMaxDepth && !skipFolder(fi.fileName())) dirs << qMakePair(r, depth + 1);
            } else if (Book::isMarkdown(fi.fileName()) && !fi.fileName().startsWith('.')) {
                out << r;
            }
        }
    }
    return out;
}

// "2-setup" before "10-more": numbers by their value, the rest A to Z
// (QCollator's number order needs ICU and a real locale, which aren't always there)
bool naturalLess(const QString &a, const QString &b)
{
    qsizetype i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (a.at(i).isDigit() && b.at(j).isDigit()) {
            qsizetype i2 = i, j2 = j;
            while (i2 < a.size() && a.at(i2).isDigit()) ++i2;
            while (j2 < b.size() && b.at(j2).isDigit()) ++j2;
            QString na = a.mid(i, i2 - i), nb = b.mid(j, j2 - j);
            while (na.size() > 1 && na.startsWith('0')) na.remove(0, 1);
            while (nb.size() > 1 && nb.startsWith('0')) nb.remove(0, 1);
            if (na.size() != nb.size()) return na.size() < nb.size();
            if (na != nb) return na < nb;
            i = i2;
            j = j2;
            continue;
        }
        const int c = QString::localeAwareCompare(a.at(i).toLower(), b.at(j).toLower());
        if (c != 0) return c < 0;
        ++i;
        ++j;
    }
    if ((a.size() - i) != (b.size() - j)) return (a.size() - i) < (b.size() - j);
    return a < b;
}

bool isFront(const QString &name)
{
    const QString base = QFileInfo(name).completeBaseName().toLower();
    return base == "readme" || base == "index";
}

QString readHead(const QString &path, qint64 most)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.read(most));
}

// A link's target in SUMMARY.md: <with spaces>, %20, a #section left off
QString linkTarget(QString target)
{
    target = target.trimmed();
    if (target.startsWith('<') && target.endsWith('>')) target = target.mid(1, target.size() - 2);
    else {
        const qsizetype sp = target.indexOf(' ');   // [x](file.md "title")
        if (sp > 0) target = target.left(sp);
    }
    const qsizetype hash = target.indexOf('#');
    if (hash >= 0) target = target.left(hash);
    return QUrl::fromPercentEncoding(target.toUtf8());
}

struct Line
{
    QString text;
    int indent = 0;       // leading spaces (a tab counts 4)
    bool item = false;    // "- [Title](file)" or "1. [Title](file)"
};

Line lineOf(const QString &raw)
{
    Line l;
    l.text = raw;
    int i = 0;
    while (i < raw.size() && (raw.at(i) == ' ' || raw.at(i) == '\t')) {
        l.indent += raw.at(i) == '\t' ? 4 : 1;
        ++i;
    }
    static const QRegularExpression itemRe(QStringLiteral("^\\s*(?:[-*+]|\\d{1,9}[.)])\\s+\\["));
    l.item = itemRe.match(raw).hasMatch();
    return l;
}

QStringList splitLines(const QString &text, bool *crlf)
{
    *crlf = text.contains(QLatin1String("\r\n"));
    QStringList lines = text.split('\n');
    for (QString &l : lines) if (l.endsWith('\r')) l.chop(1);
    return lines;
}

QVariantMap failed(const QString &error) { return {{"ok", false}, {"error", error}}; }

QString summaryIn(const QString &folder)
{
    for (const QString &dir : {folder, folder + QStringLiteral("/src")}) {
        const auto entries = QDir(dir).entryInfoList(QDir::Files | QDir::Readable);
        for (const QFileInfo &fi : entries)
            if (fi.fileName().compare(QLatin1String("SUMMARY.md"), Qt::CaseInsensitive) == 0) return fi.absoluteFilePath();
    }
    return {};
}

QString bookTitle(const QString &folder, const QString &summaryText)
{
    // mdBook's book.toml: title = "…"
    const QString toml = readHead(folder + QStringLiteral("/book.toml"), 64 * 1024);
    static const QRegularExpression titleRe(QStringLiteral("^\\s*title\\s*=\\s*\"([^\"]+)\""), QRegularExpression::MultilineOption);
    const auto m = titleRe.match(toml);
    if (m.hasMatch()) return m.captured(1).trimmed();
    static const QRegularExpression headRe(QStringLiteral("^#\\s+(.+?)\\s*#*\\s*$"), QRegularExpression::MultilineOption);
    const auto h = headRe.match(summaryText);
    if (h.hasMatch()) {
        const QString t = h.captured(1);
        const QString lower = t.toLower();
        if (lower != "summary" && lower != "contents" && lower != "table of contents") return t;
    }
    return QFileInfo(folder).fileName();
}

QString relativeLink(const QString &from, const QString &file)
{
    QString rel = QDir(from).relativeFilePath(file);
    if (rel.contains(' ') || rel.contains('(') || rel.contains(')')) rel = "<" + rel + ">";
    return rel;
}
}   // namespace

bool Book::isMarkdown(const QString &path)
{
    static const QRegularExpression re(QStringLiteral("\\.(md|markdown|mdown|mkd|mkdn)$"), QRegularExpression::CaseInsensitiveOption);
    return re.match(path).hasMatch();
}

QString Book::titleOf(const QString &path)
{
    const QString head = readHead(path, 16 * 1024);
    bool fence = false;
    for (const QString &raw : head.split('\n')) {
        const QString l = raw.trimmed();
        if (l.startsWith(QLatin1String("```")) || l.startsWith(QLatin1String("~~~"))) { fence = !fence; continue; }
        if (fence) continue;
        static const QRegularExpression h1(QStringLiteral("^#{1,2}\\s+(.+?)\\s*#*$"));
        const auto m = h1.match(l);
        if (m.hasMatch()) return m.captured(1).remove('*').remove('`').trimmed();
    }
    QString name = QFileInfo(path).completeBaseName();
    name.replace('-', ' ').replace('_', ' ');
    return name.simplified();
}

QVariantMap Book::read(const QString &folderIn)
{
    const QString folder = QDir::cleanPath(QFileInfo(folderIn).absoluteFilePath());
    if (!QFileInfo(folder).isDir()) return failed(tr("“%1” isn't a folder.").arg(QFileInfo(folder).fileName()));
    const QString summary = summaryIn(folder);
    QVariantList chapters;
    QSet<QString> listed;
    QString title;
    QString base = folder;

    if (!summary.isEmpty()) {
        base = QFileInfo(summary).absolutePath();
        QFile f(summary);
        if (!f.open(QIODevice::ReadOnly)) return failed(tr("SUMMARY.md couldn't be read."));
        const QString text = QString::fromUtf8(f.read(kMaxSummary));
        title = bookTitle(folder, text);
        bool crlf = false;
        const QStringList lines = splitLines(text, &crlf);
        static const QRegularExpression linkRe(QStringLiteral("\\[((?:[^\\]\\\\]|\\\\.)*)\\]\\(([^)]*)\\)"));
        static const QRegularExpression headRe(QStringLiteral("^\\s{0,3}#{1,6}\\s+(.+?)\\s*#*\\s*$"));
        bool firstHeading = true;
        // Numbers: one counter per level of indentation
        QList<int> indents, counters;
        int entry = 0;
        for (const QString &raw : lines) {
            if (chapters.size() >= kMaxChapters) break;
            const Line l = lineOf(raw);
            const QString trimmed = raw.trimmed();
            if (trimmed.isEmpty() || trimmed == "---" || trimmed == "***" || trimmed.startsWith(QLatin1String("<!--"))) continue;
            const auto h = headRe.match(raw);
            if (h.hasMatch()) {
                if (firstHeading && chapters.isEmpty()) { firstHeading = false; continue; }   // "# Summary"
                firstHeading = false;
                chapters << QVariantMap{{"part", h.captured(1)}};
                continue;
            }
            const auto m = linkRe.match(raw);
            if (!m.hasMatch()) continue;
            QString name = m.captured(1);
            name.replace(QLatin1String("\\["), QLatin1String("[")).replace(QLatin1String("\\]"), QLatin1String("]"));
            const QString target = linkTarget(m.captured(2));
            QString path;
            if (!target.isEmpty() && !target.contains(QLatin1String("://"))) path = QDir::cleanPath(QDir(base).absoluteFilePath(target));
            const bool missing = path.isEmpty() || !QFileInfo(path).isFile();
            QVariantMap c{{"title", name}, {"draft", missing}, {"path", missing ? QString() : path}};
            if (missing && !path.isEmpty()) c.insert("missing", QDir(base).relativeFilePath(path));
            if (l.item) {
                while (!indents.isEmpty() && indents.last() > l.indent) { indents.removeLast(); counters.removeLast(); }
                if (indents.isEmpty() || indents.last() < l.indent) { indents << l.indent; counters << 0; }
                ++counters.last();
                QStringList parts;
                for (int n : std::as_const(counters)) parts << QString::number(n);
                c.insert("number", parts.join('.'));
                c.insert("level", int(counters.size()) - 1);
                c.insert("entry", entry++);
            } else {
                c.insert("number", QString());
                c.insert("level", 0);
                c.insert("entry", -1);
            }
            if (!missing) listed.insert(path);
            chapters << c;
        }
    } else {
        title = bookTitle(folder, {});
        QStringList files = markdownFiles(folder);
        std::sort(files.begin(), files.end(), [](const QString &a, const QString &b) {
            const QStringList pa = a.split('/'), pb = b.split('/');
            for (int i = 0; i < qMin(pa.size(), pb.size()); ++i) {
                if (pa.at(i) == pb.at(i)) continue;
                const bool lastA = i == pa.size() - 1, lastB = i == pb.size() - 1;
                // In each folder: its README/index, then its files, then its folders
                if (lastA && isFront(pa.at(i)) != (lastB && isFront(pb.at(i)))) return lastA && isFront(pa.at(i));
                if (lastA != lastB) return lastA;
                return naturalLess(pa.at(i), pb.at(i));
            }
            return pa.size() < pb.size();
        });
        int n = 0;
        for (const QString &rel : std::as_const(files)) {
            if (chapters.size() >= kMaxChapters) break;
            const QString path = folder + "/" + rel;
            const bool front = rel.count('/') == 0 && isFront(rel) && chapters.isEmpty();
            chapters << QVariantMap{{"path", path}, {"title", titleOf(path)}, {"number", front ? QString() : QString::number(++n)},
                                    {"draft", false}, {"level", 0}, {"entry", -1}};
        }
    }

    QVariantList notListed;
    if (!summary.isEmpty()) {
        const QStringList files = markdownFiles(base);
        for (const QString &rel : files) {
            const QString path = QDir::cleanPath(base + "/" + rel);
            if (listed.contains(path) || QDir::cleanPath(summary) == path) continue;
            if (notListed.size() >= 200) break;
            notListed << QVariantMap{{"path", path}, {"title", titleOf(path)}, {"relative", rel}};
        }
    }
    // No title of its own: the introduction's (README's first heading), else the folder's name
    if (title == QFileInfo(folder).fileName() && !chapters.isEmpty()) {
        const QVariantMap first = chapters.first().toMap();
        const QString t = first.value("title").toString();
        if (!first.value("path").toString().isEmpty() && first.value("number").toString().isEmpty()
            && !t.isEmpty() && t.compare(QLatin1String("readme"), Qt::CaseInsensitive) != 0)
            title = Book::titleOf(first.value("path").toString());
    }
    return {{"ok", true}, {"folder", folder}, {"summary", summary}, {"title", title}, {"chapters", chapters}, {"notListed", notListed}};
}

QVariantMap Book::makeSummary(const QString &folderIn)
{
    const QString folder = QDir::cleanPath(QFileInfo(folderIn).absoluteFilePath());
    if (!summaryIn(folder).isEmpty()) return failed(tr("This folder already has a SUMMARY.md."));
    const QVariantMap book = read(folder);
    if (!book.value("ok").toBool()) return book;
    QString out = QStringLiteral("# Summary\n\n");
    bool list = false;
    for (const QVariant &v : book.value("chapters").toList()) {
        const QVariantMap c = v.toMap();
        const QString path = c.value("path").toString();
        if (path.isEmpty()) continue;
        QString name = c.value("title").toString();
        name.replace('[', QStringLiteral("\\[")).replace(']', QStringLiteral("\\]"));
        const QString link = QStringLiteral("[%1](%2)").arg(name, relativeLink(folder, path));
        if (c.value("number").toString().isEmpty() && !list) {
            out += link + QStringLiteral("\n\n");
        } else {
            list = true;
            out += QStringLiteral("- ") + link + '\n';
        }
    }
    const QString path = folder + QStringLiteral("/SUMMARY.md");
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(out.toUtf8()) < 0 || !f.commit())
        return failed(tr("SUMMARY.md couldn't be written in “%1”.").arg(QFileInfo(folder).fileName()));
    return {{"ok", true}, {"path", path}};
}

namespace
{
bool writeLines(const QString &path, const QStringList &lines, bool crlf)
{
    QSaveFile f(path);
    const QString text = lines.join(crlf ? QStringLiteral("\r\n") : QStringLiteral("\n"));
    return f.open(QIODevice::WriteOnly) && f.write(text.toUtf8()) >= 0 && f.commit();
}

bool readLines(const QString &path, QStringList *lines, bool *crlf)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > kMaxSummary) return false;
    *lines = splitLines(QString::fromUtf8(f.readAll()), crlf);
    return true;
}

// Where a list item's lines end (its sub-chapters included, blank lines after it left out)
int blockEnd(const QList<Line> &lines, int start)
{
    const int indent = lines.at(start).indent;
    int end = start + 1;
    while (end < lines.size()) {
        const Line &l = lines.at(end);
        if (!l.text.trimmed().isEmpty() && l.indent <= indent) break;
        ++end;
    }
    while (end > start + 1 && lines.at(end - 1).text.trimmed().isEmpty()) --end;
    return end;
}
}

QVariantMap Book::add(const QString &summary, const QString &file)
{
    QStringList raw;
    bool crlf = false;
    if (!readLines(summary, &raw, &crlf)) return failed(tr("SUMMARY.md couldn't be read."));
    QList<Line> lines;
    for (const QString &r : raw) lines << lineOf(r);
    // After the last top-level list item (and its sub-chapters)
    int topIndent = -1, last = -1;
    for (const Line &l : std::as_const(lines))
        if (l.item && (topIndent < 0 || l.indent < topIndent)) topIndent = l.indent;
    for (int i = 0; i < lines.size(); ++i)
        if (lines.at(i).item && lines.at(i).indent == topIndent) last = i;
    QString name = titleOf(file);
    name.replace('[', QStringLiteral("\\[")).replace(']', QStringLiteral("\\]"));
    const QString entry = QString(qMax(0, topIndent), ' ')
                          + QStringLiteral("- [%1](%2)").arg(name, relativeLink(QFileInfo(summary).absolutePath(), file));
    if (last < 0) {
        while (!raw.isEmpty() && raw.last().trimmed().isEmpty()) raw.removeLast();
        raw << QString() << entry << QString();
    } else {
        raw.insert(blockEnd(lines, last), entry);
    }
    if (!writeLines(summary, raw, crlf)) return failed(tr("SUMMARY.md couldn't be saved."));
    return {{"ok", true}};
}

QVariantMap Book::move(const QString &summary, int from, int before)
{
    QStringList raw;
    bool crlf = false;
    if (!readLines(summary, &raw, &crlf)) return failed(tr("SUMMARY.md couldn't be read."));
    QList<Line> lines;
    QList<int> items;
    for (int i = 0; i < raw.size(); ++i) {
        lines << lineOf(raw.at(i));
        if (lines.last().item) items << i;
    }
    if (from < 0 || from >= items.size() || before >= items.size() || before == from) return failed(tr("That chapter can't move there."));
    const int start = items.at(from);
    const int end = blockEnd(lines, start);
    int target = before >= 0 ? items.at(before) : -1;
    if (target > start && target < end) return failed(tr("A chapter can't go inside itself."));
    const int fromIndent = lines.at(start).indent;
    int toIndent = 0;
    if (before >= 0) {
        toIndent = lines.at(target).indent;
    } else {
        toIndent = lines.at(items.first()).indent;
        for (int i : std::as_const(items)) toIndent = qMin(toIndent, lines.at(i).indent);
    }
    // The block's lines, moved to the new depth
    QStringList block;
    for (int i = start; i < end; ++i) {
        QString l = raw.at(i);
        int strip = 0, width = 0;
        while (strip < l.size() && width < fromIndent && (l.at(strip) == ' ' || l.at(strip) == '\t')) {
            width += l.at(strip) == '\t' ? 4 : 1;
            ++strip;
        }
        block << (l.trimmed().isEmpty() ? QString() : QString(toIndent, ' ') + l.mid(strip));
    }
    QStringList rest = raw;
    rest.erase(rest.begin() + start, rest.begin() + end);
    if (before >= 0) {
        if (target > start) target -= end - start;
        for (int i = 0; i < block.size(); ++i) rest.insert(target + i, block.at(i));
    } else {
        // After the last list item's block
        QList<Line> restLines;
        int last = -1;
        for (int i = 0; i < rest.size(); ++i) {
            restLines << lineOf(rest.at(i));
            if (restLines.last().item && restLines.last().indent <= toIndent) last = i;
        }
        const int at = last < 0 ? int(rest.size()) : blockEnd(restLines, last);
        for (int i = 0; i < block.size(); ++i) rest.insert(at + i, block.at(i));
    }
    if (!writeLines(summary, rest, crlf)) return failed(tr("SUMMARY.md couldn't be saved."));
    return {{"ok", true}};
}
