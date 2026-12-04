#include "waveform.h"

#include "basics.h"
#include "recorder.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QVariantMap>

#include <cmath>

namespace Rec
{
Waveform::Waveform(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAntialiasing(false);
    // Colours are plain members: any change repaints
    connect(this, &Waveform::changed, this, [this] { update(); });
}

void Waveform::setPeaks(const QByteArray &p)
{
    if (p == m_peaks) return;
    m_peaks = p;
    emit changed();
    update();
}

void Waveform::setLive(bool on)
{
    if (on == m_live) return;
    m_live = on;
    disconnect(m_liveConnection);
    disconnect(m_timeConnection);
    if (on) {
        m_liveConnection = connect(Recorder::instance(), &Recorder::livePeaksChanged, this, [this] { update(); });
        m_timeConnection = connect(Recorder::instance(), &Recorder::timeChanged, this, [this] { update(); });
    }
    emit changed();
    update();
}

void Waveform::setNoiseLabel(const QString &s)
{
    if (s == m_noiseLabel) return;
    m_noiseLabel = s;
    emit changed();
    update();
}

void Waveform::setMarkers(const QVariantList &m)
{
    if (m == m_markers) return;
    m_markers = m;
    emit changed();
    update();
}

const QByteArray &Waveform::source() const
{
    static QByteArray live;
    if (m_live) {
        live = Recorder::instance()->livePeaks();
        return live;
    }
    return m_peaks;
}

double Waveform::peaksDuration() const
{
    return double(source().size() / 2) * kPeakSeconds;
}

void Waveform::window(double *from, double *to) const
{
    if (m_live) {
        // Grows from the left; once three quarters across, it scrolls
        const double now = Recorder::instance()->elapsed();
        *from = std::max(0.0, now - m_span * 0.75);
        *to = *from + m_span;
        return;
    }
    const double total = m_duration > 0 ? m_duration : peaksDuration();
    *from = std::max(0.0, m_viewFrom);
    *to = m_viewTo > *from ? m_viewTo : std::max(*from + 0.001, total);
}

double Waveform::timeAt(double x) const
{
    double a, b;
    window(&a, &b);
    return a + (b - a) * std::clamp(x / std::max(1.0, width()), 0.0, 1.0);
}

double Waveform::xAt(double seconds) const
{
    double a, b;
    window(&a, &b);
    return (seconds - a) / std::max(1e-6, b - a) * width();
}

void Waveform::paint(QPainter *p)
{
    const double w = width(), h = height();
    if (w < 2 || h < 2) return;
    double from, to;
    window(&from, &to);
    const QByteArray &data = source();
    const int pairs = int(data.size() / 2);
    const auto *pk = reinterpret_cast<const qint8 *>(data.constData());
    const double mid = h / 2;
    const double reach = std::max(1.0, mid - 2);
    const bool hasSel = m_selFrom >= 0 && m_selTo > m_selFrom;

    // The selection and the learned-from stretch behind the bars
    if (hasSel) p->fillRect(QRectF(xAt(m_selFrom), 0, xAt(m_selTo) - xAt(m_selFrom), h), m_selectionColor);
    if (m_noiseFrom >= 0 && m_noiseTo > m_noiseFrom) {
        const QRectF r(xAt(m_noiseFrom), 0, std::max(2.0, xAt(m_noiseTo) - xAt(m_noiseFrom)), h);
        p->fillRect(r, m_noiseColor);
        p->setPen(QPen(m_markerColor, 1));
        p->drawLine(QPointF(r.left() + 0.5, 0), QPointF(r.left() + 0.5, h));
        p->drawLine(QPointF(r.right() - 0.5, 0), QPointF(r.right() - 0.5, h));
    }

    // The bars: the loudest moment under each, mirrored around the middle
    const int step = m_barWidth + m_barGap;
    double lastX = 0;
    for (int x = 0; x + m_barWidth <= int(w); x += step) {
        const double t0 = timeAt(x), t1 = timeAt(x + step);
        const int i0 = int(t0 / kPeakSeconds);
        if (i0 >= pairs) break;
        const int i1 = std::min(pairs, std::max(i0 + 1, int(std::ceil(t1 / kPeakSeconds))));
        // A bar over many 20 ms peaks shows their peak and their average
        // together, so a long recording still shows its words and pauses
        int amp = 0;
        double sum = 0;
        int n = 0;
        for (int i = std::max(0, i0); i < i1; ++i) {
            const int v = std::max(std::abs(int(pk[2 * i])), std::abs(int(pk[2 * i + 1])));
            amp = std::max(amp, v);
            sum += v;
            ++n;
        }
        const double mean = n > 0 ? sum / n : 0;
        const double a = std::min(1.0, (n > 3 ? 0.4 * amp + 0.6 * mean : amp) / 127.0 * m_gain);
        const double half = std::max(0.75, a * reach);
        const double tm = (t0 + t1) / 2;
        const bool inside = !hasSel || (tm >= m_selFrom && tm <= m_selTo);
        p->fillRect(QRectF(x, mid - half, m_barWidth, half * 2), (m_dim || !inside) ? m_dimColor : m_color);
        lastX = x + step;
    }
    // The flat line where nothing is yet (or all along)
    if (m_centerLine) p->fillRect(QRectF(lastX, mid - 0.5, std::max(0.0, w - lastX), 1), m_lineColor);

    // Selection handles: an edge and a grip
    if (hasSel) {
        for (double t : {m_selFrom, m_selTo}) {
            const double x = xAt(t);
            p->fillRect(QRectF(x - 1, 0, 2, h), m_handleColor);
            p->setPen(Qt::NoPen);
            p->setBrush(m_handleColor);
            p->drawRoundedRect(QRectF(x - 4, mid - 16, 8, 32), 2, 2);
        }
    }

    // Markers: dashed lines and numbered flags
    QFont f = p->font();
    f.setPixelSize(11);
    f.setWeight(QFont::DemiBold);
    p->setFont(f);
    const QFontMetricsF fm(f);
    for (int i = 0; i < m_markers.size(); ++i) {
        const QVariantMap m = m_markers[i].toMap();
        const double t = m.value("time").toDouble();
        if (t < from || t > to) continue;
        const double x = std::round(xAt(t)) + 0.5;
        QPen dash(m_markerColor, 1, Qt::DashLine);
        dash.setDashPattern({3, 3});
        p->setPen(dash);
        p->drawLine(QPointF(x, 0), QPointF(x, h));
        if (!m_flags) continue;
        const QString text = QStringLiteral("%1 · %2").arg(i + 1).arg(m.value("name").toString());
        // As wide as the name, but not over the next marker's flag
        double room = w - x;
        for (int k = i + 1; k < m_markers.size(); ++k) {
            const double nt = m_markers[k].toMap().value("time").toDouble();
            if (nt >= from && nt <= to) {
                room = std::min(room, std::round(xAt(nt)) - x - 3);
                break;
            }
        }
        const double tw = std::min(fm.horizontalAdvance(text) + 10, std::max(24.0, room));
        const QRectF flag(x, m_flagsAtBottom ? h - 18 : 2, tw, 17);
        p->fillRect(flag, m_markerColor);
        p->setPen(m_markerTextColor);
        p->drawText(flag.adjusted(5, 0, -3, 0), Qt::AlignVCenter | Qt::AlignLeft, fm.elidedText(text, Qt::ElideRight, tw - 8));
    }
    if (!m_noiseLabel.isEmpty() && m_noiseFrom >= 0) {
        const double x = xAt(m_noiseFrom);
        const double tw = fm.horizontalAdvance(m_noiseLabel) + 10;
        const QRectF flag(x, 2, tw, 17);
        p->fillRect(flag, m_markerColor);
        p->setPen(m_markerTextColor);
        p->drawText(flag.adjusted(5, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, m_noiseLabel);
    }

    // The playhead
    const double now = m_live ? Recorder::instance()->elapsed() : m_position;
    if (now >= 0 && now >= from && now <= to) p->fillRect(QRectF(std::round(xAt(now)) - 1, 0, 2, h), m_playheadColor);
}
}
