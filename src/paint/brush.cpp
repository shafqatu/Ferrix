#include "brush.h"

#include <QCoreApplication>
#include <algorithm>
#include <cmath>

namespace Paint
{
const QList<BrushPreset> &brushPresets()
{
    static const QList<BrushPreset> list = [] {
        QList<BrushPreset> l;
        auto add = [&](const char *id, const char *name, BrushPreset::Tip tip, int size, int opacity, int softness, qreal spacing,
                       qreal smoothing, QColor tile) {
            BrushPreset p;
            p.id = QString::fromLatin1(id);
            p.name = QCoreApplication::translate("Paint::Brush", name);
            p.tip = tip;
            p.size = size; p.opacity = opacity; p.softness = softness;
            p.spacing = spacing; p.smoothing = smoothing;
            p.tileColour = tile;
            l << p;
            return &l.last();
        };
        add("round", QT_TRANSLATE_NOOP("Paint::Brush", "Round"), BrushPreset::Tip::Round, 16, 100, 0, 0.08, 0.3, QColor("#7C3AED"));
        add("softround", QT_TRANSLATE_NOOP("Paint::Brush", "Soft round"), BrushPreset::Tip::Round, 24, 85, 100, 0.06, 0.3, QColor("#DB2777"));
        BrushPreset *pencil = add("pencil", QT_TRANSLATE_NOOP("Paint::Brush", "Pencil"), BrushPreset::Tip::Round, 3, 90, 0, 0.12, 0.15, QColor("#374151"));
        pencil->aliased = true;
        pencil->grain = 0.18;
        BrushPreset *ink = add("ink", QT_TRANSLATE_NOOP("Paint::Brush", "Ink"), BrushPreset::Tip::Round, 10, 100, 0, 0.05, 0.45, QColor("#111827"));
        ink->taper = true;
        BrushPreset *marker = add("marker", QT_TRANSLATE_NOOP("Paint::Brush", "Marker"), BrushPreset::Tip::Flat, 22, 55, 0, 0.06, 0.25, QColor("#F59E0B"));
        marker->angle = 0;
        BrushPreset *chalk = add("chalk", QT_TRANSLATE_NOOP("Paint::Brush", "Chalk"), BrushPreset::Tip::Round, 18, 90, 10, 0.1, 0.2, QColor("#0EA5E9"));
        chalk->grain = 0.62;
        add("spray", QT_TRANSLATE_NOOP("Paint::Brush", "Spray"), BrushPreset::Tip::Particles, 32, 100, 0, 0.2, 0.2, QColor("#16A34A"));
        BrushPreset *nib = add("nib", QT_TRANSLATE_NOOP("Paint::Brush", "Nib"), BrushPreset::Tip::Nib, 14, 100, 0, 0.04, 0.35, QColor("#9333EA"));
        nib->angle = 40;
        nib->aspect = 0.22;
        return l;
    }();
    return list;
}

const BrushPreset &brushPreset(const QString &id)
{
    for (const BrushPreset &p : brushPresets()) if (p.id == id) return p;
    return brushPresets().first();
}

qreal pressureCurve(qreal pressure, qreal firmness)
{
    const qreal p = std::clamp(pressure, 0.0, 1.0);
    // Light hand (0) bends the curve up, firm hand (1) bends it down
    const qreal gamma = std::exp((std::clamp(firmness, 0.0, 1.0) - 0.5) * 2.2);
    return std::pow(p, gamma);
}

namespace
{
inline quint32 hash(quint32 n)
{
    n = (n ^ 61) ^ (n >> 16);
    n *= 9;
    n ^= n >> 4;
    n *= 0x27d4eb2d;
    n ^= n >> 15;
    return n;
}
// Paper grain: a fixed value 0..1 per pixel, the same for every stroke
inline qreal grainAt(int x, int y) { return (hash(quint32(x) * 73856093u ^ quint32(y) * 19349663u) & 0xFFFF) / 65535.0; }
}

qreal StrokeEngine::tipSize(qreal pressure) const
{
    qreal size = m_s.size;
    if (m_hasPressure && m_s.pressureSize) size *= 0.12 + 0.88 * pressureCurve(pressure, m_s.firmness);
    if (m_s.preset.taper) {
        // Ink: swells in over the first stretch, thins when drawn fast
        const qreal in = std::min(1.0, 0.3 + 0.7 * m_travel / std::max(6.0, m_s.size * 2.5));
        const qreal fast = std::clamp(1.15 - m_speed / std::max(4.0, m_s.size * 1.6), 0.45, 1.0);
        size *= in * fast;
    }
    return std::max(0.6, size);
}

void StrokeEngine::begin(QImage *mask, const BrushSettings &settings, QPointF at, qreal pressure, bool hasPressure)
{
    m_mask = mask;
    m_s = settings;
    m_hasPressure = hasPressure;
    m_smooth = m_lastDab = m_lastRaw = at;
    m_pressure = m_lastPressure = hasPressure ? pressure : 1;
    m_carry = 0;
    m_travel = 0;
    m_speed = 0;
    m_dirty = QRect();
    m_raw = {at};
    m_pressureSum = m_pressure;
    m_count = 1;
    m_seed = 1;
    m_started = true;
    m_dirty |= dab(at, m_pressure);
}

QRect StrokeEngine::moveTo(QPointF at, qreal pressure)
{
    if (!m_started) return {};
    const qreal p = m_hasPressure ? pressure : 1;
    m_raw << at;
    m_pressureSum += p;
    ++m_count;
    const qreal step = std::hypot(at.x() - m_lastRaw.x(), at.y() - m_lastRaw.y());
    m_speed = m_speed * 0.7 + step * 0.3;
    m_lastRaw = at;
    // Follow the pointer with a lag: the further behind, the smoother
    const qreal k = 1 - std::clamp(m_s.preset.smoothing, 0.0, 0.9);
    const QPointF target = m_smooth + (at - m_smooth) * k;
    m_pressure = m_pressure + (p - m_pressure) * 0.6;
    const QRect r = dabsTo(target, m_pressure);
    m_dirty |= r;
    return r;
}

QRect StrokeEngine::finish()
{
    if (!m_started) return {};
    QRect r = dabsTo(m_lastRaw, m_pressure);
    m_dirty |= r;
    m_started = false;
    return r;
}

QRect StrokeEngine::dabsTo(QPointF to, qreal pressure)
{
    QRect changed;
    const QPointF from = m_smooth;
    const qreal len = std::hypot(to.x() - from.x(), to.y() - from.y());
    if (len < 1e-6) return changed;
    const qreal fromPressure = m_lastPressure;
    qreal walked = 0;
    while (true) {
        const qreal t = walked / len;
        const qreal p = fromPressure + (pressure - fromPressure) * t;
        const qreal gap = std::max(0.5, tipSize(p) * (m_s.preset.tip == BrushPreset::Tip::Particles ? 0.25 : m_s.preset.spacing));
        const qreal need = gap - m_carry;
        if (walked + need > len) {
            m_carry += len - walked;
            break;
        }
        walked += need;
        m_carry = 0;
        m_travel += need;
        const qreal u = walked / len;
        changed |= dab(from + (to - from) * u, fromPressure + (pressure - fromPressure) * u);
    }
    m_smooth = to;
    m_lastPressure = pressure;
    return changed;
}

QRect StrokeEngine::stampPath(const QList<QPointF> &path, qreal pressure)
{
    if (path.isEmpty() || !m_mask) return {};
    QRect changed;
    m_smooth = path.first();
    m_lastPressure = pressure;
    m_carry = 0;
    m_travel = 1e6;   // no ink taper on a tidy outline
    changed |= dab(path.first(), pressure);
    for (int i = 1; i < path.size(); ++i) changed |= dabsTo(path[i], pressure);
    m_dirty |= changed;
    return changed;
}

QRect StrokeEngine::dab(QPointF c, qreal pressure)
{
    if (!m_mask) return {};
    const qreal pp = m_hasPressure ? pressureCurve(pressure, m_s.firmness) : 1.0;
    const qreal size = tipSize(pressure);
    const qreal r = std::max(0.5, size / 2);
    qreal alpha = 1;
    if (m_hasPressure && m_s.pressureOpacity) alpha *= std::max(0.05, pp);
    qreal soft = m_s.softness;
    if (m_hasPressure && m_s.pressureSoftness) soft = soft + (1 - soft) * (1 - pp);
    const qreal hard = 1 - std::clamp(soft, 0.0, 1.0);
    const QRect box = QRect(int(std::floor(c.x() - r - 1)), int(std::floor(c.y() - r - 1)), int(std::ceil(2 * r + 3)), int(std::ceil(2 * r + 3)))
                      & m_mask->rect();
    if (box.isEmpty()) return {};
    const auto &tip = m_s.preset;
    ++m_seed;

    if (tip.tip == BrushPreset::Tip::Particles) {
        // Spray: specks scattered over the tip, denser in the middle
        const int count = std::max(3, int(r * r * 0.05));
        quint32 s = hash(m_seed * 2654435761u);
        for (int i = 0; i < count; ++i) {
            s = hash(s + 1);
            const qreal a = (s & 0xFFFF) / 65535.0 * 2 * M_PI;
            s = hash(s + 7);
            const qreal d = r * ((s & 0xFFFF) / 65535.0) * ((s >> 16) / 65535.0 * 0.5 + 0.5);
            const int x = int(std::floor(c.x() + std::cos(a) * d)), y = int(std::floor(c.y() + std::sin(a) * d));
            const int dot = size > 40 ? 2 : 1;
            for (int yy = y; yy < y + dot; ++yy) {
                for (int xx = x; xx < x + dot; ++xx) {
                    if (!m_mask->rect().contains(xx, yy)) continue;
                    uchar &m = m_mask->scanLine(yy)[xx];
                    m = std::max<int>(m, int(alpha * 255 * (0.55 + 0.45 * ((s >> 8) & 0xFF) / 255.0)));
                }
            }
        }
        return box;
    }

    const qreal rad = tip.angle * M_PI / 180;
    const qreal ca = std::cos(rad), sa = std::sin(rad);
    for (int y = box.top(); y <= box.bottom(); ++y) {
        uchar *m = m_mask->scanLine(y);
        for (int x = box.left(); x <= box.right(); ++x) {
            qreal dx = x + 0.5 - c.x(), dy = y + 0.5 - c.y();
            qreal d;
            if (tip.tip == BrushPreset::Tip::Flat) {
                // A square felt tip: a flat band with blunt ends
                d = std::max(std::abs(dx), std::abs(dy) * 1.6);
            } else if (tip.tip == BrushPreset::Tip::Nib) {
                const qreal u = dx * ca + dy * sa, v = -dx * sa + dy * ca;
                d = std::hypot(u, v / std::max(0.05, tip.aspect));
            } else {
                d = std::hypot(dx, dy);
            }
            qreal cov;
            if (tip.aliased) {
                cov = d <= std::max(0.5, r - 0.25) ? 1 : 0;
            } else if (hard > 0.98) {
                cov = std::clamp(r - d + 0.5, 0.0, 1.0);
            } else {
                const qreal u = d / r;
                if (u >= 1) continue;
                const qreal t = std::clamp((u - hard) / std::max(1e-3, 1 - hard), 0.0, 1.0);
                cov = 1 - t * t * (3 - 2 * t);
                cov = std::min(cov, std::clamp(r - d + 0.5, 0.0, 1.0));
            }
            if (cov <= 0) continue;
            if (tip.grain > 0 && grainAt(x, y) < tip.grain * 0.55) cov *= 0.12;
            const int v = int(cov * alpha * 255 + 0.5);
            if (v > m[x]) m[x] = uchar(v);
        }
    }
    return box;
}

QImage colourise(const QImage &mask, const QColor &colour, qreal opacity, const QRect &rect)
{
    QImage out(mask.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(0);
    const QRect r = rect & mask.rect();
    const int cr = colour.red(), cg = colour.green(), cb = colour.blue();
    const qreal ca = colour.alphaF() * std::clamp(opacity, 0.0, 1.0);
    for (int y = r.top(); y <= r.bottom(); ++y) {
        const uchar *m = mask.constScanLine(y);
        QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = r.left(); x <= r.right(); ++x) {
            if (!m[x]) continue;
            const int a = int(m[x] * ca + 0.5);
            o[x] = qRgba((cr * a + 127) / 255, (cg * a + 127) / 255, (cb * a + 127) / 255, a);
        }
    }
    return out;
}

QImage brushTile(const BrushPreset &preset, QSize size, const QColor &colour)
{
    // The design's stroke, M6 30 C24 6 46 34 82 12 in an 88 × 40 box, at
    // this size, drawn in a little from the ends so a wide tip isn't cut off
    const qreal sx = size.width() / 88.0, sy = size.height() / 40.0;
    const qreal tip = preset.size * sx * 0.55;
    const qreal inset = std::max(0.0, tip / 2 - 6 * sx);
    auto bez = [&](qreal t) {
        const QPointF p0(6, 30), p1(24, 6), p2(46, 34), p3(82, 12);
        const qreal u = 1 - t;
        const QPointF p = u * u * u * p0 + 3 * u * u * t * p1 + 3 * u * t * t * p2 + t * t * t * p3;
        const qreal x = p.x() * sx;
        return QPointF(inset + x * (size.width() - 2 * inset) / size.width(), p.y() * sy);
    };
    QImage mask(size, QImage::Format_Alpha8);
    mask.fill(0);
    BrushSettings s;
    s.preset = preset;
    s.size = tip;
    s.softness = preset.softness / 100.0;
    s.opacity = preset.opacity / 100.0;
    s.pressureSize = preset.taper;            // ink's tile is drawn as a pen would, light at both ends
    s.pressureOpacity = false;
    StrokeEngine e;
    const int steps = 90;
    auto pressureAt = [&](qreal t) { return preset.taper ? std::sin(t * M_PI) * 0.9 + 0.1 : 1.0; };
    e.begin(&mask, s, bez(0), pressureAt(0), preset.taper);
    for (int i = 1; i <= steps; ++i) e.moveTo(bez(qreal(i) / steps), pressureAt(qreal(i) / steps));
    e.finish();
    return colourise(mask, colour, s.opacity, mask.rect());
}
}
