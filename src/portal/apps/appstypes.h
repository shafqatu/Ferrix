#pragma once
// The structured D-Bus values the apps backend's portals use, besides the
// ones dbustypes.h has: file filters a(sa(us)) and (sa(us)), and the
// settings' a{sa{sv}}. Call registerAppsTypes() once before using the bus.
#include <QDBusArgument>
#include <QList>
#include <QMap>
#include <QMetaType>
#include <QString>
#include <QVariantMap>

namespace portal
{
// One rule of a file filter: kind 0 a glob ("*.png"), 1 a MIME type ("image/png", "image/*")
struct FilterRule { uint kind = 0; QString pattern; };
struct FileFilter { QString name; QList<FilterRule> rules; };
using FileFilters = QList<FileFilter>;
using SettingsMap = QMap<QString, QVariantMap>;

void registerAppsTypes();

/** The filter as the picker's QML takes it: { name, rules: [{ mime, pattern }] }. */
QVariantMap filterToQml(const FileFilter &f);
}

Q_DECLARE_METATYPE(portal::FilterRule)
Q_DECLARE_METATYPE(portal::FileFilter)
Q_DECLARE_METATYPE(portal::FileFilters)

QDBusArgument &operator<<(QDBusArgument &arg, const portal::FilterRule &v);
const QDBusArgument &operator>>(const QDBusArgument &arg, portal::FilterRule &v);
QDBusArgument &operator<<(QDBusArgument &arg, const portal::FileFilter &v);
const QDBusArgument &operator>>(const QDBusArgument &arg, portal::FileFilter &v);
