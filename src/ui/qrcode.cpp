#include "qrcode.h"

#include <QPainter>

#include <qrencode.h>

QrCode::QrCode(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAntialiasing(false);
}

void QrCode::setText(const QString &t)
{
    if (t == m_text) return;
    m_text = t;
    m_modules.clear();
    m_size = 0;
    if (!t.isEmpty()) {
        const QByteArray utf8 = t.toUtf8();
        if (QRcode *code = QRcode_encodeString(utf8.constData(), 0, QR_ECLEVEL_M, QR_MODE_8, 1)) {
            m_size = code->width;
            m_modules.resize(m_size * m_size);
            for (int i = 0; i < m_size * m_size; ++i) m_modules[i] = char(code->data[i] & 1);
            QRcode_free(code);
        }
    }
    update();
    emit changed();
}

void QrCode::paint(QPainter *p)
{
    p->fillRect(QRectF(0, 0, width(), height()), m_light);
    if (m_size <= 0) return;
    const int n = m_size + 2 * m_quiet;
    // Whole pixels per module, centred, so the edges stay sharp
    const qreal side = qMin(width(), height());
    const int px = qMax(1, int(side / n));
    const qreal x0 = qRound((width() - px * n) / 2.0) + m_quiet * px, y0 = qRound((height() - px * n) / 2.0) + m_quiet * px;
    p->setPen(Qt::NoPen);
    p->setBrush(m_dark);
    for (int y = 0; y < m_size; ++y)
        for (int x = 0; x < m_size; ++x)
            if (m_modules[y * m_size + x]) p->drawRect(QRectF(x0 + x * px, y0 + y * px, px, px));
}
