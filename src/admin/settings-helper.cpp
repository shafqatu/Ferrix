// ferrix-settings-helper: the few system-wide settings the Control Panel's
// everyday pages change, run through pkexec (polkit decides who may):
//
//   ferrix-settings-helper locale NAME       make a region's or language's formats (en_GB.UTF-8)
//   ferrix-settings-helper camera on|off     let apps use built-in and USB cameras (UVC), or not
//   ferrix-settings-helper recovery          start in recovery mode at the next start, once
//
// Language & Region asks for "locale" when you pick a region or a language
// this computer doesn't have yet; Privacy for "camera"; Updates & Recovery for
// "recovery" (after an administrator's password), then restarts.
#include "helperutil.h"

#include <cerrno>
#include <regex>
#include <set>

using namespace helper;

namespace {
constexpr const char *kCameraOff = "/etc/modprobe.d/ferrix-camera-off.conf";
constexpr const char *kRecoveryFlag = "/var/lib/ferrix/recovery-next";

bool supported(const std::string &name)
{
    // /usr/share/i18n/SUPPORTED: "en_GB.UTF-8 UTF-8" per line
    const std::string s = readFile("/usr/share/i18n/SUPPORTED", 1 << 20);
    size_t pos = 0;
    while (pos < s.size()) {
        size_t nl = s.find('\n', pos);
        if (nl == std::string::npos) nl = s.size();
        const std::string line = s.substr(pos, nl - pos);
        pos = nl + 1;
        if (line == name + " UTF-8") return true;
    }
    return false;
}

int locale(const std::string &name)
{
    static const std::regex shape("^[a-z]{2,3}(_[A-Z]{2})?(@[a-z]+)?\\.UTF-8$");
    if (!std::regex_match(name, shape) || !supported(name)) return refuse("Ferrix doesn’t know the formats “" + name + "”.", 2);
    // /etc/locale.gen lists what locale-gen makes; switch the line on, or add it
    std::string gen = readFile("/etc/locale.gen", 1 << 20);
    const std::string want = name + " UTF-8";
    bool found = false;
    std::string out;
    size_t pos = 0;
    while (pos < gen.size()) {
        size_t nl = gen.find('\n', pos);
        if (nl == std::string::npos) nl = gen.size();
        std::string line = gen.substr(pos, nl - pos);
        pos = nl + 1;
        std::string bare = line;
        while (!bare.empty() && (bare[0] == '#' || bare[0] == ' ')) bare.erase(0, 1);
        if (bare == want) { line = want; found = true; }
        out += line + "\n";
    }
    if (!found) out += want + "\n";
    if (out != gen && !writeFile("/etc/locale.gen", out)) return refuse("The list of formats couldn’t be written.", 4);
    // Only the new one is made; the others stay as they are
    const Result r = run({"/usr/sbin/locale-gen", "--keep-existing"});
    if (r.status != 0) return refuse("The formats couldn’t be made: " + trim(r.out), 4);
    return 0;
}

int camera(bool on)
{
    if (on) {
        if (unlink(kCameraOff) != 0 && errno != ENOENT) return refuse("The camera setting couldn’t be changed.", 4);
        run({"/usr/sbin/modprobe", "uvcvideo"});
        return 0;
    }
    if (!writeFile(kCameraOff, "# Control Panel › Privacy: the camera is off for every app.\n"
                               "# Built-in and USB cameras (UVC) stay unused until it's turned back on.\n"
                               "install uvcvideo /bin/false\n"))
        return refuse("The camera setting couldn’t be changed.", 4);
    // Off now too, unless an app has the camera open right now
    const Result r = run({"/usr/sbin/modprobe", "-r", "uvcvideo"});
    if (r.status != 0 && r.out.find("in use") != std::string::npos)
        return refuse("An app is using the camera now. It’s off for every app from the moment that app lets go of it, or after a restart.", 0);
    return 0;
}

int recovery()
{
    mkdir("/var/lib/ferrix", 0755);
    if (!writeFile(kRecoveryFlag, "Control Panel › Updates & Recovery: start in recovery mode once\n", 0600))
        return refuse("Recovery mode couldn’t be set up.", 4);
    return 0;
}
}   // namespace

int main(int argc, char **argv)
{
    std::vector<std::string> a(argv + 1, argv + argc);
    if (geteuid() != 0) return refuse("This helper runs only through pkexec.", 2);
    if (a.size() == 2 && a[0] == "locale") return locale(a[1]);
    if (a.size() == 2 && a[0] == "camera" && (a[1] == "on" || a[1] == "off")) return camera(a[1] == "on");
    if (a.size() == 1 && a[0] == "recovery") return recovery();
    return refuse("usage: ferrix-settings-helper locale NAME | camera on|off | recovery", 2);
}
