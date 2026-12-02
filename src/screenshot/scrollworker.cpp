#include "scrollworker.h"

#include "grabber.h"

#include <QTimer>

ScrollWorker::ScrollWorker() = default;
ScrollWorker::~ScrollWorker() = default;

void ScrollWorker::begin(const QRect &globalLogical)
{
    // The client is made here, in the worker's thread, which is where it must be used
    if (!m_grabber) m_grabber = std::make_unique<Grabber>();
    if (!m_timer) {
        m_timer = new QTimer(this);
        m_timer->setInterval(125);
        connect(m_timer, &QTimer::timeout, this, &ScrollWorker::poll);
    }
    m_rect = globalLogical;
    m_stitcher = std::make_unique<Stitcher>(30000, 240);
    m_running = true;
    poll();
    m_timer->start();
}

void ScrollWorker::poll()
{
    if (!m_running || !m_grabber) return;
    const Grab g = m_grabber->region(m_rect, 0);
    if (!g.ok()) {
        m_running = false;
        m_timer->stop();
        emit failed(g.error);
        return;
    }
    m_scale = g.scale;
    const Stitcher::Step step = m_stitcher->add(g.image);
    if (step == Stitcher::Full) m_timer->stop();
    const QSize px = m_stitcher->size();
    const QSize logical(qRound(px.width() / m_scale), qRound(px.height() / m_scale));
    // Unchanged screens aren't worth a new preview
    const QImage preview = (step == Stitcher::First || step == Stitcher::Joined) ? m_stitcher->preview() : QImage();
    emit progress(preview, m_stitcher->screens(), logical, int(step), m_stitcher->frames());
}

void ScrollWorker::finish()
{
    if (m_timer) m_timer->stop();
    if (!m_stitcher || !m_running) { emit finished(QImage()); return; }
    m_running = false;
    // One last look, so what's on screen when Done is pressed is in
    if (m_grabber) {
        const Grab g = m_grabber->region(m_rect, 0);
        if (g.ok()) m_stitcher->add(g.image);
    }
    QImage result = m_stitcher->result();
    result.setDevicePixelRatio(m_scale);
    m_stitcher.reset();
    emit finished(result);
}

void ScrollWorker::cancel()
{
    if (m_timer) m_timer->stop();
    m_running = false;
    m_stitcher.reset();
}
