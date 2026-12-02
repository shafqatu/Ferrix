#pragma once
#include <QString>

namespace Wb
{
// Checks without a screen (QT_QPA_PLATFORM=offscreen): drawing every kind of
// element in both styles, shape detection, joined arrows, the board file,
// undo, templates, mind maps, exports (and the board inside a PNG), and the
// real window driven by synthetic pointer and keys. Pictures go to `folder`.
// Returns 0 when every check passed.
int runSelfTest(const QString &folder);
int runUiTest(const QString &folder);
// Developers: Mermaid text drawn to a picture, with what was skipped or wrong
int renderMermaidFile(const QString &in, const QString &outPng, bool normal);
// Every kind's template drawn into a folder (template-<kind>.png)
int renderMermaidTemplates(const QString &folder);
}
