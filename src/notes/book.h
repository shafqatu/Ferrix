#pragma once
// A folder of Markdown files read as one book. The order comes from the
// folder's SUMMARY.md, written as mdBook and GitBook write it:
//
//   # Summary
//   [Introduction](README.md)          a chapter before the numbered ones
//   - [Getting started](start.md)      1
//     - [Installing](install.md)       1.1 (indented: a sub-chapter)
//   # Reference                        a part's title
//   - [Commands](commands.md)          2
//   - [Plans]()                        a chapter not written yet
//
// Without a SUMMARY.md: README or index first, then the files in number
// order (2 before 10), then A to Z. Nothing here changes a chapter's file;
// only SUMMARY.md is written, when the person asks (Make SUMMARY.md, Add,
// dragging chapters in the contents).
#include <QString>
#include <QVariantList>
#include <QVariantMap>

namespace Book
{
/**
 * { ok, error, folder, summary (its path, or ""), title,
 *   chapters: [{ path, title, number, draft, level, entry } | { part }],
 *   notListed: [{ path, title, relative }] }
 * entry: the chapter's place among SUMMARY.md's list items (-1: not one of them).
 */
QVariantMap read(const QString &folder);
/** Write a SUMMARY.md for the folder in today's order: { ok, path, error }. Never replaces one. */
QVariantMap makeSummary(const QString &folder);
/** Add a file at the end of SUMMARY.md's list: { ok, error }. */
QVariantMap add(const QString &summary, const QString &file);
/** Move list item `from` (with its sub-chapters) before list item `before` (-1: to the end): { ok, error }. */
QVariantMap move(const QString &summary, int from, int before);
/** The first heading of a Markdown file, or its name made readable. */
QString titleOf(const QString &path);
bool isMarkdown(const QString &path);
}
