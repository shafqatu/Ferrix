#pragma once
// Ferrix's style for Qt Widgets apps (QT_STYLE_OVERRIDE=ferrix): Qt's Fusion
// with each Ferrix theme's colours, type and corners, light or dark, so an
// app drawn with Qt Widgets (LibreOffice's Qt 6 windows in Ferrix Office)
// sits on the desktop in the person's theme rather than in Fusion's grey.
// The theme comes from the shell's settings (~/.config/ferrix/shell.json:
// theme, dark, accent), read when the style starts; a theme changed later
// shows from the app's next start.
//
//   Frosted       light slate, white fields, the blue accent, Inter, soft corners
//   Glass         charcoal (dark), light text, blue accent, soft corners
//   Gel           pale blue-grey, glossy blue selection, rounder buttons
//   Unix Classic  Motif's blue-grey, square, bevelled, IBM Plex Sans
//   Gray Classic  late-90s grey, square, bevelled, the violet selection, Chivo
//   Mono          one bit: white and black only, square, black selection
// Each theme's dark version follows the shell's night colours.
#include <QProxyStyle>
#include <QStylePlugin>

struct FerrixLook
{
    QString theme = QStringLiteral("Frosted");
    bool dark = false;
    QString accent;            // Frosted's own accent, if the person picked one
    bool square = false;       // the classic themes and Mono
    bool bevel = false;        // Unix Classic, Gray Classic
    bool mono = false;
    QString font;
    QPalette palette;
};

/** The look for a theme ("Frosted" … "Mono"), light or dark. */
FerrixLook ferrixLook(const QString &theme, bool dark, const QString &accent = QString());
/** The look the shell's settings ask for now. */
FerrixLook ferrixLookFromSettings();

class FerrixStyle : public QProxyStyle
{
    Q_OBJECT
  public:
    explicit FerrixStyle(const FerrixLook &look = ferrixLookFromSettings());
    QPalette standardPalette() const override;
    void polish(QPalette &palette) override;
    void polish(QApplication *app) override;
    using QProxyStyle::polish;
    int pixelMetric(PixelMetric metric, const QStyleOption *option = nullptr, const QWidget *widget = nullptr) const override;
    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget = nullptr) const override;
    void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget = nullptr) const override;
    const FerrixLook &look() const { return m_look; }

  private:
    FerrixLook m_look;
};

class FerrixStylePlugin : public QStylePlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QStyleFactoryInterface" FILE "ferrixstyle.json")
  public:
    QStyle *create(const QString &key) override;
};
