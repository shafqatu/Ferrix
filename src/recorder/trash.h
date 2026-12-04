#pragma once
// The freedesktop.org Trash (~/.local/share/Trash, as Files shows it):
// the file goes into Trash/files and a NAME.trashinfo into Trash/info with
// where it came from and when, so Files can put it back.
//
// An edit trashes the old version under the recording's own path (it was
// set aside under a hidden name while the new one was swapped in), so
// "Put back" returns it to where the recording is.
#include <QString>

namespace Rec::Trash
{
// ~/.local/share/Trash (XDG_DATA_HOME's)
QString folder();
// Moves `file` to the Trash, recorded as having been at `originalPath`
// (`file` itself when empty). Returns the path inside Trash/files, or "".
QString move(const QString &file, const QString &originalPath = {}, QString *error = nullptr);
}
