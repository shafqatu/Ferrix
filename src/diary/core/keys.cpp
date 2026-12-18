#include "keys.h"

#include <QRegularExpression>

namespace diary
{
QString Key::text() const
{
    switch (kind) {
    case Kind::Windows: return QStringLiteral("windows:") + id;
    case Kind::Flatpak: return QStringLiteral("flatpak:") + id;
    case Kind::Box: return QStringLiteral("box:") + box + (id.isEmpty() ? QString() : u':' + id);
    case Kind::None: break;
    }
    return {};
}

QString Key::fileName() const
{
    // (a locker's own characters are all plain ones; ':' alone isn't nice in a file name)
    return locker().replace(u':', u'_');
}

Key parseKey(const QString &text)
{
    static const QRegularExpression plain(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._:@+-]*$"));
    if (text.size() > 300 || !plain.match(text).hasMatch() || text.contains(QLatin1String(".."))) return {};
    Key k;
    const QString kind = text.section(u':', 0, 0), rest = text.section(u':', 1);
    if (rest.isEmpty() || rest.startsWith(u'.') || rest.startsWith(u':')) return {};
    if (kind == QLatin1String("windows")) {
        // As src/windows makes them (a-z 0-9 -)
        static const QRegularExpression id(QStringLiteral("^[a-z0-9][a-z0-9-]{0,63}$"));
        if (!id.match(rest).hasMatch()) return {};
        k.kind = Kind::Windows;
        k.id = rest;
    } else if (kind == QLatin1String("flatpak")) {
        static const QRegularExpression id(QStringLiteral("^[A-Za-z0-9_-]+(\\.[A-Za-z0-9_-]+)+$"));
        if (!id.match(rest).hasMatch()) return {};
        k.kind = Kind::Flatpak;
        k.id = rest;
    } else if (kind == QLatin1String("box")) {
        k.box = rest.section(u':', 0, 0);
        k.id = rest.section(u':', 1);
        if (k.box.isEmpty() || rest.endsWith(u':')) return {};
        k.kind = Kind::Box;
    }
    return k;
}

QString kindName(Kind k)
{
    return k == Kind::Windows ? QStringLiteral("windows") : k == Kind::Flatpak ? QStringLiteral("flatpak") : k == Kind::Box ? QStringLiteral("box") : QString();
}
}
