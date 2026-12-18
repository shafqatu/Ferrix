#pragma once
// Finding and installing software in a Linux box with its own package
// manager: the scripts Lockers (boxes.cpp) and the box command (boxcmd.cpp)
// run in it, as its root.
#include <QString>

namespace lockers
{
// One thing is installed in a box at a time: Lockers adds X11 while you press
// Install, or you use apt in the box's terminal. begin waits until the others
// have finished, up to 10 minutes, then keeps the box's turn until the script
// ends. apt's own locks aren't enough: toolbox images delete the downloaded
// packages after every apt-get update (/etc/apt/apt.conf.d/docker-clean), also
// those another apt-get is still downloading. Programs run through pm don't
// inherit the turn, so a service one leaves running doesn't keep it.
inline QString takeTurns()
{
    return QStringLiteral(
        "others() {\n"
        "  for p in /proc/[0-9]*/comm; do\n"
        "    case $(cat \"$p\" 2>/dev/null) in apt|apt-get|aptitude|dpkg|pacman|zypper|apk|dnf|dnf5) return 0 ;; esac\n"
        "  done; return 1\n"
        "}\n"
        "turn() { if command -v flock >/dev/null; then flock -n 9; fi; }\n"
        "begin() {\n"
        "  exec 9>/run/ferrix-install.lock; bn=0\n"
        "  until turn && ! others; do\n"
        "    [ \"$bn\" != 0 ] || echo 'Something else is being installed in this box. Waiting for it to finish...'\n"
        "    bn=$((bn+1)); [ \"$bn\" -lt 300 ] || break; sleep 2\n"
        "  done\n"
        "}\n"
        "pm() { \"$@\" 9>&-; }\n");
}

inline QString pmScript(const QString &pm, const QString &what, const QString &arg)
{
    if (what == "find") {
        if (pm == "apt-get") return takeTurns() +
            // Its package lists, unless another apt-get (Lockers adding X11) is about to bring them
            "have() { ls /var/lib/apt/lists 2>/dev/null | grep -q _Packages; }\n"
            "n=0; while ! have && others && [ $n -lt 120 ]; do n=$((n+1)); sleep 1; done\n"
            "have || apt-get update -q >/dev/null 2>&1\n"
            "apt-cache search --names-only -- " + arg + " | head -n 30";
        if (pm == "dnf") return "dnf -q search " + arg + " 2>/dev/null | head -n 30";
        if (pm == "pacman") return "pacman -Ss -- " + arg + " | head -n 60";
        if (pm == "zypper") return "zypper -q search -- " + arg + " | head -n 34";
        if (pm == "apk") return "apk search -d -- " + arg + " | head -n 30";
        return {};
    }
    if (pm == "apt-get") return takeTurns() + "begin; export DEBIAN_FRONTEND=noninteractive; pm apt-get update -q && pm apt-get install -y -- " + arg;
    // Fedora's emacs takes the text-only Emacs (emacs-nw) in a toolbox image
    // ("Suggests: emacs-nw if fedora-release-toolbx", the only such rule in
    // Fedora 45), so its icon did nothing from the dock ("standard input is not
    // a tty"). A box's apps have windows: the Wayland one, asked for together so
    // the text-only one never comes.
    if (pm == "dnf" && arg == "emacs")
        return takeTurns() + "begin; if rpm -q fedora-release-toolbx >/dev/null 2>&1; then pm dnf install -y emacs emacs-pgtk; else pm dnf install -y emacs; fi";
    if (pm == "dnf") return takeTurns() + "begin; pm dnf install -y " + arg;
    if (pm == "pacman") return takeTurns() + "begin; pm pacman -Sy --noconfirm --needed -- " + arg;
    if (pm == "zypper") return takeTurns() + "begin; pm zypper -n install -- " + arg;
    if (pm == "apk") return takeTurns() + "begin; pm apk add -- " + arg;
    return {};
}
}
