#include "trust.hpp"

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace ferrix_trust
{
namespace
{
// Variables that make a program load code it wasn't built with. A trusted
// program started with one of these could be made to do anything.
const char *const loader_variables[] = {
    "LD_PRELOAD=", "LD_LIBRARY_PATH=", "LD_AUDIT=",
    "QT_PLUGIN_PATH=", "QT_QPA_PLATFORM_PLUGIN_PATH=", "QML_IMPORT_PATH=", "QML2_IMPORT_PATH=",
    "LIBGL_DRIVERS_PATH=", "GBM_BACKENDS_PATH=", "__EGL_VENDOR_LIBRARY_DIRS=",
    "__EGL_VENDOR_LIBRARY_FILENAMES=", "SPA_PLUGIN_DIR=", "PIPEWIRE_MODULE_DIR=",
};

bool same_file(const struct stat& a, const struct stat& b)
{
    return a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}

std::string proc(pid_t pid)
{
    return "/proc/" + std::to_string(pid);
}
}

std::string read_file(const std::string& path, size_t limit)
{
    std::ifstream in(path, std::ios::binary);
    std::string data;
    char buf[4096];
    while (in && data.size() < limit)
    {
        in.read(buf, sizeof(buf));
        data.append(buf, in.gcount());
    }

    return data;
}

bool runs(pid_t pid, const char *path)
{
    struct stat want, have;
    if ((pid <= 0) || (stat(path, &want) != 0) || (stat((proc(pid) + "/exe").c_str(), &have) != 0))
    {
        return false;
    }

    return same_file(want, have);
}

std::string exe_of(pid_t pid)
{
    char exe[4096];
    const ssize_t n = (pid > 0) ? readlink((proc(pid) + "/exe").c_str(), exe, sizeof(exe) - 1) : -1;
    return n > 0 ? std::string(exe, n) : std::string();
}

namespace
{
// "pid (name) state ppid ...": the name can hold spaces and brackets
std::string stat_line(pid_t pid)
{
    return pid > 0 ? read_file(proc(pid) + "/stat", 4096) : std::string();
}
}

pid_t parent_of(pid_t pid)
{
    const std::string stat = stat_line(pid);
    const size_t close = stat.rfind(')');
    if (close == std::string::npos)
    {
        return 0;
    }

    std::istringstream fields(stat.substr(close + 1));
    std::string state;
    long ppid = 0;
    fields >> state >> ppid;
    return static_cast<pid_t>(ppid);
}

std::string comm_of(pid_t pid)
{
    const std::string stat = stat_line(pid);
    const size_t open = stat.find('('), close = stat.rfind(')');
    if ((open == std::string::npos) || (close == std::string::npos) || (close < open))
    {
        return "";
    }

    return stat.substr(open + 1, close - open - 1);
}

bool traced(pid_t pid)
{
    std::istringstream status(read_file(proc(pid) + "/status"));
    for (std::string line; std::getline(status, line);)
    {
        if (line.rfind("TracerPid:", 0) == 0)
        {
            return strtol(line.c_str() + 10, nullptr, 10) != 0;
        }
    }

    // Gone, or no status to read: as good as traced
    return true;
}

std::string distrust(pid_t pid, const std::string& exe)
{
    const std::string dir = proc(pid);

    // Another mount namespace could put other libraries at the same paths.
    struct stat ours, theirs;
    if ((stat("/proc/self/ns/mnt", &ours) != 0) || (stat((dir + "/ns/mnt").c_str(), &theirs) != 0) ||
        !same_file(ours, theirs))
    {
        return "runs in another mount namespace";
    }

    if (traced(pid))
    {
        return "is being traced";
    }

    const std::string env = read_file(dir + "/environ");
    for (size_t start = 0; start < env.size();)
    {
        size_t end = env.find('\0', start);
        if (end == std::string::npos)
        {
            end = env.size();
        }

        for (auto var : loader_variables)
        {
            if (env.compare(start, strlen(var), var) == 0)
            {
                return std::string("was started with ") + std::string(var, strlen(var) - 1);
            }
        }

        start = end + 1;
    }

    // Code mapped from outside /usr (a preloaded or dlopened library from a
    // home folder, a memfd) means someone else's code is in there. The one
    // exception is the QML engine's own compiled JavaScript, which Qt keeps
    // in a memfd it names itself (the shell has it once it has run a while);
    // getting other code in would take the loader variables above or
    // attaching to the program, which the kernel refuses (ptrace_scope 1).
    std::istringstream maps(read_file(dir + "/maps", 8 << 20));
    for (std::string line; std::getline(maps, line);)
    {
        std::istringstream fields(line);
        std::string range, perms, offset, dev, inode, path;
        fields >> range >> perms >> offset >> dev >> inode;
        std::getline(fields >> std::ws, path);
        if ((perms.size() < 3) || (perms[2] != 'x') || path.empty() || (path[0] != '/'))
        {
            continue;
        }

        if ((path == "/memfd:JITCode:QtQml (deleted)") || (path == "/memfd:JITCode:QtQml"))
        {
            continue;
        }

        if ((path.rfind("/usr/", 0) != 0) && (path != exe))
        {
            return "has code loaded from " + path;
        }
    }

    // Nothing to read at all (gone, or not dumpable): nothing was checked
    if (env.empty() && maps.str().empty())
    {
        return "can't be looked at";
    }

    return "";
}
}
