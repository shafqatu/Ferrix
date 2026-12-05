#include "folderdoc.h"

#include "client.h"
#include "markdownview.h"
#include "pdfops.h"

#include <QCollator>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <algorithm>

namespace
{
QString tr(const char *text) { return QCoreApplication::translate("folderdoc", text); }

bool isMarkdown(const QString &suffix)
{
    static const QStringList md{"md", "markdown", "mdown", "mkd"};
    return md.contains(suffix.toLower());
}

QStringList named(const QStringList &names)
{
    QStringList out;
    for (const QString &n : names) out << QStringLiteral("“%1”").arg(n);
    return out;
}

// “a”, “b” and “c”
QString listed(const QStringList &names)
{
    const QStringList q = named(names);
    if (q.isEmpty()) return {};
    if (q.size() == 1) return q.first();
    return tr("%1 and %2").arg(QStringList(q.mid(0, q.size() - 1)).join(QStringLiteral(", ")), q.last());
}
}

namespace folderdoc
{
QStringList files(const QString &folder)
{
    QDir dir(folder);
    if (!dir.exists()) return {};
    QStringList out;
    const QFileInfoList list = dir.entryInfoList(QDir::Files | QDir::Readable | QDir::NoDotAndDotDot);   // hidden files left out
    for (const QFileInfo &fi : list) {
        const QString s = fi.suffix().toLower();
        if (s == "pdf" || isMarkdown(s)) out << fi.fileName();
    }
    // The order Files shows: runs of digits compared as numbers ("9-…" before
    // "10-…"), the rest by the language's rules. Done by hand: QCollator's
    // numeric mode needs ICU's locale data, which isn't always there.
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    auto natural = [&](const QString &a, const QString &b) {
        int i = 0, j = 0;
        while (i < a.size() && j < b.size()) {
            if (a[i].isDigit() && b[j].isDigit()) {
                int ei = i, ej = j;
                while (ei < a.size() && a[ei].isDigit()) ++ei;
                while (ej < b.size() && b[ej].isDigit()) ++ej;
                // Leading zeros don't count: "007" and "7" are the same number
                auto digits = [](const QString &n) { int k = 0; while (k < n.size() - 1 && n[k] == u'0') ++k; return n.mid(k); };
                const QString ta = digits(a.mid(i, ei - i)), tb = digits(b.mid(j, ej - j));
                if (ta.size() != tb.size()) return ta.size() < tb.size();
                if (ta != tb) return ta < tb;
                i = ei; j = ej;
                continue;
            }
            int ei = i, ej = j;
            while (ei < a.size() && !a[ei].isDigit()) ++ei;
            while (ej < b.size() && !b[ej].isDigit()) ++ej;
            const int c = collator.compare(a.mid(i, ei - i), b.mid(j, ej - j));
            if (c != 0) return c < 0;
            i = ei; j = ej;
        }
        return a.size() - i < b.size() - j;
    };
    std::sort(out.begin(), out.end(), natural);
    return out;
}

bool isFolderDocument(const QString &path)
{
    const QFileInfo fi(path);
    return fi.isDir() && !files(path).isEmpty();
}

QList<Entry> snapshot(const QString &folder)
{
    QList<Entry> out;
    for (const QString &name : files(folder)) {
        const QFileInfo fi(QDir(folder).filePath(name));
        out << Entry{name, fi.size(), fi.lastModified()};
    }
    return out;
}

QString describeChanges(const QList<Entry> &before, const QList<Entry> &after, const QString &folderName)
{
    QStringList saved, added, removed;
    for (const Entry &a : after) {
        const auto it = std::find_if(before.cbegin(), before.cend(), [&](const Entry &b) { return b.name == a.name; });
        if (it == before.cend()) added << a.name;
        else if (it->size != a.size || it->modified != a.modified) saved << a.name;
    }
    for (const Entry &b : before)
        if (std::none_of(after.cbegin(), after.cend(), [&](const Entry &a) { return a.name == b.name; })) removed << b.name;
    QStringList parts;
    if (!saved.isEmpty()) parts << (saved.size() == 1 ? tr("%1 was saved").arg(listed(saved)) : tr("%1 were saved").arg(listed(saved)));
    if (!added.isEmpty()) parts << (added.size() == 1 ? tr("%1 was added").arg(listed(added)) : tr("%1 were added").arg(listed(added)));
    if (!removed.isEmpty()) parts << (removed.size() == 1 ? tr("%1 was removed").arg(listed(removed)) : tr("%1 were removed").arg(listed(removed)));
    if (parts.isEmpty()) return {};
    QString s = parts.size() == 1 ? parts.first()
                                  : tr("%1 and %2").arg(QStringList(parts.mid(0, parts.size() - 1)).join(QStringLiteral(", ")), parts.last());
    return tr("%1 in %2.").arg(s, folderName);
}

Built build(const QString &folder)
{
    Built out;
    const QStringList names = files(folder);
    if (names.isEmpty()) {
        out.error = tr("“%1” has no Markdown or PDF files in it.").arg(QFileInfo(folder).fileName());
        return out;
    }
    QTemporaryDir tmp;
    QList<pdfops::Part> parts;
    QDir dir(folder);
    // One safe reader checks each PDF (and starts again if one of them stops it)
    pdfrender::Client reader;
    for (const QString &name : names) {
        const QString path = dir.filePath(name);
        pdfops::Part part;
        part.fileName = name;
        if (isMarkdown(QFileInfo(name).suffix())) {
            // Laid out exactly as Export as PDF lays out a Markdown file
            MarkdownView view;
            view.setSource(path);
            const QString pdfPath = tmp.filePath(QString::number(parts.size()) + ".pdf");
            const QVariantMap r = view.exportPdf(pdfPath);
            if (!r.value("ok").toBool()) { out.skipped << name; continue; }
            QFile f(pdfPath);
            if (!f.open(QIODevice::ReadOnly)) { out.skipped << name; continue; }
            part.pdf = f.readAll();
            part.title = r.value("title").toString();
            const QVariantList headings = r.value("headings").toList();
            for (int i = 0; i < headings.size(); ++i) {
                const QVariantMap h = headings.at(i).toMap();
                // The first heading is the file's own title; the next level down are its entries
                if (i == 0 && h.value("title").toString() == part.title && h.value("page").toInt() == 0) continue;
                if (h.value("level").toInt() > 2) continue;
                part.headings << qMakePair(h.value("title").toString(), h.value("page").toInt());
            }
        } else {
            QFile f(path);
            if (f.size() > pdfrender::kMaxPdfBytes || !f.open(QIODevice::ReadOnly)) { out.skipped << name; continue; }
            part.pdf = f.readAll();
            QString why;
            if (pdfops::pageCount(part.pdf, {}, &why, &reader) < 1) { out.skipped << name; continue; }   // locked or damaged
            part.title = name;
        }
        out.used << name;
        parts << part;
    }
    if (parts.isEmpty()) {
        out.error = tr("None of the files in “%1” could be read.").arg(QFileInfo(folder).fileName());
        return out;
    }
    const pdfops::Result r = pdfops::assemble(parts);
    if (!r.ok()) { out.error = r.error; return out; }
    out.pdf = r.bytes;
    return out;
}
}
