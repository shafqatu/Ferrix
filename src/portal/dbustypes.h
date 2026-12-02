#pragma once
// The structured D-Bus values the portal interfaces use, so QtDBus can send
// and read them: streams a(ua{sv}), points and sizes (ii), colours (ddd) and
// restore data (suv). Call registerPortalTypes() once before using the bus.
#include <QDBusArgument>
#include <QDBusVariant>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QVariantMap>

namespace portal
{
// Portal response codes (org.freedesktop.portal.Request::Response)
enum Response : uint { Success = 0, Cancelled = 1, Failed = 2 };

// ScreenCast source types and cursor modes, as the interface numbers them
enum SourceType : uint { Monitor = 1, Window = 2, Virtual = 4 };
enum CursorMode : uint { CursorHidden = 1, CursorEmbedded = 2, CursorMetadata = 4 };

struct IntPair { int a = 0, b = 0; };
struct Colour { double r = 0, g = 0, b = 0; };
struct Stream { uint nodeId = 0; QVariantMap properties; };
using Streams = QList<Stream>;
// What a share was, kept by the app and handed back next time (persist_mode)
struct RestoreData { QString vendor; uint version = 0; QDBusVariant data; };
// Access dialogs' extra questions: (id, label, [(option id, option label)], initial);
// no options means a yes/no box with "true" or "false". Answers come back as (id, value).
struct StringPair { QString first, second; };
using StringPairs = QList<StringPair>;
struct Choice { QString id, label; StringPairs options; QString initial; };
using Choices = QList<Choice>;

void registerPortalTypes();
}

Q_DECLARE_METATYPE(portal::IntPair)
Q_DECLARE_METATYPE(portal::Colour)
Q_DECLARE_METATYPE(portal::Stream)
Q_DECLARE_METATYPE(portal::Streams)
Q_DECLARE_METATYPE(portal::RestoreData)
Q_DECLARE_METATYPE(portal::StringPair)
Q_DECLARE_METATYPE(portal::StringPairs)
Q_DECLARE_METATYPE(portal::Choice)
Q_DECLARE_METATYPE(portal::Choices)

QDBusArgument &operator<<(QDBusArgument &arg, const portal::IntPair &v);
const QDBusArgument &operator>>(const QDBusArgument &arg, portal::IntPair &v);
QDBusArgument &operator<<(QDBusArgument &arg, const portal::Colour &v);
const QDBusArgument &operator>>(const QDBusArgument &arg, portal::Colour &v);
QDBusArgument &operator<<(QDBusArgument &arg, const portal::Stream &v);
const QDBusArgument &operator>>(const QDBusArgument &arg, portal::Stream &v);
QDBusArgument &operator<<(QDBusArgument &arg, const portal::RestoreData &v);
const QDBusArgument &operator>>(const QDBusArgument &arg, portal::RestoreData &v);
QDBusArgument &operator<<(QDBusArgument &arg, const portal::StringPair &v);
const QDBusArgument &operator>>(const QDBusArgument &arg, portal::StringPair &v);
QDBusArgument &operator<<(QDBusArgument &arg, const portal::Choice &v);
const QDBusArgument &operator>>(const QDBusArgument &arg, portal::Choice &v);
