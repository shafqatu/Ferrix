// Starting a capture program (capture.h, "Starting a capture program").
#include "capture.h"
#include "trust.hpp"

#include <QFileInfo>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace FerrixCapture {

namespace {

int g_ipcSocket = -1;

// Variables that make a program load code it wasn't built with, or read
// compiled code from a place any app can write. The gate refuses a program
// started with the first group (src/capture/trust.cpp); an installed capture
// program can't be looked at, so it clears them itself.
const char *const kCodeVariables[] = {
    "LD_PRELOAD", "LD_LIBRARY_PATH", "LD_AUDIT",
    "QT_PLUGIN_PATH", "QT_QPA_PLATFORM_PLUGIN_PATH", "QML_IMPORT_PATH", "QML2_IMPORT_PATH",
    "QT_QUICK_CONTROLS_STYLE_PATH", "QML_FORCE_DISK_CACHE",
    "LIBGL_DRIVERS_PATH", "GBM_BACKENDS_PATH", "__EGL_VENDOR_LIBRARY_DIRS", "__EGL_VENDOR_LIBRARY_FILENAMES",
    "MESA_LOADER_DRIVER_OVERRIDE", "LIBVA_DRIVERS_PATH", "VDPAU_DRIVER_PATH",
    "SPA_PLUGIN_DIR", "PIPEWIRE_MODULE_DIR",
    "GIO_EXTRA_MODULES", "GIO_MODULE_DIR", "GTK_PATH", "GTK_MODULES",
    "GST_PLUGIN_PATH", "GST_PLUGIN_PATH_1_0", "GST_PLUGIN_SYSTEM_PATH", "GST_PLUGIN_SYSTEM_PATH_1_0",
};

std::string env(const char *name)
{
    const char *v = getenv(name);
    return v ? std::string(v) : std::string();
}

bool ownedDirectory(const std::string &path)
{
    struct stat st;
    return lstat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode) && st.st_uid == getuid() && (st.st_mode & 077) == 0;
}

// The newest socket in @dir whose name starts with @prefix and ends with
// @suffix (and isn't a lock file), "" if none
std::string newestSocket(const std::string &dir, const std::string &prefix, const std::string &suffix)
{
    DIR *d = opendir(dir.c_str());
    if (!d) return {};
    std::string best;
    time_t bestTime = 0;
    while (dirent *e = readdir(d)) {
        const std::string name = e->d_name;
        if (name.rfind(prefix, 0) != 0 || name.size() < suffix.size()
            || name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0
            || name.find(".lock") != std::string::npos)
            continue;
        struct stat st;
        if (lstat((dir + "/" + name).c_str(), &st) != 0 || !S_ISSOCK(st.st_mode) || st.st_uid != getuid()) continue;
        if (best.empty() || st.st_mtime > bestTime) {
            best = name;
            bestTime = st.st_mtime;
        }
    }
    closedir(d);
    return best;
}

int connectTo(const std::string &path)
{
    sockaddr_un addr{};
    if (path.empty() || path.size() >= sizeof(addr.sun_path)) return -1;
    const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    addr.sun_family = AF_UNIX;
    memcpy(addr.sun_path, path.c_str(), path.size() + 1);
    if (connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

// Where the compositor is: WAYLAND_DISPLAY, or (started by D-Bus before the
// session told the service manager) the newest wayland-* socket
std::string waylandPath(const std::string &runtime)
{
    const std::string platform = env("QT_QPA_PLATFORM");
    if (!platform.empty() && platform.rfind("wayland", 0) != 0) return {};
    std::string display = env("WAYLAND_DISPLAY");
    if (display.empty() && !runtime.empty()) {
        display = newestSocket(runtime, "wayland-", "");
        if (!display.empty()) setenv("WAYLAND_DISPLAY", display.c_str(), 1);
    }
    if (display.empty()) return {};
    return display[0] == '/' ? display : runtime + "/" + display;
}

// Wayfire's IPC socket: WAYFIRE_SOCKET, or where Ferrix's compositor puts it
// (src/capture/ipc-server.hpp), or the newest one
std::string ipcPath(const std::string &runtime)
{
    std::string path = env("WAYFIRE_SOCKET");
    if (path.empty() && !runtime.empty()) {
        const std::string display = env("WAYLAND_DISPLAY");
        struct stat st;
        const std::string ours = runtime + "/wayfire-" + display + ".socket";
        if (!display.empty() && display.find('/') == std::string::npos && lstat(ours.c_str(), &st) == 0
            && S_ISSOCK(st.st_mode) && st.st_uid == getuid()) {
            path = ours;
        } else {
            const std::string newest = newestSocket(runtime, "wayfire-", ".socket");
            if (!newest.empty()) path = runtime + "/" + newest;
        }
        if (!path.empty()) setenv("WAYFIRE_SOCKET", path.c_str(), 1);
    }
    return path;
}

} // namespace

void startProgram()
{
    for (const char *name : kCodeVariables) unsetenv(name);
    // Caches of compiled code in the home folder, which any app can write:
    // llvmpipe keeps machine code in Mesa's, and .qmlc files are compiled QML.
    // The QML compiled into the program itself is still used.
    setenv("MESA_SHADER_CACHE_DISABLE", "true", 1);
    setenv("QML_DISK_CACHE", "aot", 1);

    const gid_t real = getgid(), effective = getegid();
    std::string runtime = env("XDG_RUNTIME_DIR");
    if (real == effective) {
        // A build tree, or started where setgid doesn't count (no new
        // privileges): the compositor won't let this program capture.
        // Still find the display the way the installed program does.
        waylandPath(runtime);
        ipcPath(runtime);
        return;
    }

    // The session's own runtime folder, session bus and programs, whatever
    // the program that started this one said
    const std::string ours = "/run/user/" + std::to_string(getuid());
    if (ownedDirectory(ours)) {
        runtime = ours;
        setenv("XDG_RUNTIME_DIR", ours.c_str(), 1);
        struct stat st;
        if (lstat((ours + "/bus").c_str(), &st) == 0 && S_ISSOCK(st.st_mode))
            setenv("DBUS_SESSION_BUS_ADDRESS", ("unix:path=" + ours + "/bus").c_str(), 1);
    }
    setenv("PATH", "/usr/local/bin:/usr/bin:/bin", 1);

    // Connected while the group is held: the kernel records it on both
    const int wayland = connectTo(waylandPath(runtime));
    if (wayland >= 0) setenv("WAYLAND_SOCKET", std::to_string(wayland).c_str(), 1);
    g_ipcSocket = connectTo(ipcPath(runtime));

    // Then never again. A program that can't let go must not go on.
    if (setresgid(real, real, real) != 0 || getegid() != real) {
        std::fprintf(stderr, "ferrix-capture: couldn't give up the capture group\n");
        _exit(1);
    }
    // Not dumpable already (changed credentials at exec and here); this also
    // holds if fs.suid_dumpable says otherwise
    prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
}

int takeIpcSocket()
{
    const int fd = g_ipcSocket;
    g_ipcSocket = -1;
    return fd;
}

bool isCaptureProgram(int pid, const QString &path)
{
    if (pid <= 0 || path.isEmpty()) return false;
    const std::string want = path.toStdString();
    const std::string exe = ferrix_trust::exe_of(pid);
    if (!exe.empty()) return ferrix_trust::runs(pid, want.c_str()) && ferrix_trust::distrust(pid, exe).empty();
    // Not dumpable: its files in /proc belong to root while the folder is still the person's
    struct stat dir, file;
    const std::string proc = "/proc/" + std::to_string(pid);
    if (stat(proc.c_str(), &dir) != 0 || dir.st_uid != getuid() || stat((proc + "/environ").c_str(), &file) != 0
        || file.st_uid != 0)
        return false;
    // The kernel keeps 15 characters of the program's name
    return ferrix_trust::comm_of(pid) == QFileInfo(path).fileName().left(15).toStdString();
}

QString foreignCode()
{
    // /usr's layers as merged now, pinned: libraries this program mapped from
    // /usr show with a path outside it once a system add-on joins and the
    // merge is replaced, and are recognised by the pinned device (trust.hpp)
    ferrix_trust::pin_system_layers();
    char self[4096];
    const ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
    const std::string exe = n > 0 ? std::string(self, size_t(n)) : std::string();
    std::istringstream maps(ferrix_trust::read_file("/proc/self/maps", 8 << 20));
    for (std::string line; std::getline(maps, line);) {
        std::istringstream fields(line);
        std::string range, perms, offset, dev, inode, file;
        fields >> range >> perms >> offset >> dev >> inode;
        std::getline(fields >> std::ws, file);
        if (perms.size() < 3 || perms[2] != 'x' || file.empty() || file[0] != '/') continue;
        // The QML engine's compiled JavaScript (see trust.cpp)
        if (file == "/memfd:JITCode:QtQml (deleted)" || file == "/memfd:JITCode:QtQml") continue;
        if (!ferrix_trust::system_code(file, dev, exe)) return QString::fromStdString(file);
    }
    return {};
}

} // namespace FerrixCapture
