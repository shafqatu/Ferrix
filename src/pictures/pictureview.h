#pragma once
// The picture on the stage: fitted to the window or zoomed (1 = real size),
// moved by dragging, zoomed by scrolling or pinching around the pointer, and
// played frame by frame when it moves. Reads its picture on a worker thread
// (loader.h) through a small cache that also reads the next and previous
// pictures ahead, so going through a folder doesn't wait.
//
// Drawn from a pyramid of halved copies (the nearest one at least as big as
// shown), so a 50-megapixel photo fitted to the window costs no more than a
// small one, also with Qt Quick's software renderer in a VM.
//
// Two views with `partner` set zoom and move together (Compare).
// `image` shows a picture given from C++ (the editor's preview) instead of a file.
#include <QImage>
#include <QPointer>
#include <QQuickItem>
#include <QTimer>
#include <memory>

#include "loader.h"

namespace Pictures
{
using LoadedPtr = std::shared_ptr<const Loaded>;

// Pictures read lately and ahead (LRU, by path and page)
class PictureCache : public QObject
{
    Q_OBJECT
  public:
    static PictureCache *instance();
    LoadedPtr find(const QString &path, int page) const;
    // Read in the background; `done` (on the main thread) gets the result
    void request(const QString &path, int page, QObject *context, std::function<void(LoadedPtr)> done);
    Q_INVOKABLE void prefetch(const QStringList &paths);      // the next and previous pictures
    Q_INVOKABLE void forget(const QString &path);              // changed on disk (turned, renamed, deleted)
  private:
    struct Entry { QString key; LoadedPtr value; qint64 cost; };
    void insert(const QString &key, LoadedPtr value);
    QList<Entry> m_entries;                                    // most recent last
    struct Waiter { QPointer<QObject> context; bool hadContext; std::function<void(LoadedPtr)> fn; };
    QHash<QString, QList<Waiter>> m_waiting;
};

class PictureView : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(int page READ page WRITE setPage NOTIFY sourceChanged)
    Q_PROPERTY(QImage image READ image WRITE setImage NOTIFY imageChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(QString kind READ kind NOTIFY stateChanged)
    Q_PROPERTY(QSize imageSize READ imageSize NOTIFY stateChanged)
    Q_PROPERTY(int pages READ pages NOTIFY stateChanged)
    Q_PROPERTY(bool animated READ animated NOTIFY stateChanged)
    Q_PROPERTY(bool hasAlpha READ hasAlpha NOTIFY stateChanged)
    Q_PROPERTY(bool previewOnly READ previewOnly NOTIFY stateChanged)   // showing a smaller preview of a huge or raw picture
    Q_PROPERTY(qint64 bytes READ bytes NOTIFY stateChanged)
    Q_PROPERTY(int frameCount READ frameCount NOTIFY stateChanged)
    Q_PROPERTY(int frame READ frame WRITE setFrame NOTIFY frameChanged)
    Q_PROPERTY(int frameDelay READ frameDelay NOTIFY frameChanged)
    Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playingChanged)
    Q_PROPERTY(qreal speed READ speed WRITE setSpeed NOTIFY playingChanged)
    Q_PROPERTY(int loops READ loops NOTIFY stateChanged)
    Q_PROPERTY(qreal zoom READ zoom NOTIFY viewChanged)                  // 1 = one picture pixel per screen pixel
    Q_PROPERTY(qreal fitZoom READ fitZoom NOTIFY viewChanged)
    Q_PROPERTY(bool fitted READ fitted NOTIFY viewChanged)
    Q_PROPERTY(QRectF pictureRect READ pictureRect NOTIFY viewChanged)   // where the picture is, in this item
    Q_PROPERTY(QRectF visibleArea READ visibleArea NOTIFY viewChanged)   // the part shown, in fractions of the picture
    Q_PROPERTY(qreal margin READ margin WRITE setMargin NOTIFY viewChanged)
    Q_PROPERTY(bool interactive READ interactive WRITE setInteractive NOTIFY interactiveChanged)
    Q_PROPERTY(PictureView *partner READ partner WRITE setPartner NOTIFY partnerChanged)
    Q_PROPERTY(qreal dpr READ dpr NOTIFY viewChanged)

  public:
    explicit PictureView(QQuickItem *parent = nullptr);
    ~PictureView() override;

    QString source() const { return m_source; }
    void setSource(const QString &path);
    int page() const { return m_page; }
    void setPage(int page);
    QImage image() const { return m_given; }
    void setImage(const QImage &image);
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }
    QString kind() const { return m_loaded ? m_loaded->kind : QString(); }
    QSize imageSize() const;
    int pages() const { return m_loaded ? m_loaded->pages : 1; }
    bool animated() const { return m_loaded && m_loaded->animated; }
    bool hasAlpha() const;
    bool previewOnly() const { return m_loaded && m_loaded->preview && !m_full; }
    qint64 bytes() const { return m_loaded ? m_loaded->bytes : 0; }
    int frameCount() const { return m_loaded ? int(m_loaded->frames.size()) : (m_given.isNull() ? 0 : 1); }
    int frame() const { return m_frame; }
    void setFrame(int frame);
    int frameDelay() const;
    bool playing() const { return m_playing; }
    void setPlaying(bool on);
    qreal speed() const { return m_speed; }
    void setSpeed(qreal speed);
    int loops() const { return m_loaded ? m_loaded->loops : -1; }
    qreal zoom() const { return m_zoom; }
    qreal fitZoom() const;
    bool fitted() const { return m_fitted; }
    QRectF pictureRect() const;
    QRectF visibleArea() const;
    qreal margin() const { return m_margin; }
    void setMargin(qreal m);
    bool interactive() const { return m_interactive; }
    void setInteractive(bool on);
    PictureView *partner() const { return m_partner; }
    void setPartner(PictureView *p);
    qreal dpr() const;

    Q_INVOKABLE void fit();
    Q_INVOKABLE void zoomTo(qreal zoom);                         // around the middle
    Q_INVOKABLE void zoomAt(qreal factor, QPointF at);           // around a point of this item
    Q_INVOKABLE void zoomIn();
    Q_INVOKABLE void zoomOut();
    Q_INVOKABLE void realSize(QPointF at = QPointF(-1, -1));     // 100% (around `at`)
    Q_INVOKABLE void panBy(qreal dx, qreal dy);
    Q_INVOKABLE void stepFrame(int delta);
    Q_INVOKABLE QImage currentImage() const;                     // the frame shown, at its best size
    Q_INVOKABLE QPointF toPicture(QPointF itemPoint) const;      // fractions of the picture
    Q_INVOKABLE QPointF fromPicture(QPointF fraction) const;
    Q_INVOKABLE void reload();

  signals:
    void sourceChanged();
    void imageChanged();
    void stateChanged();
    void frameChanged();
    void playingChanged();
    void viewChanged();
    void interactiveChanged();
    void partnerChanged();
    void clicked(QPointF at);
    void doubleClicked(QPointF at);
    void loaded();

  protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void wheelEvent(QWheelEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void touchEvent(QTouchEvent *e) override;
    bool event(QEvent *e) override;

  private:
    void startLoad();
    void takeLoaded(LoadedPtr l);
    void rebuildPyramid();
    const QImage &levelFor(qreal shownScale, qreal *levelScale) const;
    void clampCentre();
    void changed(bool fromPartner = false);
    void tellPartner();
    void maybeLoadFull();
    QImage frameImage() const;

    QString m_source;
    int m_page = 0;
    QImage m_given;
    LoadedPtr m_loaded;
    bool m_loading = false;
    QString m_error;
    quint64 m_ticket = 0;
    bool m_full = false;                 // the full-size version replaced a preview
    QList<QImage> m_levels;              // [0] the frame at its size, then halves
    int m_levelsFrame = -1;
    bool m_texDirty = true;
    int m_frame = 0;
    bool m_playing = false;
    qreal m_speed = 1.0;
    int m_loopsDone = 0;
    QTimer m_frameTimer;
    qreal m_zoom = 1.0;
    bool m_fitted = true;
    QPointF m_centre{0.5, 0.5};          // the picture point in the middle of the view, fractions
    qreal m_margin = 0;
    bool m_interactive = true;
    QPointer<PictureView> m_partner;
    bool m_syncing = false;
    QPointF m_pressPos, m_lastPos;
    bool m_dragged = false;
    qreal m_pinchStart = 0;
    QTimer m_fullTimer;
    QImage m_svgSharp;                   // an SVG drawn again at the zoom shown
    qreal m_svgSharpZoom = 0;
};
}
