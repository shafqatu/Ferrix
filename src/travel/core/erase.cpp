// SPDX-License-Identifier: GPL-3.0-or-later
#include "erase.h"

#include <algorithm>
#include <memory>
#include <random>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fiemap.h>
#include <linux/fs.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace travel
{
namespace
{
constexpr qint64 kChunk = 1 << 20;

struct Aligned
{
    char *data = nullptr;
    Aligned() { if (::posix_memalign(reinterpret_cast<void **>(&data), 4096, size_t(kChunk)) != 0) data = nullptr; }
    ~Aligned() { ::free(data); }
    Aligned(const Aligned &) = delete;
    Aligned &operator=(const Aligned &) = delete;
};

/** Where the file's bytes lie on the disk: [(physical, length)…]; empty when the file system won't say. */
QList<QPair<quint64, quint64>> extents(int fd)
{
    QList<QPair<quint64, quint64>> out;
    QByteArray room(qsizetype(sizeof(struct fiemap) + 256 * sizeof(struct fiemap_extent)), '\0');
    quint64 start = 0;
    for (int round = 0; round < 100000; ++round) {
        room.fill('\0');
        auto *map = reinterpret_cast<struct fiemap *>(room.data());
        map->fm_start = start;
        map->fm_length = ~0ULL - start;
        map->fm_flags = FIEMAP_FLAG_SYNC;
        map->fm_extent_count = 256;
        if (::ioctl(fd, FS_IOC_FIEMAP, map) != 0) return {};
        if (map->fm_mapped_extents == 0) return out;
        bool last = false;
        for (quint32 i = 0; i < map->fm_mapped_extents; ++i) {
            const struct fiemap_extent &e = map->fm_extents[i];
            if (!(e.fe_flags & FIEMAP_EXTENT_UNWRITTEN)) {
                if (!out.isEmpty() && out.last().first + out.last().second == e.fe_physical) out.last().second += e.fe_length;
                else out.append({e.fe_physical, e.fe_length});
            }
            start = e.fe_logical + e.fe_length;
            last = last || (e.fe_flags & FIEMAP_EXTENT_LAST);
        }
        if (last) return out;
    }
    return out;
}

// Fast bytes nothing can be read out of: the old ones are gone either way, but a disk that
// squeezes zeros together would write nothing at all
void fill(char *buffer, std::mt19937_64 &random)
{
    auto *words = reinterpret_cast<quint64 *>(buffer);
    for (qint64 i = 0; i < kChunk / 8; ++i) words[i] = random();
}
}

bool inUse(int fd, bool reading)
{
    if (::fcntl(fd, F_SETLEASE, reading ? F_WRLCK : F_RDLCK) == 0) {
        ::fcntl(fd, F_SETLEASE, F_UNLCK);
        return false;
    }
    return errno == EAGAIN || errno == EBUSY;
}

bool eraseFile(int folder, const QByteArray &name, EraseStats *stats, bool linkedElsewhere, const std::function<void(qint64)> &progress)
{
    auto problem = [&](int error) { stats->problems.append({name, error}); return false; };
    struct stat st;
    if (::fstatat(folder, name.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0) return errno == ENOENT || problem(errno);
    if (S_ISREG(st.st_mode) && linkedElsewhere) ++stats->sharedElsewhere;
    if (S_ISREG(st.st_mode) && st.st_size > 0 && !linkedElsewhere) {
        int fd = ::openat(folder, name.constData(), O_RDWR | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
        if (fd < 0 && errno == EACCES && ::fchmodat(folder, name.constData(), 0600, 0) == 0)
            fd = ::openat(folder, name.constData(), O_RDWR | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
        if (fd < 0) return problem(errno);
        const auto before = extents(fd);
        std::random_device seed;
        std::mt19937_64 random((quint64(seed()) << 32) ^ seed());
        const Aligned buffer, back;
        if (!buffer.data || !back.data) { ::close(fd); return problem(ENOMEM); }
        fill(buffer.data, random);
        int error = 0;
        // Only where there's data: a hole has nothing to write over (and no room to write in)
        for (off_t at = 0; at < st.st_size && !error;) {
            off_t from = ::lseek(fd, at, SEEK_DATA);
            if (from < 0) { if (errno == ENXIO) break; from = at; }
            off_t to = ::lseek(fd, from, SEEK_HOLE);
            if (to < 0) to = st.st_size;
            for (off_t o = from; o < to && !error;) {
                // The byte at o is always the buffer's at o: what's read back can be checked anywhere
                const qint64 in = o % kChunk;
                const ssize_t n = ::pwrite(fd, buffer.data + in, size_t(std::min<qint64>(kChunk - in, to - o)), o);
                if (n < 0) { if (errno != EINTR) error = errno; continue; }
                o += n;
                if (progress) progress(n);
            }
            at = to;
        }
        if (!error && ::fdatasync(fd) != 0) error = errno;
        if (!error) {
            if (extents(fd) != before) ++stats->moved;
            // Read back from the disk itself, not from memory: the ends and the middle
            ::posix_fadvise(fd, 0, 0, POSIX_FADV_DONTNEED);
            const int raw = ::openat(folder, name.constData(), O_RDONLY | O_DIRECT | O_NOFOLLOW | O_CLOEXEC);
            const int from = raw >= 0 ? raw : fd;
            for (const off_t o : {off_t(0), off_t(st.st_size / 2 / kChunk * kChunk), off_t((st.st_size - 1) / kChunk * kChunk)}) {
                if (::lseek(fd, o, SEEK_DATA) != o) continue;      // a hole
                const off_t hole = ::lseek(fd, o, SEEK_HOLE);
                const ssize_t n = ::pread(from, back.data, size_t(kChunk), o);
                if (n < 0) { if (errno != EINVAL) error = errno; continue; }
                if (::memcmp(back.data, buffer.data, size_t(std::min<off_t>(n, hole < 0 ? n : hole - o))) != 0) error = EIO;
            }
            if (raw >= 0) ::close(raw);
        }
        ::close(fd);
        if (error) return problem(error);
        stats->bytes += st.st_size;
    }
    if (::unlinkat(folder, name.constData(), 0) != 0 && errno != ENOENT) return problem(errno);
    if (S_ISREG(st.st_mode)) ++stats->files;
    return true;
}

namespace
{
using Links = QHash<quint64, quint32>;

void countLinks(const Manifest &m, Links *links)
{
    for (const Entry &e : m.entries)
        if (e.type == 'f' && e.nlink > 1) ++(*links)[e.ino];
}

bool eraseIn(int parent, const QByteArray &name, Links &links, EraseStats *stats, const std::function<void(qint64)> &progress, const std::function<bool()> &stop)
{
    if (stop && stop()) return false;
    struct stat st;
    if (::fstatat(parent, name.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0) return errno == ENOENT;
    if (!S_ISDIR(st.st_mode)) {
        // More names than there still are in here: another is outside, and its file must stay as it is
        const quint32 inHere = links.value(st.st_ino, 1);
        const bool elsewhere = S_ISREG(st.st_mode) && st.st_nlink > inHere;
        if (!eraseFile(parent, name, stats, elsewhere, progress)) return false;
        if (inHere > 1) links[st.st_ino] = inHere - 1;
        return true;
    }
    int fd = ::openat(parent, name.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if ((fd < 0 || (st.st_mode & 0300) != 0300) && ::fchmodat(parent, name.constData(), 0700, 0) == 0) {
        if (fd >= 0) ::close(fd);
        fd = ::openat(parent, name.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    }
    if (fd < 0) { stats->problems.append({name, errno}); return false; }
    DIR *d = ::fdopendir(fd);
    if (!d) { stats->problems.append({name, errno}); ::close(fd); return false; }
    QList<QByteArray> names;
    while (const dirent *de = ::readdir(d))
        if (::strcmp(de->d_name, ".") && ::strcmp(de->d_name, "..")) names << QByteArray(de->d_name);
    bool ok = true;
    for (const QByteArray &n : std::as_const(names)) ok = eraseIn(fd, n, links, stats, progress, stop) && ok;
    ::closedir(d);
    if (!ok) return false;
    if (::unlinkat(parent, name.constData(), AT_REMOVEDIR) != 0 && errno != ENOENT) { stats->problems.append({name, errno}); return false; }
    return true;
}
}

bool eraseTree(const QByteArray &path, EraseStats *stats, const std::function<void(qint64)> &progress, const std::function<bool()> &stop)
{
    const QByteArray folder = folderOf(path);
    const int parent = ::open(folder.isEmpty() ? "." : folder.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (parent < 0) { const int e = errno; if (e != ENOENT) stats->problems.append({path, e}); return e == ENOENT; }
    Manifest here;
    QList<WalkProblem> ignored;
    walk(folder, nameOf(path), &here, &ignored);
    Links links;
    countLinks(here, &links);
    const bool ok = eraseIn(parent, nameOf(path), links, stats, progress, stop);
    ::fsync(parent);
    ::close(parent);
    return ok;
}
}
