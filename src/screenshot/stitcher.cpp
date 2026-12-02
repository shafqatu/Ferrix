#include "stitcher.h"

#include <QHash>
#include <QPainter>
#include <QtMath>

Stitcher::Stitcher(int maxHeight, int previewWidth) : m_maxHeight(maxHeight), m_previewWidth(previewWidth) {}

Stitcher::Rows Stitcher::hashRows(const QImage &f) const
{
    Rows r;
    const int w = f.width(), h = f.height();
    // Leave out the right edge where a scroll bar moves (it changes on every
    // scroll and would spoil otherwise identical rows)
    const int edge = w > 64 ? qMin(48, w / 8) : 0;
    const int bandW = w - edge;
    r.full.resize(h);
    r.band.resize(h);
    r.plain.resize(h);
    for (int y = 0; y < h; ++y) {
        const auto *line = reinterpret_cast<const quint32 *>(f.constScanLine(y));
        r.full[y] = qHashBits(line, size_t(w) * 4, 0x9e3779b9);
        r.band[y] = qHashBits(line, size_t(bandW) * 4, 0x85ebca6b);
        bool plain = true;
        for (int x = 1; x < bandW && plain; ++x) plain = line[x] == line[0];
        r.plain[y] = plain;
    }
    return r;
}

QImage Stitcher::scaledStrip(const QImage &strip) const
{
    if (strip.isNull() || strip.height() == 0) return {};
    const qreal f = qreal(m_previewWidth) / strip.width();
    const int h = qMax(1, qRound(strip.height() * f));
    return strip.scaled(m_previewWidth, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

Stitcher::Step Stitcher::add(const QImage &input)
{
    const QImage frame = input.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    m_lastRows = 0;
    if (m_frames == 0) {
        m_first = frame;
        m_prev = frame;
        m_prevRows = hashRows(frame);
        m_frames = 1;
        return First;
    }
    if (frame.size() != m_prev.size()) return Lost;

    const Rows rows_ = hashRows(frame);
    const int H = frame.height(), W = frame.width();

    // A fixed header and footer: rows identical in place
    int top = 0;
    while (top < H && rows_.full[top] == m_prevRows.full[top]) ++top;
    if (top >= H) return Same;
    int bottom = 0;
    while (bottom < H - top && rows_.full[H - 1 - bottom] == m_prevRows.full[H - 1 - bottom]) ++bottom;
    const int M = H - top - bottom;
    if (M < 4) return Same;     // a few rows changed in place (a blinking caret, a clock)

    // How far it scrolled: the offset d where row top+k of this frame equals
    // row top+k+d of the last. Blank rows that meet blank rows say nothing
    // either way and are left out of the count.
    const int minOverlap = qMin(M / 2, qMax(8, M / 10));
    int bestD = 0, bestN = 0;
    double bestRatio = -1;
    for (int d = -(M - minOverlap); d <= M - minOverlap; ++d) {
        const int k0 = qMax(0, -d), k1 = M - qMax(0, d);
        int n = 0, m = 0;
        for (int k = k0; k < k1; ++k) {
            const int fr = top + k, pr = top + k + d;
            const bool same = rows_.band[fr] == m_prevRows.band[pr];
            if (same && rows_.plain[fr] && m_prevRows.plain[pr]) continue;
            ++n;
            if (same) ++m;
        }
        if (n < 3) continue;
        const double ratio = double(m) / n;
        // The best agreement wins; on a tie, the larger overlap (the smaller move)
        if (ratio > bestRatio + 1e-9 || (qAbs(ratio - bestRatio) <= 1e-9 && n > bestN)) {
            bestRatio = ratio;
            bestN = n;
            bestD = d;
        }
    }
    if (bestRatio < 0.92) return Lost;
    if (bestD == 0) return Same;
    if (bestD < 0) return Up;

    const int d = bestD;
    if (!m_split) {
        // The first frame becomes header + body; its footer is replaced by the newest
        m_header = m_first.copy(0, 0, W, top);
        const QImage body = m_first.copy(0, top, W, H - bottom - top);
        m_body = {body};
        m_bodyHeight = body.height();
        m_pHeader = scaledStrip(m_header);
        m_pBody = {scaledStrip(body)};
        m_endRow = H - bottom;
        m_first = QImage();
        m_split = true;
    }
    // The joined picture ends at row m_endRow of the last frame, which is row
    // m_endRow - d of this one. New rows run from there to this frame's footer.
    // (Measured this way, a footer that looks taller or shorter from one pair
    // to the next, when blank rows meet blank rows above it, neither repeats
    // rows nor drops them.)
    const int start = qMax(top, m_endRow - d);
    const int end = H - bottom;
    const int rows = qMax(0, end - start);
    const int footerFrom = qMax(end, start);
    const int height = m_header.height() + m_bodyHeight + rows + (H - footerFrom);
    if (height > m_maxHeight) return Full;
    if (rows > 0) {
        const QImage strip = frame.copy(0, start, W, rows);
        m_body << strip;
        m_bodyHeight += rows;
        m_pBody << scaledStrip(strip);
    }
    m_endRow = footerFrom;
    m_footer = frame.copy(0, footerFrom, W, H - footerFrom);
    m_pFooter = scaledStrip(m_footer);
    m_prev = frame;
    m_prevRows = rows_;
    ++m_frames;
    m_lastRows = rows;
    m_lastOffset = d;
    return Joined;
}

QSize Stitcher::size() const
{
    if (m_frames == 0) return {};
    if (!m_split) return m_first.size();
    return {m_prev.width(), m_header.height() + m_bodyHeight + m_footer.height()};
}

int Stitcher::screens() const
{
    if (m_frames == 0 || m_prev.height() == 0) return 0;
    // A couple of rows over a whole screen don't count as another screen
    return qMax(1, qCeil(double(size().height() - 2) / m_prev.height()));
}

QImage Stitcher::result() const
{
    if (m_frames == 0) return {};
    if (!m_split) return m_first;
    const QSize s = size();
    QImage out(s, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    int y = 0;
    p.drawImage(0, y, m_header);
    y += m_header.height();
    for (const QImage &strip : m_body) {
        p.drawImage(0, y, strip);
        y += strip.height();
    }
    p.drawImage(0, y, m_footer);
    p.end();
    return out;
}

QImage Stitcher::preview(int maxRows) const
{
    if (m_frames == 0) return {};
    if (!m_split) return scaledStrip(m_first);
    QList<QImage> parts;
    if (!m_pHeader.isNull()) parts << m_pHeader;
    parts += m_pBody;
    if (!m_pFooter.isNull()) parts << m_pFooter;
    int total = 0;
    for (const QImage &i : parts) total += i.height();
    const int h = qMin(total, maxRows);
    QImage out(m_previewWidth, h, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    // The newest part matters while it grows: draw from the bottom up
    int y = h;
    for (int i = parts.size() - 1; i >= 0 && y > 0; --i) {
        y -= parts.at(i).height();
        p.drawImage(0, y, parts.at(i));
    }
    p.end();
    return out;
}
