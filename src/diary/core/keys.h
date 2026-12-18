#pragma once
// The names the diary gives apps in lockers (CONTRACT.md, "Names for an app"):
//   windows:<id>  flatpak:<app id>  box:<box>:<desktop id>  box:<box>
#include <QString>

namespace diary
{
enum class Kind { None, Windows, Flatpak, Box };

struct Key
{
    Kind kind = Kind::None;
    QString id;       // the Windows app's id, the store app's id, the box's app (its desktop id; "" for the box itself)
    QString box;      // boxes only
    bool valid() const { return kind != Kind::None; }
    QString text() const;
    /** The locker it lives in: several apps of one box share it. */
    QString locker() const { return kind == Kind::Box ? QStringLiteral("box:") + box : text(); }
    /** The same as a file name (one part, nothing a path could be made of). */
    QString fileName() const;
};

Key parseKey(const QString &text);
QString kindName(Kind k);   // windows | flatpak | box
}
