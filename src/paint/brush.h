#pragma once
// Brushes: the eight presets and the stroke engine that lays their dabs.
//
// A stroke is painted in two steps. The engine stamps dabs (small tips of the
// brush) along the smoothed path into a stroke mask, keeping the strongest
// value where dabs overlap, so a stroke never darkens where it crosses itself.
// The document then lays the brush's colour through that mask at the
// stroke's opacity (and the selection) onto the layer.
#include <QColor>
#include <QImage>
#include <QList>
#include <QPointF>
#include <QRect>
#include <QString>

namespace Paint
{
struct BrushPreset {
    enum class Tip { Round, Flat, Nib, Particles };
    QString id;                 // round, softround, pencil, ink, marker, chalk, spray, nib
    QString name;               // as shown
    Tip tip = Tip::Round;
    int size = 24;              // the size it starts at, px
    int opacity = 100;          // %
    int softness = 0;           // %
    qreal spacing = 0.1;        // between dabs, of the tip's width
    qreal smoothing = 0.3;      // 0 follows the pointer exactly, 0.9 lags behind and smooths a lot
    qreal angle = 0;            // flat and nib tips: degrees
    qreal aspect = 1;           // nib: how thin the tip is across
    qreal grain = 0;            // chalk, pencil: the paper shows through (0..1)
    bool aliased = false;       // pencil: hard pixels, no soft edge
    bool taper = false;         // ink: thin at the start, thinner when fast
    QColor tileColour;          // the stroke on its tile in the brush picker
};

const QList<BrushPreset> &brushPresets();
const BrushPreset &brushPreset(const QString &id);   // round when unknown

struct BrushSettings {
    BrushPreset preset;
    qreal size = 24;            // px
    qreal opacity = 1;          // 0..1, the whole stroke's
    qreal softness = 0;         // 0..1
    bool pressureSize = true;   // what pen pressure changes
    bool pressureOpacity = true;
    bool pressureSoftness = false;
    qreal firmness = 0.5;       // 0 a light hand, 1 a firm hand
};

// Pressure (0..1) through the Light hand ↔ Firm hand curve: a light hand gets
// a full stroke from soft pressure, a firm hand has to press
qreal pressureCurve(qreal pressure, qreal firmness);

class StrokeEngine
{
  public:
    // mask: Alpha8 at the document's size, cleared by the caller.
    // hasPressure: from a tablet pen; a mouse paints at full pressure.
    void begin(QImage *mask, const BrushSettings &settings, QPointF at, qreal pressure, bool hasPressure);
    QRect moveTo(QPointF at, qreal pressure);   // returns what changed
    QRect finish();                             // the rest of the smoothed path
    QRect dirty() const { return m_dirty; }
    const QList<QPointF> &points() const { return m_raw; }   // as drawn, for tidy shapes
    qreal meanPressure() const { return m_count ? m_pressureSum / m_count : 1; }
    // Lays dabs along a path as given (no smoothing), at one pressure: tidy
    // shapes and the shapes tool draw their outlines in the brush this way
    QRect stampPath(const QList<QPointF> &path, qreal pressure);

  private:
    QRect dabsTo(QPointF to, qreal pressure);
    QRect dab(QPointF c, qreal pressure);
    qreal tipSize(qreal pressure) const;

    QImage *m_mask = nullptr;
    BrushSettings m_s;
    bool m_hasPressure = false;
    QPointF m_smooth, m_lastDab, m_lastRaw;
    qreal m_pressure = 1, m_lastPressure = 1;
    qreal m_carry = 0;           // distance walked since the last dab
    qreal m_travel = 0;          // along the whole stroke (ink's taper)
    qreal m_speed = 0;           // smoothed, px per input point
    QRect m_dirty;
    QList<QPointF> m_raw;
    qreal m_pressureSum = 0;
    int m_count = 0;
    quint32 m_seed = 1;
    bool m_started = false;
};

// Colour through a stroke mask: the stroke on its own, premultiplied
QImage colourise(const QImage &mask, const QColor &colour, qreal opacity, const QRect &rect);
// The brush picker's tile: the stroke this preset makes, on a see-through picture
QImage brushTile(const BrushPreset &preset, QSize size, const QColor &colour);
}
