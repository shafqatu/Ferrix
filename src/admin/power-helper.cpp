// ferrix-power-helper: the power settings that need root, for Control Panel
// › Power & Battery. Run through pkexec (polkit actions in
// org.ferrix.power.policy: the person at the computer needs no password), or
// as root at startup (ferrix-power.service):
//
//   ferrix-power-helper mode power-saver|balanced|performance
//   ferrix-power-helper charge-limit on|off
//   ferrix-power-helper buttons sleep|lock|nothing menu|sleep|shutdown
//   ferrix-power-helper apply
//
// Power modes set what Ferrix needs no extra service for: the processor's
// energy preference (intel_pstate and amd-pstate's EPP) and, where the
// computer has one, its platform profile. The charge limit stops a laptop's
// battery at 80% where the battery allows it. Both are kept in
// /var/lib/ferrix/power.conf and applied again at every start, because the
// firmware forgets them. The lid and the power button are logind's
// (/etc/systemd/logind.conf.d/60-ferrix-power.conf); "menu" leaves the power
// button to the desktop, which shows its power menu.
#include "helperutil.h"

#include <dirent.h>

#include <map>

using namespace helper;

namespace {
const char *kState = "/var/lib/ferrix/power.conf";
const char *kLogind = "/etc/systemd/logind.conf.d/60-ferrix-power.conf";

std::map<std::string, std::string> state()
{
    std::map<std::string, std::string> s;
    const std::string text = readFile(kState);
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        const std::string line = text.substr(pos, nl - pos);
        pos = nl + 1;
        const size_t eq = line.find('=');
        if (eq != std::string::npos) s[trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
    return s;
}

bool saveState(const std::map<std::string, std::string> &s)
{
    std::string out = "# Ferrix's power settings (Control Panel › Power & Battery), applied at every start\n";
    for (const auto &[k, v] : s) out += k + "=" + v + "\n";
    mkdir("/var/lib/ferrix", 0755);
    return writeFile(kState, out, 0644);
}

std::vector<std::string> entries(const std::string &dir, const std::string &prefix)
{
    std::vector<std::string> out;
    if (DIR *d = opendir(dir.c_str())) {
        while (const dirent *e = readdir(d))
            if (std::string(e->d_name).rfind(prefix, 0) == 0) out.push_back(dir + "/" + e->d_name);
        closedir(d);
    }
    return out;
}

bool has(const std::string &list, const std::string &word)
{
    const std::string padded = " " + list + " ";
    return padded.find(" " + word + " ") != std::string::npos;
}

// Returns how many places took it
int applyMode(const std::string &mode)
{
    int done = 0;
    // The processor: every CPU policy's energy preference
    for (const std::string &policy : entries("/sys/devices/system/cpu/cpufreq", "policy")) {
        const std::string avail = trim(readFile(policy + "/energy_performance_available_preferences"));
        if (avail.empty()) continue;
        std::string want = mode == "power-saver" ? "power" : mode == "performance" ? "performance" : "balance_performance";
        if (!has(avail, want)) want = has(avail, "default") ? "default" : "";
        if (!want.empty() && writeSys(policy + "/energy_performance_preference", want)) ++done;
    }
    // The computer's own profile (laptops' fan and power limits)
    const std::string choices = trim(readFile("/sys/firmware/acpi/platform_profile_choices"));
    if (!choices.empty()) {
        std::string want = mode == "performance" ? "performance" : mode == "balanced" ? "balanced" : (has(choices, "low-power") ? "low-power" : "quiet");
        if (has(choices, want) && writeSys("/sys/firmware/acpi/platform_profile", want)) ++done;
    }
    return done;
}

int applyLimit(bool on)
{
    int done = 0;
    for (const std::string &ps : entries("/sys/class/power_supply", "")) {
        if (trim(readFile(ps + "/type")) != "Battery" || trim(readFile(ps + "/scope")) == "Device") continue;
        const std::string end = ps + "/charge_control_end_threshold", start = ps + "/charge_control_start_threshold";
        if (access(end.c_str(), W_OK) != 0) continue;
        // The start must stay below the end: order the two writes to keep it so
        const bool hasStart = access(start.c_str(), W_OK) == 0;
        bool ok;
        if (on) { ok = writeSys(end, "80"); if (hasStart) writeSys(start, "75"); }
        else { if (hasStart) writeSys(start, "0"); ok = writeSys(end, "100"); }
        if (ok) ++done;
    }
    return done;
}

int buttons(const std::string &lid, const std::string &power)
{
    const std::string lidAction = lid == "lock" ? "lock" : lid == "nothing" ? "ignore" : "suspend";
    // "menu": logind's own answer when no desktop holds the key (the login
    // screen) is to shut down; a desktop session shows the power menu
    const std::string powerAction = power == "sleep" ? "suspend" : "poweroff";
    const std::string text =
        "# Written by Ferrix (Control Panel › Power & Battery)\n"
        "# ferrix-lid: " + lid + "\n"
        "# ferrix-power-button: " + power + "\n"
        "[Login]\n"
        "HandleLidSwitch=" + lidAction + "\n"
        "HandleLidSwitchExternalPower=" + lidAction + "\n"
        "HandleLidSwitchDocked=ignore\n"
        "HandlePowerKey=" + powerAction + "\n";
    mkdir("/etc/systemd/logind.conf.d", 0755);
    if (!writeFile(kLogind, text, 0644)) return refuse("The settings couldn’t be saved.", 4);
    run({"/usr/bin/systemctl", "reload", "systemd-logind.service"});
    return 0;
}
}   // namespace

int main(int argc, char **argv)
{
    const std::vector<std::string> a(argv + 1, argv + argc);
    if (a.size() == 2 && a[0] == "mode" && (a[1] == "power-saver" || a[1] == "balanced" || a[1] == "performance")) {
        if (applyMode(a[1]) == 0) return refuse("This computer doesn’t offer power modes.");
        auto s = state();
        s["mode"] = a[1];
        return saveState(s) ? 0 : 4;
    }
    if (a.size() == 2 && a[0] == "charge-limit" && (a[1] == "on" || a[1] == "off")) {
        if (applyLimit(a[1] == "on") == 0) return refuse("This battery doesn’t take a charge limit.");
        auto s = state();
        s["charge-limit"] = a[1];
        return saveState(s) ? 0 : 4;
    }
    if (a.size() == 3 && a[0] == "buttons" && (a[1] == "sleep" || a[1] == "lock" || a[1] == "nothing")
        && (a[2] == "menu" || a[2] == "sleep" || a[2] == "shutdown"))
        return buttons(a[1], a[2]);
    if (a.size() == 1 && a[0] == "apply") {
        if (getuid() != 0 || std::getenv("PKEXEC_UID")) return refuse("Only the system does that.", 2);
        const auto s = state();
        if (s.count("mode")) applyMode(s.at("mode"));
        if (s.count("charge-limit")) applyLimit(s.at("charge-limit") == "on");
        return 0;
    }
    return refuse("usage: ferrix-power-helper mode|charge-limit|buttons|apply …", 2);
}
