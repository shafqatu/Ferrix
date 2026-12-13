#include "rules.h"

#include <QSet>

namespace versions
{
QByteArray name(Why why)
{
    switch (why) {
    case Why::None: return "";
    case Why::Off: return "off";
    case Why::Hidden: return "hidden";
    case Why::Cloud: return "cloud";
    case Why::Machine: return "machine";
    case Why::Elsewhere: return "elsewhere";
    case Why::Big: return "big";
    case Why::Kind: return "kind";
    case Why::Left: return "left";
    case Why::Outside: return "outside";
    case Why::Trash: return "trash";
    }
    return "";
}

bool folderKept(const QByteArray &name)
{
    if (name.isEmpty() || name.startsWith('.')) return false;
    static const QSet<QByteArray> madeAgain{"node_modules", "__pycache__", "lost+found"};
    return !madeAgain.contains(name);
}

Why topFolder(const QByteArray &name)
{
    if (name == "Clouds") return Why::Cloud;
    if (name == "Virtual machines") return Why::Machine;
    return Why::None;
}

bool fileKept(const QByteArray &name)
{
    if (name.isEmpty() || name.startsWith('.') || name.endsWith('~') || name.startsWith("~$") || (name.startsWith('#') && name.endsWith('#')))
        return false;
    const int dot = int(name.lastIndexOf('.'));
    if (dot < 0) return true;
    static const QSet<QByteArray> working{
        // half of a download, or a program's working copy
        "part", "partial", "crdownload", "download", "aria2", "tmp", "temp", "swp", "swo", "lock", "lck",
        // made again from something else
        "o", "obj", "a", "so", "pyc", "pyo", "class",
        // whole disks: a virtual machine's, or one to write to a stick
        "qcow2", "qcow", "vmdk", "vdi", "vhd", "vhdx", "iso", "img", "dmg"};
    return !working.contains(name.mid(dot + 1).toLower());
}

bool within(const QByteArray &path, const QByteArray &folder)
{
    if (folder.isEmpty() || !path.startsWith(folder)) return false;
    return path.size() == folder.size() || folder.endsWith('/') || path.at(folder.size()) == '/';
}
}
