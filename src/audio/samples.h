#pragma once
// Sample files the self-test needs and FFmpeg can't make: DSD as DSF and
// DSDIFF (FFmpeg decodes DSD but has no encoder: a sine through a
// second-order delta-sigma modulator, written out by hand), and Monkey's
// Audio (FFmpeg has no APE encoder: a valid file of silence, each frame
// marked silent, which FFmpeg's decoder and TagLib both read).
#include <QByteArray>
#include <QString>

namespace Audio::Samples
{
bool writeDsf(const QString &path, double seconds, double frequency);
bool writeDff(const QString &path, double seconds, double frequency);
bool writeApe(const QString &path, double seconds);
/** A square cover picture (a gradient with a ring), as JPEG */
QByteArray coverJpeg(int size, int hue);
}
