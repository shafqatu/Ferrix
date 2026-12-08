#include "view.h"
#include "pw.h"

#include <QQuickWindow>
#include <QSGSimpleTextureNode>

namespace Cam
{
CameraView::CameraView(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    setLive(true);
}

void CameraView::setMirrored(bool on)
{
    if (on == m_mirrored) return;
    m_mirrored = on;
    emit changed();
    update();
}

void CameraView::setLive(bool on)
{
    if (on == m_live && (m_conn || !on)) return;
    m_live = on;
    disconnect(m_conn);
    if (on) m_conn = connect(Pw::instance(), &Pw::frameArrived, this, &CameraView::take);
    else setStill(m_still);
    emit changed();
}

void CameraView::setStill(const QString &path)
{
    m_still = path;
    if (!m_live) {
        const bool had = !m_image.isNull();
        m_image = path.isEmpty() ? QImage() : QImage(path).convertToFormat(QImage::Format_RGB32);
        m_fresh = true;
        if (had || !m_image.isNull()) emit pictureChanged();
        update();
    }
    emit changed();
}

void CameraView::take()
{
    const QImage img = Pw::instance()->latest();
    if (img.isNull()) return;
    const bool sizeChanged = img.size() != m_image.size();
    m_image = img;
    m_fresh = true;
    if (sizeChanged) emit pictureChanged();
    update();
}

QSGNode *CameraView::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGSimpleTextureNode *>(old);
    if (m_image.isNull() || width() <= 0 || height() <= 0) {
        delete node;
        return nullptr;
    }
    if (!node) {
        node = new QSGSimpleTextureNode;
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
    }
    if (m_fresh || !node->texture()) {
        if (QSGTexture *t = window()->createTextureFromImage(m_image)) node->setTexture(t);
        m_fresh = false;
    }
    // Cut to fill: the middle of the picture, as wide as the item allows
    const double iw = m_image.width(), ih = m_image.height();
    const double scale = std::max(width() / iw, height() / ih);
    const double sw = width() / scale, sh = height() / scale;
    node->setSourceRect(QRectF((iw - sw) / 2, (ih - sh) / 2, sw, sh));
    node->setRect(boundingRect());
    return node;
}
}
