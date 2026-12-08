#pragma once
// The picture on screen: the camera's newest frame (Pw), or a still picture
// (--screenshot's drawn scenes), filling the item (cut to fit, never
// stretched). As in a mirror: a Scale transform in QML (every renderer has it).
#include <QImage>
#include <QQuickItem>
#include <QtQml/qqmlregistration.h>

namespace Cam
{
class CameraView : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool mirrored READ mirrored WRITE setMirrored NOTIFY changed)
    Q_PROPERTY(bool live READ live WRITE setLive NOTIFY changed)
    // A still picture's path (used when not live)
    Q_PROPERTY(QString still READ still WRITE setStill NOTIFY changed)
    Q_PROPERTY(bool hasPicture READ hasPicture NOTIFY pictureChanged)
    Q_PROPERTY(QSize pictureSize READ pictureSize NOTIFY pictureChanged)

  public:
    explicit CameraView(QQuickItem *parent = nullptr);
    bool mirrored() const { return m_mirrored; }
    void setMirrored(bool on);
    bool live() const { return m_live; }
    void setLive(bool on);
    QString still() const { return m_still; }
    void setStill(const QString &path);
    bool hasPicture() const { return !m_image.isNull(); }
    QSize pictureSize() const { return m_image.size(); }

  signals:
    void changed();
    void pictureChanged();

  protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;

  private:
    void take();
    QImage m_image;
    bool m_fresh = false;
    bool m_mirrored = false;
    bool m_live = true;
    QString m_still;
    QMetaObject::Connection m_conn;
};
}
