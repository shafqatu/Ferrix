#include "dbustypes.h"

#include <QDBusMetaType>

namespace portal
{
void registerPortalTypes()
{
    qDBusRegisterMetaType<IntPair>();
    qDBusRegisterMetaType<Colour>();
    qDBusRegisterMetaType<Stream>();
    qDBusRegisterMetaType<Streams>();
    qDBusRegisterMetaType<RestoreData>();
    qDBusRegisterMetaType<StringPair>();
    qDBusRegisterMetaType<StringPairs>();
    qDBusRegisterMetaType<Choice>();
    qDBusRegisterMetaType<Choices>();
}
}

QDBusArgument &operator<<(QDBusArgument &arg, const portal::IntPair &v)
{
    arg.beginStructure();
    arg << v.a << v.b;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, portal::IntPair &v)
{
    arg.beginStructure();
    arg >> v.a >> v.b;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const portal::Colour &v)
{
    arg.beginStructure();
    arg << v.r << v.g << v.b;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, portal::Colour &v)
{
    arg.beginStructure();
    arg >> v.r >> v.g >> v.b;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const portal::Stream &v)
{
    arg.beginStructure();
    arg << v.nodeId << v.properties;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, portal::Stream &v)
{
    arg.beginStructure();
    arg >> v.nodeId >> v.properties;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const portal::RestoreData &v)
{
    arg.beginStructure();
    arg << v.vendor << v.version << v.data;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, portal::RestoreData &v)
{
    arg.beginStructure();
    arg >> v.vendor >> v.version >> v.data;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const portal::StringPair &v)
{
    arg.beginStructure();
    arg << v.first << v.second;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, portal::StringPair &v)
{
    arg.beginStructure();
    arg >> v.first >> v.second;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const portal::Choice &v)
{
    arg.beginStructure();
    arg << v.id << v.label << v.options << v.initial;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, portal::Choice &v)
{
    arg.beginStructure();
    arg >> v.id >> v.label >> v.options >> v.initial;
    arg.endStructure();
    return arg;
}
