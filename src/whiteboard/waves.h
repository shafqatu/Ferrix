#pragma once
// Waveforms, as parts (parts.h): a digital timing diagram written as text, in
// WaveDrom's form (WaveJSON) or a line each ("clk: p......"), and analog waves
// (sine, square, triangle, sawtooth, PWM, damped, AM, RC, step, ramp, noise)
// set from the part's settings.
//
// Timing text, the WaveJSON subset understood:
//   { signal: [ { name: "clk", wave: "p....." },
//               { name: "data", wave: "x.=.=x", data: ["a", "b"] },
//               {},                                  (a gap between lanes)
//               ["Group", { name: "ack", wave: "0.1.0" }] ],
//     head: { text: "Title", tick: 0 }, foot: { text: "…", tick: 0 }, config: { hscale: 2 } }
// keys may go unquoted and strings in single quotes, as WaveDrom allows; a lane
// may set period and phase. Wave letters: p n P N (clocks), 0 1 l h (low, high),
// x (unknown), z (high impedance), = 2-9 (a value, from data), u d (pulled
// up, down), . (as before), | (a gap).
// Line form: "name: wave  value value…", one lane a line; "# words" is a title.
#include "parts.h"

#include <QSizeF>

namespace Wb::Waves
{
// The size it wants: a cell per step, a row per lane
QSizeF timingSize(const QString &text);
// Empty when it reads; else what's wrong, for people
QString timingProblem(const QString &text);
// Into `d`, in a w × h box
void drawTiming(Parts::Drawing &d, qreal w, qreal h, const QString &text);
void drawAnalog(Parts::Drawing &d, qreal w, qreal h, const QJsonObject &settings);
QStringList analogKinds();      // sine, square, triangle, sawtooth, pwm, damped, am, rc, step, ramp, noise
}
