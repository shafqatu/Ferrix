// ferrix-welcome-helper: what Welcome (src/welcome, the first start) needs
// root for. Run only through pkexec, only for the ferrix-welcome user greetd
// runs Welcome as (polkit action org.ferrix.welcome.setup, which nobody gets
// but that user, by the rule 50-ferrix-welcome.rules), and only while nobody
// has an account here yet: once the first account exists (a user number from
// 1000 to 59999), it refuses everything.
//
//   ferrix-welcome-helper disk-status          ferrix-disk-helper status (one line of JSON)
//   ferrix-welcome-helper set-pin              ferrix-disk-helper set-pin (the PIN on standard input)
//   ferrix-welcome-helper set-password         ferrix-disk-helper set-password (the start-up password
//                                              on standard input: a disk without the security chip)
//   ferrix-welcome-helper make-recovery-key    ferrix-disk-helper make-recovery-key (prints the key)
//   ferrix-welcome-helper finish               the choices on standard input, one "key=value" a line,
//                                              the password last:
//       user=alex                  the account name
//       fullname=Alex Lee
//       language=en_GB             the language apps speak
//       formats=en_GB              dates, numbers and money
//       keyboard=gb                an XKB layout, and its variant (may be empty)
//       variant=
//       timezone=Europe/London
//       level=standard             or strict
//       theme=Frosted              dark=yes|no, accent=#2563EB (or empty: the theme's own)
//       camera=on                  on|off (the system's camera switch); mic=on|off (the person's)
//       firmware=daily             daily|manual|never: whether Ferrix looks for firmware updates
//                                  (fwupd's list from the LVFS; ferrix-firmware-helper set-check)
//       ai=off                     on|off: the AI assistant (Welcome's step 8), and aimodel=qwen3-8b,
//                                  the listed model to download after setup
//       picture=/run/user/…/ferrix-welcome/picture.png   (a round PNG Welcome drew; may be empty)
//       password=…                 everything after "=" up to the end of the line
//
// "finish" makes the account (ferrix-users-helper add NAME FULLNAME admin:
// the first account is an administrator), lets it read the whole system log
// (systemd-journal, as Console expects of the first person), gives it the
// picture, and writes the person's own settings as them, in a new home only
// (look, languages, formats and privacy in ~/.config/ferrix/shell.json, the
// keyboard in session.json). Then the computer's side: the language made and
// set (ferrix-settings-helper locale and system-locale), the keyboard for
// the login screen and the start-up screen (ferrix-settings-helper keyboard:
// /etc/default/keyboard, and the credential on the start-up partition
// that tells the initrd), the time zone (timedatectl)
// and the security level (the security service), then the AI assistant
// turned on and its model's download started (the AI service, which root
// may ask without a password, at Strict too). What doesn't take there is
// printed as "note: …" lines and doesn't stop the person from starting.
//
// Exit codes: 0 fine, 2 wrong use, 3 refused (the reason is printed),
// 4 a system tool failed.
#include "helperutil.h"

#include <algorithm>
#include <cerrno>
#include <map>
#include <regex>
#include <set>

using namespace helper;

namespace {
const char *kWelcomeUser = "ferrix-welcome";
const char *kDiskHelper = "/usr/libexec/ferrix/ferrix-disk-helper";
const char *kUsersHelper = "/usr/libexec/ferrix/ferrix-users-helper";
const char *kSettingsHelper = "/usr/libexec/ferrix/ferrix-settings-helper";
const char *kPictures = "/var/lib/ferrix/users";

// Anyone with an account here: a user number from 1000 to 59999 (the same
// test ferrix-greetd-start makes before it runs Welcome)
bool anyPerson()
{
    bool found = false;
    setpwent();
    while (const passwd *pw = getpwent())
        if (pw->pw_uid >= 1000 && pw->pw_uid < 60000) { found = true; break; }
    endpwent();
    return found;
}

bool callerAllowed()
{
    const uid_t uid = caller();
    if (uid == 0) return true;   // root can do all of this anyway
    const passwd *pw = getpwuid(uid);
    return pw && std::string(pw->pw_name) == kWelcomeUser;
}

std::string lastWords(const std::string &out)
{
    std::string s = trim(out);
    const size_t nl = s.rfind('\n');
    return nl == std::string::npos ? s : s.substr(nl + 1);
}

std::string readInput(size_t limit)
{
    std::string in;
    char buf[4096];
    ssize_t n;
    while ((n = read(STDIN_FILENO, buf, sizeof buf)) > 0 && in.size() < limit) in.append(buf, size_t(n));
    return in;
}

// ferrix-disk-helper's answer, passed on as it is
int disk(const std::string &command, const std::string &input = {})
{
    const Result r = run({kDiskHelper, command}, input);
    if (r.status == 127) return refuse("The disk helper isn’t installed.", 4);
    if (r.status == 0) std::fputs(r.out.c_str(), stdout);
    else std::fprintf(stderr, "%s\n", lastWords(r.out).c_str());
    return r.status;
}

bool match(const std::string &v, const char *re) { return std::regex_match(v, std::regex(re)); }

// Writes FILE (under the person's home) as that person, so a link in their
// home can't make root write somewhere else; only when it isn't there yet
bool writeAsPerson(uid_t uid, gid_t gid, const std::string &name, const std::string &dir, const std::string &file,
                   const std::string &data)
{
    const pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        if (initgroups(name.c_str(), gid) != 0 || setgid(gid) != 0 || setuid(uid) != 0) _exit(1);
        // mkdir -p, one folder at a time
        for (size_t p = dir.find('/', 1); ; p = dir.find('/', p + 1)) {
            const std::string part = p == std::string::npos ? dir : dir.substr(0, p);
            if (mkdir(part.c_str(), 0700) != 0 && errno != EEXIST) _exit(1);
            if (p == std::string::npos) break;
        }
        const std::string path = dir + "/" + file;
        struct stat st{};
        if (lstat(path.c_str(), &st) == 0) _exit(0);   // theirs from before (a kept home): left as it is
        _exit(writeFile(path, data, 0600) ? 0 : 1);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

int finish()
{
    // ---- what was chosen ----
    const std::string in = readInput(64 * 1024);
    std::map<std::string, std::string> v;
    std::string password;
    size_t pos = 0;
    while (pos < in.size()) {
        size_t nl = in.find('\n', pos);
        if (nl == std::string::npos) nl = in.size();
        const std::string line = in.substr(pos, nl - pos);
        pos = nl + 1;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        if (key == "password") { password = line.substr(eq + 1); break; }
        v[key] = line.substr(eq + 1);
    }
    const std::string user = v["user"], fullName = v["fullname"];
    const std::string language = v["language"], formats = v["formats"];
    const std::string keyboard = v["keyboard"], variant = v["variant"], zone = v["timezone"];
    const std::string level = v["level"], theme = v["theme"], accent = v["accent"];
    const bool dark = v["dark"] == "yes", camera = v["camera"] != "off", mic = v["mic"] != "off";
    const bool ai = v["ai"] == "on";
    const std::string firmware = v["firmware"].empty() ? "daily" : v["firmware"];
    if (firmware != "daily" && firmware != "manual" && firmware != "never") return refuse("That firmware choice isn’t known.", 2);
    const std::string aiModel = v["aimodel"];
    static const std::set<std::string> themes{"Frosted", "Glass", "Gel", "Unix Classic", "Gray Classic", "Mono"};
    if (!match(user, "^[a-z][a-z0-9_-]{0,30}$")) return refuse("That account name can’t be used.", 2);
    if (password.empty()) return refuse("A password is needed.", 2);
    if (!language.empty() && !match(language, "^[a-z]{2,3}_[A-Z]{2}$")) return refuse("That language isn’t known.", 2);
    if (!formats.empty() && !match(formats, "^[a-z]{2,3}_[A-Z]{2}$")) return refuse("Those formats aren’t known.", 2);
    if (!keyboard.empty() && !match(keyboard, "^[a-z]{2,8}$")) return refuse("That keyboard isn’t known.", 2);
    if (!variant.empty() && !match(variant, "^[A-Za-z0-9_-]{1,32}$")) return refuse("That keyboard isn’t known.", 2);
    // A zone tzdata knows: a file in /usr/share/zoneinfo, or a link to one
    // there (UTC is a link to Etc/UTC)
    auto zoneKnown = [](const std::string &z) {
        char *real = realpath(("/usr/share/zoneinfo/" + z).c_str(), nullptr);
        if (!real) return false;
        const std::string r = real;
        std::free(real);
        struct stat zs{};
        return r.rfind("/usr/share/zoneinfo/", 0) == 0 && stat(r.c_str(), &zs) == 0 && S_ISREG(zs.st_mode);
    };
    if (!zone.empty() && (!match(zone, "^[A-Za-z0-9_+-]+(/[A-Za-z0-9_+-]+){0,2}$") || !zoneKnown(zone)))
        return refuse("That time zone isn’t known.", 2);
    if (level != "standard" && level != "strict") return refuse("The level is standard or strict.", 2);
    if (!themes.count(theme)) return refuse("That look isn’t known.", 2);
    if (!accent.empty() && !match(accent, "^#[0-9A-Fa-f]{6}$")) return refuse("That accent isn’t a colour.", 2);
    // A model's id from Ferrix's list (the AI service checks it's listed)
    if (ai && !aiModel.empty() && !match(aiModel, "^[a-z0-9][a-z0-9.-]{0,63}$")) return refuse("That model isn’t known.", 2);

    std::vector<std::string> notes;
    auto note = [&notes](const std::string &what, const Result &r) {
        notes.push_back(what + (r.out.empty() ? std::string() : ": " + lastWords(r.out)));
    };

    // ---- the account: an administrator, as the first one always is ----
    Result r = run({kUsersHelper, "add", user, fullName, "admin"}, password + "\n");
    std::fill(password.begin(), password.end(), '\0');
    if (r.status == 127) return refuse("The accounts helper isn’t installed.", 4);
    if (r.status != 0) return refuse(lastWords(r.out), r.status == 3 || r.status == 2 ? 3 : 4);
    const passwd *pw = getpwnam(user.c_str());
    if (!pw) return refuse("The account wasn’t made.", 4);
    // Copied at once: later getpw*/getgr* calls reuse the same buffer
    const uid_t uid = pw->pw_uid;
    const gid_t gid = pw->pw_gid;
    const std::string home = pw->pw_dir;
    if (getgrnam("systemd-journal")) {
        r = run({"/usr/bin/gpasswd", "--add", user, "systemd-journal"});
        if (r.status != 0) note("The system log stays closed to " + user, r);
    }

    // ---- the picture Welcome drew (read with the rights of whoever asked) ----
    if (const std::string pic = v["picture"]; !pic.empty()) {
        const int fd = openAsCaller(pic);
        std::string data;
        if (fd >= 0) {
            char buf[65536];
            ssize_t n;
            while ((n = read(fd, buf, sizeof buf)) > 0 && data.size() <= (2u << 20)) data.append(buf, size_t(n));
            close(fd);
        }
        static const std::string png("\x89PNG\r\n\x1a\n", 8);
        mkdir("/var/lib/ferrix", 0755);
        mkdir(kPictures, 0755);
        if (data.size() > (2u << 20) || data.compare(0, 8, png) != 0
            || !writeFile(std::string(kPictures) + "/" + user + ".png", data, 0644))
            notes.push_back("The picture wasn’t kept");
    }

    // ---- the person's own settings, written as them ----
    const std::string config = home + "/.config/ferrix";
    std::string prefs;
    if (!language.empty()) prefs += "\"region.languages\": \"" + language + "\", ";
    if (!formats.empty()) prefs += "\"region.formats\": \"" + formats + ".UTF-8\", ";
    // A person who is new here: the professor offers his tour once (src/shell/GuideHost.qml);
    // the shell offers it only where no settings exist yet, and these are written first
    prefs += "\"tour\": \"offer\", ";
    prefs += std::string("\"privacy.mic\": ") + (mic ? "true" : "false");
    // The camera is one switch for everyone (Control Panel › Privacy uses the same helper)
    if (!camera && helper::run({kSettingsHelper, "camera", "off"}).status != 0) notes.push_back("The camera wasn’t turned off; turn it off in Control Panel › Privacy");
    // Firmware updates: one setting for the computer (Control Panel › Updates & Recovery changes it)
    if (access("/usr/libexec/ferrix/ferrix-firmware-helper", X_OK) == 0
        && helper::run({"/usr/libexec/ferrix/ferrix-firmware-helper", "set-check", firmware}).status != 0)
        notes.push_back("Firmware updates weren’t set; choose in Control Panel › Updates & Recovery");
    const std::string shell = "{\n    \"theme\": \"" + theme + "\",\n    \"dark\": " + (dark ? "true" : "false") + ",\n"
                            + (accent.empty() ? std::string() : "    \"accent\": \"" + accent + "\",\n")
                            + "    \"prefs\": { " + prefs + " }\n}\n";
    if (!writeAsPerson(uid, gid, user, config, "shell.json", shell)) notes.push_back("Your look wasn’t saved; choose it again in Control Panel");
    if (!keyboard.empty() && (keyboard != "us" || !variant.empty())) {
        std::string opts = "\"input/xkb_layout\": \"" + keyboard + "\"";
        if (!variant.empty()) opts += ", \"input/xkb_variant\": \"" + variant + "\"";
        if (!writeAsPerson(uid, gid, user, config, "session.json", "{\n    \"options\": { " + opts + " }\n}\n"))
            notes.push_back("Your keyboard wasn’t saved; choose it again in Control Panel");
    }

    // ---- the computer: language, keyboard at the login screen, time zone ----
    std::vector<std::string> made;
    for (const std::string &code : {language, formats}) {
        if (code.empty() || std::find(made.begin(), made.end(), code) != made.end()) continue;
        r = run({kSettingsHelper, "locale", code + ".UTF-8"});
        if (r.status == 0) made.push_back(code);
        else note("The formats " + code + " weren’t made", r);
    }
    // (Not through localectl: Debian's systemd lets nobody, not even root,
    // change the language or keyboard through localed)
    if (!language.empty() && std::find(made.begin(), made.end(), language) != made.end()) {
        const bool formatsMade = !formats.empty() && std::find(made.begin(), made.end(), formats) != made.end();
        r = formatsMade ? run({kSettingsHelper, "system-locale", language, formats}) : run({kSettingsHelper, "system-locale", language});
        if (r.status != 0) note("The computer’s language wasn’t set", r);
    }
    // The login screen's keyboard, and the start-up screen's (unlocking the
    // disk: its PIN or start-up password is typed there before Ferrix starts)
    if (!keyboard.empty()) {
        r = variant.empty() ? run({kSettingsHelper, "keyboard", keyboard}) : run({kSettingsHelper, "keyboard", keyboard, variant});
        if (r.status != 0) note("The keyboard at start-up and on the login screen wasn’t set", r);
    }
    if (!zone.empty()) {
        r = run({"/usr/bin/timedatectl", "set-timezone", zone});
        if (r.status != 0) note("The time zone wasn’t set", r);
    }

    // ---- the security level (root may set it without asking) ----
    r = run({"/usr/bin/busctl", "call", "--timeout=20", "org.ferrix.Security", "/org/ferrix/Security", "org.ferrix.Security1",
             "SetLevel", "s", level});
    if (r.status != 0) note("The security level stays Standard for now", r);

    // ---- the AI assistant: on, and its model's download started (it waits
    // for a network that isn't metered, and goes on after a restart) ----
    if (ai) {
        r = run({"/usr/bin/busctl", "call", "--timeout=20", "org.ferrix.AI", "/org/ferrix/AI", "org.ferrix.AI1", "SetOn", "b", "true"});
        if (r.status != 0) note("The AI assistant stays off for now; turn it on in Control Panel › AI Assistant", r);
        else if (!aiModel.empty()) {
            r = run({"/usr/bin/busctl", "call", "--timeout=20", "org.ferrix.AI", "/org/ferrix/AI", "org.ferrix.AI1", "Download", "s", aiModel});
            if (r.status != 0) note("The AI model didn’t start downloading; choose it in Control Panel › AI Assistant", r);
        }
    }

    for (const std::string &n : notes) std::printf("note: %s\n", n.c_str());
    return 0;
}
}   // namespace

int main(int argc, char **argv)
{
    const std::vector<std::string> a(argv + 1, argv + argc);
    if (geteuid() != 0) return refuse("This helper runs only through pkexec.", 2);
    if (!callerAllowed()) return refuse("Only Welcome, at the first start, does this.", 3);
    if (anyPerson()) return refuse("This computer is set up already: someone has an account.", 3);
    if (a.size() == 1 && a[0] == "disk-status") return disk("status");
    if (a.size() == 1 && a[0] == "make-recovery-key") return disk("make-recovery-key");
    // Only the new PIN or password: nothing is set yet that it would replace
    if (a.size() == 1 && a[0] == "set-pin") return disk("set-pin", readInput(64));
    if (a.size() == 1 && a[0] == "set-password") return disk("set-password", readInput(1024));
    if (a.size() == 1 && a[0] == "finish") return finish();
    return refuse("usage: ferrix-welcome-helper disk-status | set-pin | set-password | make-recovery-key | finish", 2);
}
