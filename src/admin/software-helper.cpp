// ferrix-software-helper: the one thing about apps that needs root, kept
// small enough to read in one sitting.
//
//   ferrix-software-helper plan PACKAGE            (anyone) what removing it would take away
//   ferrix-software-helper remove PACKAGE          (root, through pkexec) take it away
//   ferrix-software-helper install FILE [SHA256]   (root, through pkexec) install a .deb file
//
// "remove" and "install" run only through pkexec, which asks for an
// administrator's password first (polkit actions org.ferrix.software.remove
// and org.ferrix.software.install, see org.ferrix.software.policy). Both work from dpkg's own records: Ferrix is a
// sealed system without apt, so the helper works out itself what goes with a
// package:
//   - packages that need it (they would break without it), and
//   - packages only it needed (its libraries), found by following its
//     dependencies and keeping anything something else still needs.
// It refuses anything that came with Ferrix (the list the image build wrote to
// /usr/share/ferrix/base-packages), and anything essential, protected,
// required or important, so neither the desktop nor its libraries can be
// taken away by mistake. "plan" and "remove" use the same code, so the dialog
// shows exactly what will go.
//
// plan prints one line per package: NAME <tab> VERSION <tab> KiB <tab> ROLE,
// ROLE being app, needs-it or only-it. Exit codes: 0 fine, 2 wrong use,
// 3 refused (the reason is printed), 4 dpkg failed (its last words are printed).
//
// install opens FILE as the person who asked (PKEXEC_UID), so it can't read
// anything they couldn't, and copies it into a folder only root can reach
// before looking at it: what is checked is what is installed. With SHA256
// (what the installer showed the person) it installs only that exact file.
// It refuses anything that isn't a valid .deb, anything named in the base
// list, Essential or Protected packages, packages that conflict with, break
// or replace part of Ferrix, other architectures, and packages whose
// dependencies aren't installed (Ferrix has no apt to fetch them). Then
// dpkg --install, with progress lines on standard output as it goes:
//   step checking | step unpacking | step configuring | installed NAME VERSION
#include <fcntl.h>
#include <grp.h>
#include <pwd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <functional>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "debversion.h"

namespace
{
const char *kBaseList = "/usr/share/ferrix/base-packages";

struct Result
{
    int status = -1;
    std::string out;
};

// Runs a program (no shell) with a fixed, minimal environment, and returns
// its exit status and everything it printed.
Result run(const std::vector<std::string> &argv, bool mergeErrors = true)
{
    Result r;
    int fds[2];
    if (pipe(fds) != 0) return r;
    const pid_t pid = fork();
    if (pid < 0) return r;
    if (pid == 0) {
        dup2(fds[1], STDOUT_FILENO);
        if (mergeErrors) dup2(fds[1], STDERR_FILENO);
        close(fds[0]);
        close(fds[1]);
        std::vector<char *> args;
        for (const std::string &a : argv) args.push_back(const_cast<char *>(a.c_str()));
        args.push_back(nullptr);
        char *env[] = {const_cast<char *>("PATH=/usr/sbin:/usr/bin:/sbin:/bin"),
                       const_cast<char *>("DEBIAN_FRONTEND=noninteractive"),
                       const_cast<char *>("LC_ALL=C.UTF-8"), nullptr};
        execve(args[0], args.data(), env);
        _exit(127);
    }
    close(fds[1]);
    char buf[4096];
    ssize_t n;
    while ((n = read(fds[0], buf, sizeof buf)) > 0) r.out.append(buf, size_t(n));
    close(fds[0]);
    int status = 0;
    waitpid(pid, &status, 0);
    r.status = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    return r;
}

std::vector<std::string> split(const std::string &s, char sep)
{
    std::vector<std::string> out;
    std::string cur;
    std::istringstream in(s);
    while (std::getline(in, cur, sep)) out.push_back(cur);
    if (!s.empty() && s.back() == sep) out.emplace_back();
    return out;
}

std::string trim(const std::string &s)
{
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    const auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// "libfoo1:any (>= 2.0)" -> "libfoo1"
std::string bareName(const std::string &token)
{
    std::string n = trim(token);
    n = n.substr(0, n.find_first_of(" ("));
    const auto colon = n.find(':');
    if (colon != std::string::npos) n.resize(colon);
    return n;
}

std::string lastLines(const std::string &text, int count)
{
    std::vector<std::string> lines;
    std::istringstream in(text);
    std::string l;
    while (std::getline(in, l))
        if (!l.empty()) lines.push_back(l);
    std::string out;
    for (size_t i = lines.size() > size_t(count) ? lines.size() - size_t(count) : 0; i < lines.size(); ++i) out += lines[i] + "\n";
    return out;
}

// ---- what dpkg knows ---------------------------------------------------------------
struct Package
{
    std::string version, priority;
    long kib = 0;
    bool essential = false, protectedPkg = false;
    std::vector<std::vector<std::string>> needs;   // each clause: alternatives
    std::vector<std::string> deps;                 // every name it depends on
};

struct System
{
    std::map<std::string, Package> installed;
    std::map<std::string, std::set<std::string>> providers;   // name or virtual name -> installed packages
    std::map<std::string, std::vector<std::pair<std::string, std::string>>> versions;   // name -> (package, version it gives)
    std::set<std::string> base;

    bool load()
    {
        const Result r = run({"/usr/bin/dpkg-query", "-W", "-f",
                              "${db:Status-Abbrev}\t${Package}\t${Version}\t${Installed-Size}\t${Essential}\t${Priority}\t"
                              "${Protected}\t${Provides}\t${Depends}\t${Pre-Depends}\n"},
                             false);
        if (r.status != 0) return false;
        std::istringstream lines(r.out);
        std::string line;
        while (std::getline(lines, line)) {
            const std::vector<std::string> f = split(line, '\t');
            if (f.size() < 10 || f[0].substr(0, 2) != "ii") continue;
            Package &p = installed[f[1]];   // several architectures of one package merge
            p.version = f[2];
            p.kib += std::atol(f[3].c_str());
            p.essential = p.essential || f[4] == "yes";
            p.priority = f[5];
            p.protectedPkg = p.protectedPkg || f[6] == "yes";
            providers[f[1]].insert(f[1]);
            versions[f[1]].push_back({f[1], f[2]});
            for (const std::string &v : split(f[7], ','))
                if (!bareName(v).empty()) providers[bareName(v)].insert(f[1]);
            for (const auto &clause : ferrix::deb::parseRelations(f[7]))
                for (const auto &rel : clause) versions[rel.name].push_back({f[1], rel.version});
            for (const std::string &field : {f[8], f[9]})
                for (const std::string &clause : split(field, ',')) {
                    std::vector<std::string> alts;
                    for (const std::string &a : split(clause, '|'))
                        if (!bareName(a).empty()) alts.push_back(bareName(a));
                    if (alts.empty()) continue;
                    p.needs.push_back(alts);
                    p.deps.insert(p.deps.end(), alts.begin(), alts.end());
                }
        }
        std::ifstream in(kBaseList);
        while (std::getline(in, line))
            if (!bareName(line).empty()) base.insert(bareName(line));
        return true;
    }

    // Is this clause still met by something outside `gone`?
    bool metWithout(const std::vector<std::string> &clause, const std::set<std::string> &gone) const
    {
        for (const std::string &alt : clause) {
            const auto it = providers.find(alt);
            if (it == providers.end()) continue;
            for (const std::string &p : it->second)
                if (!gone.count(p)) return true;
        }
        return false;
    }

    // Does the clause name anything in `set`?
    bool touches(const std::vector<std::string> &clause, const std::set<std::string> &set) const
    {
        for (const std::string &alt : clause) {
            const auto it = providers.find(alt);
            if (it == providers.end()) continue;
            for (const std::string &p : it->second)
                if (set.count(p)) return true;
        }
        return false;
    }

    std::string whyNot(const std::string &name) const
    {
        const auto it = installed.find(name);
        if (base.count(name)) return name + " is part of Ferrix";
        if (it == installed.end()) return {};
        const Package &p = it->second;
        if (p.essential || p.protectedPkg || p.priority == "required" || p.priority == "important")
            return name + " is needed by the system";
        return {};
    }
};

struct Plan
{
    std::vector<std::pair<std::string, std::string>> packages;   // name, role (app, needs-it, only-it)
    std::string refusal;
};

Plan plan(const System &sys, const std::string &target)
{
    Plan out;
    if (!sys.installed.count(target)) { out.refusal = target + " isn't installed."; return out; }
    if (sys.base.empty()) { out.refusal = "Ferrix's list of its own packages is missing, so nothing is removed."; return out; }
    if (!sys.whyNot(target).empty()) { out.refusal = sys.whyNot(target) + "."; return out; }

    std::set<std::string> gone{target};
    std::map<std::string, std::string> role{{target, "app"}};
    // Packages that need what goes, until nothing more breaks
    for (bool changed = true; changed;) {
        changed = false;
        for (const auto &[name, p] : sys.installed) {
            if (gone.count(name)) continue;
            for (const auto &clause : p.needs) {
                if (sys.touches(clause, gone) && !sys.metWithout(clause, gone)) {
                    gone.insert(name);
                    role[name] = "needs-it";
                    changed = true;
                    break;
                }
            }
        }
    }
    // Then what only those needed: followed from their dependencies, kept
    // whenever anything staying still needs it
    for (bool changed = true; changed;) {
        changed = false;
        std::set<std::string> candidates;
        for (const std::string &g : gone)
            for (const std::string &d : sys.installed.at(g).deps) {
                const auto it = sys.providers.find(d);
                if (it == sys.providers.end()) continue;
                for (const std::string &c : it->second)
                    if (!gone.count(c)) candidates.insert(c);
            }
        for (const std::string &c : candidates) {
            if (sys.base.count(c) || !sys.whyNot(c).empty()) continue;   // those stay
            std::set<std::string> without = gone;
            without.insert(c);
            bool needed = false;
            for (const auto &[name, p] : sys.installed) {
                if (without.count(name)) continue;
                for (const auto &clause : p.needs)
                    if (sys.touches(clause, {c}) && !sys.metWithout(clause, without)) { needed = true; break; }
                if (needed) break;
            }
            if (!needed) {
                gone.insert(c);
                role[c] = "only-it";
                changed = true;
            }
        }
    }
    for (const std::string &g : gone) {
        const std::string why = sys.whyNot(g);
        if (!why.empty()) {
            out.refusal = "Removing " + target + " would also remove " + g + ", and " + why + ".";
            return out;
        }
    }
    out.packages.push_back({target, "app"});
    for (const std::string &g : gone)
        if (g != target) out.packages.push_back({g, role[g]});
    return out;
}

int refuse(const std::string &why)
{
    std::printf("%s\n", why.c_str());
    return 3;
}

// ---- install --------------------------------------------------------------------------
// Runs a program and hands each line it prints to `line` as it comes; returns its exit status.
int runStreaming(const std::vector<std::string> &argv, const std::function<void(const std::string &)> &line)
{
    int fds[2];
    if (pipe(fds) != 0) return -1;
    const pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        dup2(fds[1], STDOUT_FILENO);
        dup2(fds[1], STDERR_FILENO);
        close(fds[0]);
        close(fds[1]);
        const int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0) dup2(devnull, STDIN_FILENO);   // nothing can stop to ask
        std::vector<char *> args;
        for (const std::string &a : argv) args.push_back(const_cast<char *>(a.c_str()));
        args.push_back(nullptr);
        char *env[] = {const_cast<char *>("PATH=/usr/sbin:/usr/bin:/sbin:/bin"),
                       const_cast<char *>("DEBIAN_FRONTEND=noninteractive"),
                       const_cast<char *>("LC_ALL=C.UTF-8"), nullptr};
        execve(args[0], args.data(), env);
        _exit(127);
    }
    close(fds[1]);
    std::string pending;
    char buf[4096];
    ssize_t n;
    while ((n = read(fds[0], buf, sizeof buf)) > 0 || (n < 0 && errno == EINTR)) {
        if (n < 0) continue;
        pending.append(buf, size_t(n));
        size_t nl;
        while ((nl = pending.find('\n')) != std::string::npos) {
            line(pending.substr(0, nl));
            pending.erase(0, nl + 1);
        }
    }
    if (!pending.empty()) line(pending);
    close(fds[0]);
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

// Opens the file with the rights of the person who asked (pkexec says who),
// so the helper never reads anything for them that they couldn't read themselves
int openAsCaller(const std::string &path)
{
    uid_t uid = getuid();
    if (const char *who = std::getenv("PKEXEC_UID")) {
        char *end = nullptr;
        const long v = std::strtol(who, &end, 10);
        if (!end || *end || v < 0) return -1;
        uid = uid_t(v);
    }
    const passwd *pw = getpwuid(uid);
    if (!pw) return -1;
    gid_t saved[256];
    const int savedCount = getgroups(256, saved);
    if (savedCount < 0) return -1;
    gid_t groups[256];
    int count = 256;
    if (getgrouplist(pw->pw_name, pw->pw_gid, groups, &count) < 0) {
        groups[0] = pw->pw_gid;
        count = 1;
    }
    if (setgroups(size_t(count), groups) != 0 || setegid(pw->pw_gid) != 0 || seteuid(uid) != 0) {
        if (seteuid(0) != 0 || setegid(0) != 0 || setgroups(size_t(savedCount), saved) != 0) _exit(5);
        return -1;
    }
    const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOCTTY | O_NONBLOCK);
    // Root again (if this fails, stop: nothing should run half-switched)
    if (seteuid(0) != 0 || setegid(0) != 0 || setgroups(size_t(savedCount), saved) != 0) _exit(5);
    return fd;
}

std::map<std::string, std::string> controlFields(const std::string &text)
{
    std::map<std::string, std::string> fields;
    std::string last;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        if (line[0] == ' ' || line[0] == '\t') {
            if (!last.empty()) fields[last] += " " + trim(line);
            continue;
        }
        const auto colon = line.find(':');
        if (colon == std::string::npos) continue;
        last = line.substr(0, colon);
        fields[last] = trim(line.substr(colon + 1));
    }
    return fields;
}

int install(const std::string &file, const std::string &expectedSha)
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    if (file.empty() || file[0] != '/') return refuse("That isn't a software package.");
    static const std::regex sha("^[0-9a-f]{64}$");
    if (!expectedSha.empty() && !std::regex_match(expectedSha, sha)) return refuse("That isn't a package checksum.");
    std::printf("step checking\n");

    // A private copy first: nobody can change it after it's checked
    const int in = openAsCaller(file);
    if (in < 0) return refuse("The package can't be read.");
    struct stat st {};
    if (fstat(in, &st) != 0 || !S_ISREG(st.st_mode)) {
        close(in);
        return refuse("That isn't a software package.");
    }
    if (st.st_size > 8LL * 1024 * 1024 * 1024) {
        close(in);
        return refuse("The package is too big.");
    }
    fcntl(in, F_SETFL, fcntl(in, F_GETFL) & ~O_NONBLOCK);
    char dirTemplate[] = "/var/tmp/ferrix-install.XXXXXX";
    if (!mkdtemp(dirTemplate)) {
        close(in);
        return refuse("There's no room to check the package.");
    }
    const std::string dir = dirTemplate, copy = dir + "/package.deb";
    struct Cleanup
    {
        std::string dir, copy;
        ~Cleanup()
        {
            unlink(copy.c_str());
            rmdir(dir.c_str());
        }
    } cleanup{dir, copy};
    const int out = open(copy.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (out < 0) {
        close(in);
        return refuse("There's no room to check the package.");
    }
    bool copied = true;
    char buf[1 << 16];
    for (;;) {
        const ssize_t n = read(in, buf, sizeof buf);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) { copied = false; break; }
        if (n == 0) break;
        for (ssize_t done = 0; done < n;) {
            const ssize_t w = write(out, buf + done, size_t(n - done));
            if (w < 0 && errno == EINTR) continue;
            if (w <= 0) { copied = false; break; }
            done += w;
        }
        if (!copied) break;
    }
    close(in);
    if (close(out) != 0) copied = false;
    if (!copied) return refuse("The package couldn't be copied (is the disk full?).");

    if (!expectedSha.empty()) {
        const Result sum = run({"/usr/bin/sha256sum", copy}, false);
        if (sum.status != 0 || sum.out.substr(0, 64) != expectedSha)
            return refuse("The package changed after you looked at it, so nothing was installed.");
    }
    if (run({"/usr/bin/dpkg-deb", "--info", copy}).status != 0) return refuse("That isn't a software package Ferrix can install.");
    const Result fieldsRun = run({"/usr/bin/dpkg-deb", "-f", copy, "Package", "Version", "Architecture", "Essential", "Protected",
                                  "Depends", "Pre-Depends", "Conflicts", "Breaks", "Replaces"},
                                 false);
    if (fieldsRun.status != 0) return refuse("That isn't a software package Ferrix can install.");
    std::map<std::string, std::string> f = controlFields(fieldsRun.out);
    const std::string package = f["Package"], version = f["Version"], arch = f["Architecture"];
    static const std::regex name("^[a-z0-9][a-z0-9+.-]{1,99}$");
    if (!std::regex_match(package, name) || version.empty()) return refuse("That isn't a software package Ferrix can install.");

    System sys;
    if (!sys.load()) return refuse("dpkg's records can't be read.");
    if (sys.base.empty()) return refuse("Ferrix's list of its own packages is missing, so nothing is installed.");
    if (sys.base.count(package)) return refuse(package + " is part of Ferrix, so a package can't replace it.");
    if (f["Essential"] == "yes" || f["Protected"] == "yes") return refuse(package + " would change Ferrix itself, so it isn't installed.");
    for (const char *field : {"Conflicts", "Breaks", "Replaces"})
        for (const auto &clause : ferrix::deb::parseRelations(f[field]))
            for (const auto &rel : clause)
                if (sys.base.count(rel.name) && sys.installed.count(rel.name))
                    return refuse(package + " would replace " + rel.name + ", which is part of Ferrix, so it isn't installed.");

    const std::string host = trim(run({"/usr/bin/dpkg", "--print-architecture"}, false).out);
    bool archOk = arch == "all" || arch == host;
    for (const std::string &foreign : split(run({"/usr/bin/dpkg", "--print-foreign-architectures"}, false).out, '\n'))
        archOk = archOk || (!trim(foreign).empty() && trim(foreign) == arch);
    if (!archOk) return refuse(package + " is made for " + arch + " computers; this one is " + host + ".");

    std::vector<std::string> missing;
    for (const char *field : {"Pre-Depends", "Depends"})
        for (const auto &clause : ferrix::deb::parseRelations(f[field])) {
            bool met = false;
            for (const auto &rel : clause) {
                const auto it = sys.versions.find(rel.name);
                if (it == sys.versions.end()) continue;
                for (const auto &[pkg, given] : it->second)
                    if (rel.op.empty() || (!given.empty() && ferrix::deb::satisfies(given, rel.op, rel.version))) met = true;
            }
            if (met) continue;
            std::string alts;
            for (const auto &rel : clause) alts += (alts.empty() ? "" : " or ") + rel.text();
            missing.push_back(alts);
        }
    if (!missing.empty()) {
        std::string list;
        for (const std::string &m : missing) list += (list.empty() ? "" : ", ") + m;
        return refuse(package + " needs other software that isn't installed: " + list + ".");
    }

    const char *who = std::getenv("PKEXEC_UID");
    std::fprintf(stderr, "ferrix-software-helper: installing %s %s for uid %s\n", package.c_str(), version.c_str(), who ? who : "?");
    std::printf("step unpacking\n");
    std::vector<std::string> said;
    bool configuring = false;
    const int status = runStreaming({"/usr/bin/dpkg", "--status-fd", "1", "--force-confdef", "--force-confold", "--install", copy},
                                    [&](const std::string &line) {
                                        if (line.rfind("status: ", 0) == 0 || line.rfind("processing: ", 0) == 0) {
                                            const bool configure = line.find(": half-configured") != std::string::npos
                                                                || line.rfind("processing: configure", 0) == 0;
                                            if (configure && !configuring) {
                                                configuring = true;
                                                std::printf("step configuring\n");
                                            }
                                            return;
                                        }
                                        if (!trim(line).empty()) said.push_back(line);
                                    });
    if (status != 0) {
        for (size_t i = said.size() > 4 ? said.size() - 4 : 0; i < said.size(); ++i) std::printf("%s\n", said[i].c_str());
        return 4;
    }
    std::printf("installed %s %s\n", package.c_str(), version.c_str());
    return 0;
}
}   // namespace

int main(int argc, char **argv)
{
    if (argc >= 3 && argc <= 4 && std::strcmp(argv[1], "install") == 0) {
        if (geteuid() != 0) {
            std::fprintf(stderr, "ferrix-software-helper: run it through pkexec\n");
            return 2;
        }
        return install(argv[2], argc == 4 ? argv[3] : "");
    }
    if (argc != 3 || (std::strcmp(argv[1], "remove") != 0 && std::strcmp(argv[1], "plan") != 0)) {
        std::fprintf(stderr, "usage: ferrix-software-helper plan|remove PACKAGE\n"
                             "       ferrix-software-helper install FILE [SHA256]\n");
        return 2;
    }
    const bool remove = std::strcmp(argv[1], "remove") == 0;
    if (remove && geteuid() != 0) {
        std::fprintf(stderr, "ferrix-software-helper: run it through pkexec\n");
        return 2;
    }
    const std::string package = argv[2];
    static const std::regex name("^[a-z0-9][a-z0-9+.-]{1,99}$");
    if (!std::regex_match(package, name)) return refuse("That isn't a package name.");

    System sys;
    if (!sys.load()) return refuse("dpkg's records can't be read.");
    const Plan p = plan(sys, package);
    if (!p.refusal.empty()) return refuse(p.refusal);

    if (!remove) {
        for (const auto &[n, role] : p.packages) {
            const Package &pkg = sys.installed.at(n);
            std::printf("%s\t%s\t%ld\t%s\n", n.c_str(), pkg.version.c_str(), pkg.kib, role.c_str());
        }
        return 0;
    }

    const char *who = std::getenv("PKEXEC_UID");
    std::fprintf(stderr, "ferrix-software-helper: removing %s (%zu packages) for uid %s\n", package.c_str(), p.packages.size(),
                 who ? who : "?");
    std::vector<std::string> args{"/usr/bin/dpkg", "--remove"};
    for (const auto &entry : p.packages) args.push_back(entry.first);
    const Result done = run(args);
    if (done.status != 0) {
        std::printf("%s", lastLines(done.out, 4).c_str());
        return 4;
    }
    for (const auto &[n, role] : p.packages) std::printf("removed %s\n", n.c_str());
    return 0;
}
