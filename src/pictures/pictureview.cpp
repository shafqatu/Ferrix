#include "pictureview.h"

#include "images.h"

#include <QDateTime>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QNativeGestureEvent>
#include <QQuickWindow>
#include <QSGImageNode>
#include <QSGTexture>
#include <QtConcurrent>
#include <cmath>

namespace Pictures
{
namespace
{
const qint64 kCacheBytes = 768LL * 1024 * 1024;
const int kCacheEntries = 8;
const qreal kMinZoom = 0.01, kMaxZoom = 64.0;

QString keyFor(const QString &path, int page, bool full)
{
    const QFileInfo fi(path);
    return path + '#' + QString::number(page) + '#' + QString::number(fi.lastModified().toMSecsSinceEpoch()) + '#'
           + QString::number(fi.size()) + (full ? QStringLiteral("#full") : QString());
}

qint64 costOf(const Loaded &l)
{
    qint64 c = 0;
    for (const Frame &f : l.frames) c += f.image.sizeInBytes();
    return c;
}
}

// ---- the cache -------------------------------------------------------------------------------

PictureCache *PictureCache::instance()
{
    static PictureCache cache;
    return &cache;
}

LoadedPtr PictureCache::find(const QString &path, int page) const
{
    const QString key = keyFor(path, page, false);
    for (const Entry &e : m_entries)
        if (e.key == key) return e.value;
    return nullptr;
}

void PictureCache::insert(const QString &key, LoadedPtr value)
{
    for (int i = 0; i < m_entries.size(); ++i)
        if (m_entries[i].key == key) { m_entries.removeAt(i); break; }
    m_entries.append({key, value, costOf(*value)});
    qint64 total = 0;
    for (const Entry &e : m_entries) total += e.cost;
    while (m_entries.size() > 1 && (m_entries.size() > kCacheEntries || total > kCacheBytes)) {
        total -= m_entries.first().cost;
        m_entries.removeFirst();
    }
}

void PictureCache::request(const QString &path, int page, QObject *context, std::function<void(LoadedPtr)> done)
{
    const bool full = page < 0;           // page -1 - n: the full-size version of page n
    const int realPage = full ? -page - 1 : page;
    const QString key = keyFor(path, realPage, full);
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].key != key) continue;
        const Entry e = m_entries.takeAt(i);
        m_entries.append(e);              // used: most recent
        if (done) QMetaObject::invokeMethod(context ? context : this, [done, v = e.value] { done(v); }, Qt::QueuedConnection);
        return;
    }
    const bool started = m_waiting.contains(key);
    m_waiting[key].append({QPointer<QObject>(context), context != nullptr, std::move(done)});
    if (started) return;
    auto *watcher = new QFutureWatcher<LoadedPtr>(this);
    connect(watcher, &QFutureWatcher<LoadedPtr>::finished, this, [this, watcher, key] {
        LoadedPtr v = watcher->result();
        watcher->deleteLater();
        if (v->error.isEmpty()) insert(key, v);
        const auto waiting = m_waiting.take(key);
        // A view that went away meanwhile isn't called
        for (const Waiter &w : waiting)
            if (w.fn && (!w.hadContext || !w.context.isNull())) w.fn(v);
    });
    watcher->setFuture(QtConcurrent::run([path, realPage, full] { return LoadedPtr(std::make_shared<Loaded>(load(path, realPage, full ? -1 : 0))); }));
}

void PictureCache::prefetch(const QStringList &paths)
{
    for (const QString &p : paths)
        if (!p.isEmpty() && !find(p, 0) && !m_waiting.contains(keyFor(p, 0, false))) request(p, 0, this, nullptr);
}

void PictureCache::forget(const QString &path)
{
    const QString prefix = path + '#';
    m_entries.removeIf([&](const Entry &e) { return e.key.startsWith(prefix); });
}

// ---- the view --------------------------------------------------------------------------------

PictureView::PictureView(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    setAcceptedMouseButtons(Qt::LeftButton);
    setAcceptTouchEvents(true);
    setClip(true);
    m_frameTimer.setSingleShot(true);
    connect(&m_frameTimer, &QTimer::timeout, this, [this] {
        if (!m_playing || frameCount() < 2) return;
        int next = m_frame + 1;
        if (next >= frameCount()) {
            ++m_loopsDone;
            if (loops() >= 0 && m_loopsDone > loops() && loops() != 0) { setPlaying(false); return; }
            next = 0;
        }
        m_frame = next;
        m_texDirty = true;
        emit frameChanged();
        update();
        m_frameTimer.start(qMax(10, int(frameDelay() / m_speed)));
    });
    m_fullTimer.setSingleShot(true);
    m_fullTimer.setInterval(350);
    connect(&m_fullTimer, &QTimer::timeout, this, &PictureView::maybeLoadFull);
}

PictureView::~PictureView() = default;

void PictureView::setSource(const QString &path)
{
    if (path == m_source) return;
    m_source = path;
    m_page = 0;
    m_given = QImage();
    emit sourceChanged();
    startLoad();
}

void PictureView::setPage(int page)
{
    if (page == m_page) return;
    m_page = page;
    emit sourceChanged();
    startLoad();
}

void PictureView::reload()
{
    PictureCache::instance()->forget(m_source);
    startLoad();
}

void PictureView::setImage(const QImage &image)
{
    const bool sizeChanged = image.size() != m_given.size();
    m_given = image;
    m_loaded.reset();
    m_source.clear();
    m_error.clear();
    m_loading = false;
    m_levelsFrame = -1;
    m_texDirty = true;
    m_frame = 0;
    emit imageChanged();
    emit stateChanged();
    if (sizeChanged) fit();
    else update();
}

void PictureView::startLoad()
{
    m_frameTimer.stop();
    m_full = false;
    m_svgSharp = QImage();
    m_svgSharpZoom = 0;
    if (m_source.isEmpty()) {
        m_loaded.reset();
        m_loading = false;
        m_error.clear();
        m_levels.clear();
        m_texDirty = true;
        emit stateChanged();
        update();
        return;
    }
    const quint64 ticket = ++m_ticket;
    if (LoadedPtr hit = PictureCache::instance()->find(m_source, m_page)) {
        takeLoaded(hit);
        return;
    }
    m_loading = true;
    emit stateChanged();
    PictureCache::instance()->request(m_source, m_page, this, [this, ticket](LoadedPtr l) {
        if (ticket == m_ticket) takeLoaded(l);
    });
}

void PictureView::takeLoaded(LoadedPtr l)
{
    m_loading = false;
    m_loaded = l;
    m_error = l->error;
    m_frame = 0;
    m_loopsDone = 0;
    m_levelsFrame = -1;
    m_texDirty = true;
    emit stateChanged();
    emit frameChanged();
    m_fitted = true;
    m_centre = {0.5, 0.5};
    m_zoom = fitZoom();
    if (m_partner && m_partner->m_fitted == false) tellPartner();
    emit viewChanged();
    if (animated()) {
        // Small copies of the frames for the frames bar
        QList<QImage> small;
        for (const Frame &f : l->frames) small << f.image.scaled(124, 80, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        FrameProvider::setFrames(m_source, small);
        setPlaying(true);
    }
    else if (m_playing) { m_playing = false; emit playingChanged(); }
    update();
    emit loaded();
}

QSize PictureView::imageSize() const
{
    if (!m_given.isNull()) return m_given.size();
    return m_loaded && m_loaded->error.isEmpty() ? m_loaded->size : QSize();
}

bool PictureView::hasAlpha() const
{
    if (!m_given.isNull()) return m_given.hasAlphaChannel();
    return m_loaded && m_loaded->hasAlpha;
}

QImage PictureView::frameImage() const
{
    if (!m_given.isNull()) return m_given;
    if (!m_loaded || m_loaded->frames.isEmpty()) return {};
    if (!m_svgSharp.isNull()) return m_svgSharp;
    return m_loaded->frames.at(qBound(0, m_frame, int(m_loaded->frames.size()) - 1)).image;
}

QImage PictureView::currentImage() const
{
    return frameImage();
}

int PictureView::frameDelay() const
{
    if (!m_loaded || m_loaded->frames.isEmpty()) return 0;
    return m_loaded->frames.at(qBound(0, m_frame, int(m_loaded->frames.size()) - 1)).delay;
}

void PictureView::setFrame(int f)
{
    if (frameCount() == 0) return;
    f = qBound(0, f, frameCount() - 1);
    if (f == m_frame) return;
    m_frame = f;
    m_texDirty = true;
    emit frameChanged();
    update();
}

void PictureView::stepFrame(int delta)
{
    if (frameCount() < 2) return;
    setPlaying(false);
    setFrame((m_frame + delta + frameCount()) % frameCount());
}

void PictureView::setPlaying(bool on)
{
    on = on && frameCount() > 1;
    if (on == m_playing) return;
    m_playing = on;
    m_loopsDone = 0;
    if (on) m_frameTimer.start(qMax(10, int(frameDelay() / m_speed)));
    else m_frameTimer.stop();
    emit playingChanged();
}

void PictureView::setSpeed(qreal s)
{
    s = qBound(0.1, s, 8.0);
    if (qFuzzyCompare(s, m_speed)) return;
    m_speed = s;
    emit playingChanged();
}

qreal PictureView::dpr() const
{
    return window() ? window()->effectiveDevicePixelRatio() : 1.0;
}

qreal PictureView::fitZoom() const
{
    const QSize s = imageSize();
    if (s.isEmpty() || width() <= 2 * m_margin || height() <= 2 * m_margin) return 1.0;
    const qreal r = qMin((width() - 2 * m_margin) * dpr() / s.width(), (height() - 2 * m_margin) * dpr() / s.height());
    const bool vector = m_loaded && m_loaded->vector;
    // Small pictures are shown at their real size, not blown up (drawings are drawn bigger)
    return vector ? r : qMin(1.0, r);
}

void PictureView::setMargin(qreal m)
{
    if (qFuzzyCompare(m, m_margin)) return;
    m_margin = m;
    if (m_fitted) m_zoom = fitZoom();
    emit viewChanged();
    update();
}

void PictureView::setInteractive(bool on)
{
    if (on == m_interactive) return;
    m_interactive = on;
    setAcceptedMouseButtons(on ? Qt::LeftButton : Qt::NoButton);
    emit interactiveChanged();
}

void PictureView::setPartner(PictureView *p)
{
    if (p == m_partner) return;
    m_partner = p;
    emit partnerChanged();
}

QRectF PictureView::pictureRect() const
{
    const QSize s = imageSize();
    if (s.isEmpty()) return {};
    const qreal w = s.width() * m_zoom / dpr(), h = s.height() * m_zoom / dpr();
    return QRectF(width() / 2 - m_centre.x() * w, height() / 2 - m_centre.y() * h, w, h);
}

QRectF PictureView::visibleArea() const
{
    const QRectF r = pictureRect();
    if (r.isEmpty()) return {};
    const QRectF v = r.intersected(QRectF(0, 0, width(), height()));
    return QRectF((v.x() - r.x()) / r.width(), (v.y() - r.y()) / r.height(), v.width() / r.width(), v.height() / r.height());
}

QPointF PictureView::toPicture(QPointF p) const
{
    const QRectF r = pictureRect();
    if (r.isEmpty()) return {};
    return QPointF((p.x() - r.x()) / r.width(), (p.y() - r.y()) / r.height());
}

QPointF PictureView::fromPicture(QPointF f) const
{
    const QRectF r = pictureRect();
    return QPointF(r.x() + f.x() * r.width(), r.y() + f.y() * r.height());
}

void PictureView::clampCentre()
{
    const QSize s = imageSize();
    if (s.isEmpty()) return;
    const qreal w = s.width() * m_zoom / dpr(), h = s.height() * m_zoom / dpr();
    auto clampAxis = [](qreal c, qreal shown, qreal room) {
        if (shown <= room) return 0.5;
        const qreal half = room / 2 / shown;
        return qBound(half, c, 1.0 - half);
    };
    m_centre = QPointF(clampAxis(m_centre.x(), w, width()), clampAxis(m_centre.y(), h, height()));
}

void PictureView::changed(bool fromPartner)
{
    clampCentre();
    emit viewChanged();
    update();
    if (!fromPartner) tellPartner();
    if (m_loaded && (m_loaded->preview || m_loaded->vector)) m_fullTimer.start();
}

void PictureView::tellPartner()
{
    if (!m_partner || m_syncing) return;
    m_partner->m_syncing = true;
    m_partner->m_fitted = m_fitted;
    m_partner->m_zoom = m_fitted ? m_partner->fitZoom() : m_partner->fitZoom() * (m_zoom / qMax(1e-6, fitZoom()));
    m_partner->m_centre = m_centre;
    m_partner->changed(true);
    m_partner->m_syncing = false;
}

void PictureView::fit()
{
    m_fitted = true;
    m_zoom = fitZoom();
    m_centre = {0.5, 0.5};
    changed();
}

void PictureView::zoomTo(qreal z)
{
    zoomAt(z / qMax(1e-6, m_zoom), QPointF(width() / 2, height() / 2));
}

void PictureView::realSize(QPointF at)
{
    if (at.x() < 0) at = QPointF(width() / 2, height() / 2);
    zoomAt(1.0 / qMax(1e-6, m_zoom), at);
}

void PictureView::zoomAt(qreal factor, QPointF at)
{
    if (imageSize().isEmpty()) return;
    const QPointF before = toPicture(at);
    const qreal z = qBound(qMin(kMinZoom, fitZoom()), m_zoom * factor, kMaxZoom);
    if (qFuzzyCompare(z, m_zoom)) return;
    m_zoom = z;
    m_fitted = qAbs(m_zoom - fitZoom()) < 1e-4;
    // Keep the picture point under the pointer where it was
    const QSize s = imageSize();
    const qreal w = s.width() * m_zoom / dpr(), h = s.height() * m_zoom / dpr();
    m_centre = QPointF(before.x() - (at.x() - width() / 2) / w, before.y() - (at.y() - height() / 2) / h);
    changed();
}

// Steps people expect: …, 25, 33, 50, 67, 100, 150, 200, 300, 400 … percent
void PictureView::zoomIn()
{
    static const qreal steps[] = {0.05, 0.1, 0.125, 0.25, 0.333, 0.5, 0.667, 1, 1.5, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64};
    for (qreal s : steps)
        if (s > m_zoom * 1.01) { zoomTo(s); return; }
}

void PictureView::zoomOut()
{
    static const qreal steps[] = {64, 48, 32, 24, 16, 12, 8, 6, 4, 3, 2, 1.5, 1, 0.667, 0.5, 0.333, 0.25, 0.125, 0.1, 0.05};
    const qreal fz = fitZoom();
    for (qreal s : steps)
        if (s < m_zoom * 0.99) {
            if (s < fz && m_zoom > fz * 1.01) { fit(); return; }
            zoomTo(s);
            return;
        }
}

void PictureView::panBy(qreal dx, qreal dy)
{
    const QSize s = imageSize();
    if (s.isEmpty()) return;
    const qreal w = s.width() * m_zoom / dpr(), h = s.height() * m_zoom / dpr();
    m_centre -= QPointF(dx / w, dy / h);
    m_fitted = false;
    changed();
}

void PictureView::geometryChange(const QRectF &n, const QRectF &o)
{
    QQuickItem::geometryChange(n, o);
    if (n.size() == o.size()) return;
    if (m_fitted) m_zoom = fitZoom();
    clampCentre();
    emit viewChanged();
    update();
}

// The full-size picture when zoomed past a preview; an SVG drawn again at the zoom shown
void PictureView::maybeLoadFull()
{
    if (!m_loaded || m_source.isEmpty() || m_loaded->frames.isEmpty()) return;
    const QImage &shown = m_loaded->frames.first().image;
    const qreal needed = m_loaded->size.width() * m_zoom;      // screen pixels across
    if (m_loaded->vector) {
        const QRectF area = visibleArea();
        const qreal want = qMin<qreal>(needed, 8192.0 / qMax<qreal>(0.05, area.width()));
        if (want <= shown.width() * 1.05 || (m_svgSharpZoom > 0 && qAbs(want - m_svgSharp.width()) < m_svgSharp.width() * 0.1)) return;
        const QSize size = m_loaded->size.scaled(QSize(qRound(qMin<qreal>(want, 8192)), qRound(qMin<qreal>(want, 8192))), Qt::KeepAspectRatio);
        const quint64 ticket = m_ticket;
        const QString path = m_source;
        auto *w = new QFutureWatcher<QImage>(this);
        connect(w, &QFutureWatcher<QImage>::finished, this, [this, w, ticket] {
            const QImage img = w->result();
            w->deleteLater();
            if (ticket != m_ticket || img.isNull()) return;
            m_svgSharp = img;
            m_svgSharpZoom = m_zoom;
            m_levelsFrame = -1;
            m_texDirty = true;
            update();
        });
        w->setFuture(QtConcurrent::run([path, size] { return renderSvg(path, size); }));
        return;
    }
    if (!m_loaded->preview || m_full || needed <= shown.width() * 1.05) return;
    const quint64 ticket = m_ticket;
    m_loading = true;
    emit stateChanged();
    PictureCache::instance()->request(m_source, -m_page - 1, this, [this, ticket](LoadedPtr l) {
        if (ticket != m_ticket) return;
        m_loading = false;
        if (l->error.isEmpty() && !l->frames.isEmpty()) {
            m_loaded = l;
            m_full = true;
            m_levelsFrame = -1;
            m_texDirty = true;
            update();
        }
        emit stateChanged();
    });
}

void PictureView::rebuildPyramid()
{
    m_levels.clear();
    const QImage base = frameImage();
    if (base.isNull()) return;
    m_levels.append(base);
    QImage level = base;
    while (level.width() > 512 && level.height() > 512 && m_levels.size() < 8) {
        level = level.scaled(level.width() / 2, level.height() / 2, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        m_levels.append(level);
    }
    m_levelsFrame = m_frame;
}

const QImage &PictureView::levelFor(qreal shownScale, qreal *levelScale) const
{
    // The smallest copy still at least as big as it's shown
    const qreal baseW = m_levels.first().width();
    int pick = 0;
    for (int i = 1; i < m_levels.size(); ++i)
        if (m_levels[i].width() >= baseW * shownScale) pick = i;
    *levelScale = m_levels[pick].width() / baseW;
    return m_levels[pick];
}

QSGNode *PictureView::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGImageNode *>(old);
    const QImage base = frameImage();
    if (base.isNull() || !window()) {
        delete node;
        return nullptr;
    }
    // Moving pictures are shown frame by frame without a pyramid (they're small)
    const bool moving = frameCount() > 1;
    if (moving) {
        m_levels = {base};
        m_levelsFrame = m_frame;
    } else if (m_levelsFrame != m_frame || m_levels.isEmpty() || m_levels.first().cacheKey() != base.cacheKey()) {
        rebuildPyramid();
        m_texDirty = true;
    }
    const QRectF pic = pictureRect();
    const QSize full = imageSize();
    // How big each pixel of `base` is shown, in device pixels
    const qreal shown = pic.width() * dpr() / base.width();
    qreal levelScale = 1;
    const QImage &img = levelFor(shown, &levelScale);

    if (!node) {
        node = window()->createImageNode();
        node->setOwnsTexture(true);
        m_texDirty = true;
    }
    if (m_texDirty || !node->texture() || node->texture()->textureSize() != img.size()) {
        node->setTexture(window()->createTextureFromImage(img));
        m_texDirty = false;
    }
    Q_UNUSED(full);
    // Only the part on screen
    const QRectF visible = pic.intersected(QRectF(0, 0, width(), height()));
    if (visible.isEmpty()) {
        node->setRect(QRectF());
        return node;
    }
    const qreal sx = img.width() / pic.width(), sy = img.height() / pic.height();
    node->setSourceRect(QRectF((visible.x() - pic.x()) * sx, (visible.y() - pic.y()) * sy, visible.width() * sx, visible.height() * sy));
    node->setRect(visible);
    // Pixels sharp when zoomed in far; smooth otherwise
    node->setFiltering(shown / levelScale >= 2.0 ? QSGTexture::Nearest : QSGTexture::Linear);
    node->setMipmapFiltering(QSGTexture::None);
    return node;
}

// ---- pointer and gestures --------------------------------------------------------------------

void PictureView::wheelEvent(QWheelEvent *e)
{
    if (!m_interactive || imageSize().isEmpty()) { e->ignore(); return; }
    const QPoint px = e->pixelDelta();
    const QPoint ang = e->angleDelta();
    // A touchpad's two-finger scroll moves the picture; a mouse wheel, or Ctrl, zooms
    if (!px.isNull() && !(e->modifiers() & Qt::ControlModifier)) {
        if (m_fitted && !(e->modifiers() & Qt::ShiftModifier)) { e->ignore(); return; }   // the page's own scrolling (next picture)
        panBy(px.x(), px.y());
    } else {
        const qreal steps = (ang.y() != 0 ? ang.y() : ang.x()) / 120.0;
        zoomAt(std::pow(1.25, steps), e->position());
    }
    e->accept();
}

void PictureView::mousePressEvent(QMouseEvent *e)
{
    m_pressPos = m_lastPos = e->position();
    m_dragged = false;
    e->accept();
}

void PictureView::mouseMoveEvent(QMouseEvent *e)
{
    const QPointF d = e->position() - m_lastPos;
    if (!m_dragged && (e->position() - m_pressPos).manhattanLength() < 4) return;
    m_dragged = true;
    m_lastPos = e->position();
    const QRectF r = pictureRect();
    if (r.width() > width() + 0.5 || r.height() > height() + 0.5) {
        setCursor(Qt::ClosedHandCursor);
        panBy(d.x(), d.y());
    }
}

void PictureView::mouseReleaseEvent(QMouseEvent *e)
{
    unsetCursor();
    if (!m_dragged) emit clicked(e->position());
    m_dragged = false;
}

void PictureView::mouseDoubleClickEvent(QMouseEvent *e)
{
    emit doubleClicked(e->position());
    if (!m_interactive) return;
    if (m_fitted && fitZoom() < 0.999) realSize(e->position());
    else fit();
}

void PictureView::touchEvent(QTouchEvent *e)
{
    const auto &pts = e->points();
    if (pts.size() == 2) {
        const qreal dist = QLineF(pts[0].position(), pts[1].position()).length();
        const QPointF mid = (pts[0].position() + pts[1].position()) / 2;
        if (m_pinchStart <= 0 || e->type() == QEvent::TouchBegin) m_pinchStart = dist;
        else if (dist > 1) {
            zoomAt(dist / m_pinchStart, mid);
            m_pinchStart = dist;
        }
        e->accept();
        return;
    }
    m_pinchStart = 0;
    if (pts.size() == 1) {
        const QEventPoint &p = pts[0];
        if (e->type() == QEvent::TouchUpdate) panBy(p.position().x() - p.lastPosition().x(), p.position().y() - p.lastPosition().y());
        e->accept();
        return;
    }
    QQuickItem::touchEvent(e);
}

bool PictureView::event(QEvent *e)
{
    if (e->type() == QEvent::NativeGesture && m_interactive) {
        auto *g = static_cast<QNativeGestureEvent *>(e);
        if (g->gestureType() == Qt::ZoomNativeGesture) {
            zoomAt(1.0 + g->value(), g->position());
            return true;
        }
        if (g->gestureType() == Qt::SmartZoomNativeGesture) {
            if (m_fitted) realSize(g->position());
            else fit();
            return true;
        }
    }
    return QQuickItem::event(e);
}
}
