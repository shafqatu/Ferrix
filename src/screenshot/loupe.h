#pragma once
// The magnifier: a few screen pixels around the pointer, each drawn as a
// square, with the centre one ringed. It reads the frozen screen, so what it
// shows is exactly what will be taken (and the colour that will be copied).
#include <QColor>
#include <QImage>
#include <QPoint>
#include <QQuickPaintedItem>
#include <QRect>

class Loupe : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)     // ShotImages key
    Q_PROPERTY(int generation READ generation WRITE setGeneration NOTIFY sourceChanged)
    Q_PROPERTY(QPoint pixel READ pixel WRITE setPixel NOTIFY pixelChanged)          // centre, in picture pixels
    Q_PROPERTY(int cells READ cells WRITE setCells NOTIFY lookChanged)              // odd: 9, 11
    Q_PROPERTY(QColor ring READ ring WRITE setRing NOTIFY lookChanged)
    Q_PROPERTY(bool round READ round WRITE setRound NOTIFY lookChanged)
    Q_PROPERTY(QRect dimRect READ dimRect WRITE setDimRect NOTIFY lookChanged)      // picture pixels; outside is dimmed
    Q_PROPERTY(QColor dimColor READ dimColor WRITE setDimColor NOTIFY lookChanged)
    Q_PROPERTY(QColor colour READ colour NOTIFY pixelChanged)                       // the centre pixel
    Q_PROPERTY(QString hex READ hex NOTIFY pixelChanged)
    Q_PROPERTY(QSize pictureSize READ pictureSize NOTIFY sourceChanged)

  public:
    explicit Loupe(QQuickItem *parent = nullptr);
    void paint(QPainter *p) override;

    QString source() const { return m_source; }
    void setSource(const QString &s);
    int generation() const { return m_generation; }
    void setGeneration(int g);
    QPoint pixel() const { return m_pixel; }
    void setPixel(const QPoint &p);
    int cells() const { return m_cells; }
    void setCells(int c);
    QColor ring() const { return m_ring; }
    void setRing(const QColor &c);
    bool round() const { return m_round; }
    void setRound(bool r);
    QRect dimRect() const { return m_dimRect; }
    void setDimRect(const QRect &r);
    QColor dimColor() const { return m_dimColor; }
    void setDimColor(const QColor &c);
    QColor colour() const;
    QString hex() const;
    QSize pictureSize() const { return m_image.size(); }

  signals:
    void sourceChanged();
    void pixelChanged();
    void lookChanged();

  private:
    void load();
    QString m_source;
    int m_generation = 0;
    QImage m_image;
    QPoint m_pixel;
    int m_cells = 9;
    QColor m_ring = QColor("#DC2626");
    bool m_round = true;
    QRect m_dimRect;
    QColor m_dimColor = QColor(15, 23, 42, 72);
};
