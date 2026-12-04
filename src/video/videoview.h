#pragma once
// Where the video is drawn. mpv draws each frame itself, through its render
// API, and Qt Quick shows the result:
//   VideoViewGL  with a GPU: mpv draws with OpenGL into a framebuffer that
//                Qt Quick shows (tone-mapped HDR, smooth scaling)
//   VideoViewSW  without one (Qt Quick's software renderer, as in the VMs):
//                mpv draws into memory, which becomes the item's picture
// An mpv core takes one render context at a time, so only the view the
// player names as its drawer holds one; the window's view hands it to the
// picture-in-picture view and back.
#include "player.h"

#include <QImage>
#include <QPointer>
#include <QQuickFramebufferObject>
#include <QQuickItem>

struct mpv_render_context;

namespace Video
{
class VideoViewGL : public QQuickFramebufferObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(Video::Player *player READ player WRITE setPlayer NOTIFY playerChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)   // this view draws the video

  public:
    explicit VideoViewGL(QQuickItem *parent = nullptr);
    Renderer *createRenderer() const override;

    Player *player() const { return m_player; }
    void setPlayer(Player *p);
    bool active() const { return m_active; }
    void setActive(bool on);
    bool owns() const { return m_player && m_active && m_player->drawer() == this; }

  public slots:
    void retryLater();

  signals:
    void playerChanged();
    void activeChanged();

  private:
    void claim();
    QPointer<Player> m_player;
    bool m_active = false;   // until QML says this view shows the video
};

class VideoViewSW : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(Video::Player *player READ player WRITE setPlayer NOTIFY playerChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)

  public:
    explicit VideoViewSW(QQuickItem *parent = nullptr);
    ~VideoViewSW() override;

    Player *player() const { return m_player; }
    void setPlayer(Player *p);
    bool active() const { return m_active; }
    void setActive(bool on);

  public slots:
    void frameReady();

  signals:
    void playerChanged();
    void activeChanged();

  protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &now, const QRectF &before) override;

  private:
    bool owns() const { return m_player && m_active && m_player->drawer() == this; }
    void claim();
    void makeContext();
    void freeContext();
    QPointer<Player> m_player;
    bool m_active = false;   // until QML says this view shows the video
    mpv_render_context *m_ctx = nullptr;
    QPointer<QObject> *m_cbTarget = nullptr;
    QImage m_image;
    bool m_dirty = true;
};
}
