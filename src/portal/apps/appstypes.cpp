#include "appstypes.h"

#include <QDBusMetaType>

namespace portal
{
void registerAppsTypes()
{
    qDBusRegisterMetaType<FilterRule>();
    qDBusRegisterMetaType<FileFilter>();
    qDBusRegisterMetaType<FileFilters>();
    qDBusRegisterMetaType<SettingsMap>();
}

QVariantMap filterToQml(const FileFilter &f)
{
    QVariantList rules;
    for (const FilterRule &r : f.rules)
        rules << QVariantMap{{QStringLiteral("mime"), r.kind == 1}, {QStringLiteral("pattern"), r.pattern}};
    return {{QStringLiteral("name"), f.name}, {QStringLiteral("rules"), rules}};
}
}

QDBusArgument &operator<<(QDBusArgument &arg, const portal::FilterRule &v)
{
    arg.beginStructure();
    arg << v.kind << v.pattern;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, portal::FilterRule &v)
{
    arg.beginStructure();
    arg >> v.kind >> v.pattern;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const portal::FileFilter &v)
{
    arg.beginStructure();
    arg << v.name << v.rules;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, portal::FileFilter &v)
{
    arg.beginStructure();
    arg >> v.name >> v.rules;
    arg.endStructure();
    return arg;
}
