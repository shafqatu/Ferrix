#include "colours.h"

#include <QtMath>

namespace colours
{
QString hex(const QColor &c)
{
    return QStringLiteral("#%1%2%3")
        .arg(c.red(), 2, 16, QLatin1Char('0'))
        .arg(c.green(), 2, 16, QLatin1Char('0'))
        .arg(c.blue(), 2, 16, QLatin1Char('0'))
        .toUpper();
}

QString rgbText(const QColor &c)
{
    return QStringLiteral("%1, %2, %3").arg(c.red()).arg(c.green()).arg(c.blue());
}

QString hslText(const QColor &c)
{
    // The usual formula on 0..1 values (QColor's own HSL rounds to 0..255 first,
    // which can be a degree or a percent off what other tools show)
    const double r = c.red() / 255.0, g = c.green() / 255.0, b = c.blue() / 255.0;
    const double max = qMax(r, qMax(g, b)), min = qMin(r, qMin(g, b));
    const double l = (max + min) / 2;
    double h = 0, s = 0;
    if (max != min) {
        const double d = max - min;
        s = l > 0.5 ? d / (2 - max - min) : d / (max + min);
        if (max == r) h = (g - b) / d + (g < b ? 6 : 0);
        else if (max == g) h = (b - r) / d + 2;
        else h = (r - g) / d + 4;
        h *= 60;
    }
    int hd = qRound(h);
    if (hd >= 360) hd -= 360;
    return QStringLiteral("%1°, %2%, %3%").arg(hd).arg(qRound(s * 100)).arg(qRound(l * 100));
}

QVariantMap describe(const QColor &c)
{
    return {{QStringLiteral("hex"), hex(c)}, {QStringLiteral("rgb"), rgbText(c)}, {QStringLiteral("hsl"), hslText(c)},
            {QStringLiteral("r"), c.red() / 255.0}, {QStringLiteral("g"), c.green() / 255.0}, {QStringLiteral("b"), c.blue() / 255.0}};
}
}
