#pragma once
// The dotted world map with lines from this computer to the countries apps
// talked to, as on the design's board: a dot per land cell (the dots are
// drawn once into a picture and kept until the size or colour changes), a
// curved line per app, country and answer (dashed when blocked or waiting),
// a pin at each end, and a label per country placed where it doesn't cover
// another. The dots come from data/world-dots.json, which
// scripts/world-dots.py made from Natural Earth's land (public domain).
#include <QColor>
#include <QFont>
#include <QImage>
#include <QQuickPaintedItem>
#include <QVariantList>
#include <QVariantMap>

class WorldMap : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    // [{key, cc, country, x, y, state: ok | blocked | waiting, color}], in map units
    Q_PROPERTY(QVariantList links READ links WRITE setLinks NOTIFY changed)
    Q_PROPERTY(QVariantMap home READ home WRITE setHome NOTIFY changed)          // {known, x, y}
    Q_PROPERTY(QString focusKey READ focusKey WRITE setFocusKey NOTIFY changed)  // an app's key: the others are dimmed
    Q_PROPERTY(QColor dotColor MEMBER m_dotColor NOTIFY changed)
    Q_PROPERTY(QColor homeColor MEMBER m_homeColor NOTIFY changed)
    Q_PROPERTY(QColor pinRing MEMBER m_pinRing NOTIFY changed)
    Q_PROPERTY(QColor labelColor MEMBER m_labelColor NOTIFY changed)
    Q_PROPERTY(QColor haloColor MEMBER m_haloColor NOTIFY changed)   // around labels: the map's colour
    Q_PROPERTY(QColor blockedColor MEMBER m_blockedColor NOTIFY changed)
    Q_PROPERTY(QColor waitColor MEMBER m_waitColor NOTIFY changed)
    Q_PROPERTY(QColor lineColor MEMBER m_lineColor NOTIFY changed)   // if not transparent, every allowed line (Mono: black)
    Q_PROPERTY(QFont font MEMBER m_font NOTIFY changed)
    Q_PROPERTY(QString homeLabel MEMBER m_homeLabel NOTIFY changed)
    Q_PROPERTY(QRectF keepClear MEMBER m_keepClear NOTIFY changed)   // where labels mustn't go (the legend)

  public:
    explicit WorldMap(QQuickItem *parent = nullptr);
    void paint(QPainter *painter) override;

    QVariantList links() const { return m_links; }
    void setLinks(const QVariantList &links);
    QVariantMap home() const { return m_home; }
    void setHome(const QVariantMap &home);
    QString focusKey() const { return m_focus; }
    void setFocusKey(const QString &key);

  signals:
    void changed();

  private:
    qreal scale() const;
    QPointF toItem(const QPointF &map) const;
    void drawDots(QPainter *p);
    void label(QPainter *p, const QRectF &r, const QString &text, const QFont &font);

    QVariantList m_links;
    QVariantMap m_home;
    QString m_focus;
    QColor m_dotColor, m_homeColor, m_pinRing, m_labelColor, m_haloColor, m_blockedColor, m_waitColor, m_lineColor;
    QFont m_font;
    QString m_homeLabel;
    QRectF m_keepClear;
    QImage m_dots;           // the dots at the current size and colour
    QColor m_dotsColor;
};
