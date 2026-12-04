#pragma once
// A QR code, drawn crisp at any size (libqrencode), for things phones scan:
// the hotspot's name and password, a VPN key. In QML: QrCode { text: …; dark: …; light: … }
#include <QColor>
#include <QQuickPaintedItem>
#include <QtQml/qqmlregistration.h>

class QrCode : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY changed)
    Q_PROPERTY(QColor dark READ dark WRITE setDark NOTIFY changed)
    Q_PROPERTY(QColor light READ light WRITE setLight NOTIFY changed)
    // The white border scanners need, in modules (4 by the standard; 0 when the item has its own)
    Q_PROPERTY(int quiet READ quiet WRITE setQuiet NOTIFY changed)
    Q_PROPERTY(bool valid READ valid NOTIFY changed)

public:
    explicit QrCode(QQuickItem *parent = nullptr);
    QString text() const { return m_text; }
    void setText(const QString &t);
    QColor dark() const { return m_dark; }
    void setDark(const QColor &c) { if (c != m_dark) { m_dark = c; update(); emit changed(); } }
    QColor light() const { return m_light; }
    void setLight(const QColor &c) { if (c != m_light) { m_light = c; update(); emit changed(); } }
    int quiet() const { return m_quiet; }
    void setQuiet(int q) { if (q != m_quiet) { m_quiet = q; update(); emit changed(); } }
    bool valid() const { return m_size > 0; }
    void paint(QPainter *painter) override;

signals:
    void changed();

private:
    QString m_text;
    QColor m_dark = Qt::black, m_light = Qt::white;
    int m_quiet = 0, m_size = 0;
    QByteArray m_modules;   // m_size × m_size, 1 = dark
};
