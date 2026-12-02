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
 */
bool runs(pid_t pid, const char *path);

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
