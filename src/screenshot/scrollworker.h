#pragma once
// Scrolling capture's worker: lives in its own thread with its own capture
// client (a capture waits about a frame, and matching rows of tall pictures
// takes a moment, neither of which should stall the overlay). About eight
// times a second it reads the chosen area and hands it to the Stitcher.
#include "stitcher.h"

#include <QImage>
#include <QObject>
#include <QRect>
#include <QSize>
#include <memory>

class Grabber;
class QTimer;

class ScrollWorker : public QObject
{
    Q_OBJECT
  public:
    ScrollWorker();
    ~ScrollWorker() override;

  public slots:
    void begin(const QRect &globalLogical);
    void finish();
    void cancel();

  signals:
    // step: a Stitcher::Step; size in logical pixels; preview is the newest part, small
    void progress(const QImage &preview, int screens, const QSize &size, int step, int frames);
    void finished(const QImage &result);
    void failed(const QString &error);

  private:
    void poll();
    std::unique_ptr<Grabber> m_grabber;
    std::unique_ptr<Stitcher> m_stitcher;
    QTimer *m_timer = nullptr;
    QRect m_rect;
    qreal m_scale = 1;
    bool m_running = false;
};
