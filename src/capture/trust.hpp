#pragma once

// Is this process the program it says it is, and can it be trusted right now?
// The checks the compositor's gate (gate.cpp) makes before it lets a program
// near the screen, in plain C++ so that Ferrix's other gatekeepers make the
// very same ones: Screenshot's D-Bus service checks that a "take it now"
// request really comes from the shell (src/screenshot/callers.cpp).
//
// These read /proc/<pid> as the same user. A program that is not dumpable
// (Ferrix's capture programs, see program.cpp) hides its exe, maps, environ
// and namespaces from everyone but root, so it can't be checked this way;
// the gate recognises those by the group the kernel recorded when they
// connected instead.

#include <string>
#include <sys/types.h>

namespace ferrix_trust
{
/** Up to @limit bytes of a file (a /proc file: its size says nothing). "" if unreadable. */
std::string read_file(const std::string& path, size_t limit = 1 << 20);

/**
 * The process runs exactly this file: the same inode as @path seen from here.
 * A copy, or a file bind-mounted over the path in another namespace, has
 * another inode even when /proc/<pid>/exe shows the same name.
 *
 * System add-ons that join the running system (systemd-sysext merges /usr
 * again, Live=yes) put /usr's files behind another device: the image's own
 * erofs, then an overlay whose files get an anonymous device of their own
 * (major 0), a new one at each merge. A program started before a merge (the
 * shell) runs the same file as /usr's path now, seen through the /usr of
 * then. For a path under /usr/ that still counts as the same file (regular
 * file, same inode, size and time) when the process's file is on:
 *   - a real block device (major != 0) mounted at /usr now, as
 *     /proc/self/mountinfo lists it, covered ones included (the image under
 *     sysext's overlay). Only root makes or mounts those.
 *   - an anonymous device this process pins: each time it sees /usr's file
 *     on an anonymous device it hasn't seen (remember_system_file() at
 *     start, and every runs() for a /usr path), it opens that file O_PATH
 *     and keeps the descriptor for good. A pinned superblock can't be freed,
 *     so its device number can't be handed to another mount. An anonymous
 *     number this process merely saw once could be: an ordinary user's FUSE
 *     mount (fusermount3 is setuid; cloud drives use FUSE) can get a freed
 *     number and report any inode, size and time it likes.
 * The cost: the old merges' add-on images stay held until this process
 * exits, as they are anyway by the shell and every program started from them.
 *
 * Both fail closed: a process's file on a real block device that isn't at
 * /usr now (an add-on image's own erofs: only anonymous devices are pinned)
 * doesn't count, and a checker can't vouch for merges from before it started
 * (it never pinned them): the program is refused, never let in.
 */
bool runs(pid_t pid, const char *path);

/** Pins the device /usr's file @path is on now (see runs()); call at start,
    before any add-on joins, so programs started then are recognised after.
    Pins each layer of /usr's merge too (pin_system_layers()). */
void remember_system_file(const char *path);

/**
 * Pins /usr's merge as it is now: the overlay's own device (its directories,
 * and the device /proc/<pid>/maps shows for every file mapped from it) and
 * each layer's (stat and /proc/<pid>/exe show a file's layer device: one file
 * of each, /usr/lib/os-release and the add-ons' extension-release files,
 * stands for its layer). Code a process mapped from /usr shows in its maps
 * with a path outside /usr once the merge is replaced (a detached mount's
 * paths start at its own root: "/lib/aarch64-linux-gnu/…"); system_code()
 * accepts it by the pinned device. Nothing is pinned while /usr is the
 * image's own erofs (a real block device). Call it early in a program that
 * checks its own maps (a capture program), and before each check.
 */
void pin_system_layers();

/**
 * Code mapped from @path (a /proc/<pid>/maps line's path and its "major:minor"
 * device field, in hex) is the system's: under /usr/, the program file
 * @exe itself, or from a former merge of /usr whose layer this process pinned.
 */
bool system_code(const std::string& path, const std::string& device, const std::string& exe);

/** The program file a process runs, "" when it can't be read (other user, not dumpable). */
std::string exe_of(pid_t pid);

/** Its parent, 0 if gone. */
pid_t parent_of(pid_t pid);

/** Its name as the kernel keeps it (/proc/<pid>/stat, readable even when not dumpable). */
std::string comm_of(pid_t pid);

/** Something is ptrace-attached to it (TracerPid, readable even when not dumpable). */
bool traced(pid_t pid);

/**
 * Why a program that runs a trusted file can't be trusted right now, or ""
 * if it can: it runs in another mount namespace, is being traced, was
 * started with variables that make it load code it wasn't built with, or
 * has executable code mapped from outside /usr. Snapshots: they stop the
 * easy ways of getting code into a trusted program, not a determined
 * attacker running as the same user, which only sandboxing other apps would.
 */
std::string distrust(pid_t pid, const std::string& exe);
}
