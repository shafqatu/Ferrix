#pragma once
// Before sealing, the reader starts everything that reads its settings and
// data files the first time it's used: Qt's fonts (fontconfig), the time
// zone, Poppler's global settings and font lookups, poppler-qt's annotations
// and PDF writer, and qpdf's encryption (random numbers). It does that with a
// small PDF of its own, never someone else's.
#include <QByteArray>

namespace warmup
{
void warmUp();
/** A one-page PDF with a line of text in a base-14 font (not embedded, so Poppler looks it up) */
QByteArray tinyPdf(const QByteArray &font, const QByteArray &text);
/** Draws Times-Roman and Courier text (fonts not used before sealing): any ink? */
bool drawsText();
}
