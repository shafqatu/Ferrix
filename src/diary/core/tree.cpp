#include "tree.h"

#include <QDataStream>
#include <QFile>

#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <ctime>
#include <sys/xattr.h>
#include <unistd.h>

#include <algorithm>

namespace diary
{
namespace
{
QByteArray join(const QByteArray &a, const QByteArray &b) { return a.isEmpty() ? b : a + '/' + b; }
qint64 ns(const timespec &t) { return qint64(t.tv_sec) * 1000000000LL + t.tv_nsec; }

struct Fd
{
    int fd = -1;
    explicit Fd(int f = -1) : fd(f) {}
    Fd(const Fd &) = delete;
    Fd &operator=(const Fd &) = delete;
    ~Fd() { if (fd >= 0) ::close(fd); }
    operator int() const { return fd; }
};

Entry entryOf(const struct stat &st)
{
    Entry e;
    e.type = S_ISREG(st.st_mode) ? 'f' : S_ISDIR(st.st_mode) ? 'd' : S_ISLNK(st.st_mode) ? 'l' : S_ISCHR(st.st_mode) && st.st_rdev == 0 ? 'w' : S_ISFIFO(st.st_mode) ? 'p' : '?';
    e.ino = quint64(st.st_ino);
    e.size = qint64(st.st_size);
    e.mtime = ns(st.st_mtim);
    e.ctime = ns(st.st_ctim);
    e.mode = quint32(st.st_mode);
    e.uid = st.st_uid;
    e.gid = st.st_gid;
    return e;
}

bool sameLook(const Entry &a, const Entry &b)
{
    return a.type == b.type && a.size == b.size && a.mtime == b.mtime && a.mode == b.mode && a.uid == b.uid && a.gid == b.gid;
}

// The marks a file carries (the overlay's own, capabilities). The system's
// labels can't be written by a person; they're made again anyway.
bool copyMarks(int in, int out)
{
    char names[8192];
    const ssize_t n = ::flistxattr(in, names, sizeof names);
    if (n <= 0) return n == 0 || errno == ENOTSUP;
    bool ok = true;
    for (const char *p = names; p < names + n; p += std::strlen(p) + 1) {
        QByteArray v(65536, Qt::Uninitialized);
        const ssize_t got = ::fgetxattr(in, p, v.data(), size_t(v.size()));
        if (got < 0) continue;
        if (::fsetxattr(out, p, v.constData(), size_t(got), 0) != 0 && std::strncmp(p, "user.", 5) == 0) ok = false;
    }
    return ok;
}

bool sameBytes(int a, int b, qint64 size)
{
    QByteArray x(1 << 18, Qt::Uninitialized), y(1 << 18, Qt::Uninitialized);
    for (off_t at = 0; at < size;) {
        const ssize_t n = ::pread(a, x.data(), size_t(x.size()), at);
        if (n <= 0) return n == 0;
        for (ssize_t got = 0; got < n;) {
            const ssize_t m = ::pread(b, y.data() + got, size_t(n - got), at + got);
            if (m <= 0) return false;
            got += m;
        }
        if (std::memcmp(x.constData(), y.constData(), size_t(n)) != 0) return false;
        at += n;
    }
    return true;
}

// All of it, its holes as holes
bool copyBytes(int in, int out, qint64 size)
{
    if (::ftruncate(out, size) != 0) return false;
    bool range = true;
    for (off_t at = 0; at < size;) {
        const off_t data = ::lseek(in, at, SEEK_DATA);
        if (data < 0 && errno == ENXIO) return true;   // nothing but a hole from here on
        if (data >= 0) at = data;
        off_t end = data < 0 ? off_t(size) : ::lseek(in, at, SEEK_HOLE);
        if (end < 0 || end > size) end = off_t(size);
        while (at < end) {
            loff_t from = at, to = at;
            const size_t want = size_t(std::min<off_t>(end - at, 16 << 20));
            ssize_t n = range ? ::copy_file_range(in, &from, out, &to, want, 0) : -1;
            if (n < 0 && range && (errno == EXDEV || errno == ENOSYS || errno == EINVAL || errno == EOPNOTSUPP || errno == EPERM)) range = false;
            if (!range) {
                static thread_local QByteArray buf(1 << 20, Qt::Uninitialized);
                n = ::pread(in, buf.data(), std::min(want, size_t(buf.size())), at);
                if (n > 0 && ::pwrite(out, buf.constData(), size_t(n), at) != n) return false;
            }
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) return false;   // (0: shorter than it was, so it's being changed)
            at += n;
        }
    }
    return true;
}

// A file changed a moment ago could change again within the same tick of the
// disk's clock and look the same next time: its time isn't taken on its word
constexpr qint64 kJustNow = 2000000000LL;
qint64 now()
{
    timespec t{};
    ::clock_gettime(CLOCK_REALTIME, &t);
    return ns(t);
}

struct Copier
{
    qint64 began = now();
    QByteArray to, last;
    const Index *was = nullptr;
    const TreeRules *rules = nullptr;
    Index *index = nullptr;
    TreeDone *done = nullptr;
    const std::atomic<bool> *stop = nullptr;

    bool fail(const QByteArray &rel, const char *what, int err)
    {
        if (done->error.isEmpty())
            done->error = QStringLiteral("%1: %2: %3").arg(QFile::decodeName(rel.isEmpty() ? QByteArray(".") : rel), QLatin1String(what), QString::fromLocal8Bit(std::strerror(err)));
        return false;
    }

    // `in` is the folder's descriptor, `out` the new one's
    bool folder(int in, int out, const QByteArray &rel, int depth)
    {
        if (depth > 200) return fail(rel, "too deep", ELOOP);
        const int again = ::openat(in, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        DIR *dir = again >= 0 ? ::fdopendir(again) : nullptr;
        if (!dir) {
            if (again >= 0) ::close(again);
            return fail(rel, "can't look into it", errno);
        }
        QList<QByteArray> names;
        while (const dirent *d = ::readdir(dir)) {
            if (std::strcmp(d->d_name, ".") != 0 && std::strcmp(d->d_name, "..") != 0) names << QByteArray(d->d_name);
        }
        ::closedir(dir);
        for (const QByteArray &name : std::as_const(names)) {
            if (stop && *stop) return fail(rel, "stopped", ECANCELED);
            if (!one(in, out, name, join(rel, name), depth)) return false;
        }
        return true;
    }

    bool one(int in, int out, const QByteArray &name, const QByteArray &rel, int depth)
    {
        struct stat st{};
        if (::fstatat(in, name.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0) return errno == ENOENT ? true : fail(rel, "can't look at it", errno);
        Entry e = entryOf(st);
        if (e.ctime > began - kJustNow) e.ctime = 0;
        if (e.type == '?') return true;   // sockets: an app makes them again
        if (rules->skip && rules->skip(rel, e.type == 'd')) return true;
        const auto old = was ? was->constFind(rel) : Index::const_iterator();
        const bool known = was && old != was->constEnd();

        if (e.type == 'd') {
            if (::mkdirat(out, name.constData(), 0700) != 0) return fail(rel, "can't make the folder", errno);
            Fd i(::openat(in, name.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC)), o(::openat(out, name.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
            if (i < 0 || o < 0) return fail(rel, "can't open the folder", errno);
            if (!folder(i, o, rel, depth + 1)) return false;
            if (!dress(i, o, st, rel)) return false;
            index->insert(rel, e);
            return true;
        }
        if (e.type == 'l') {
            QByteArray target(qsizetype(std::max<off_t>(st.st_size, 1) + 4096), Qt::Uninitialized);
            const ssize_t n = ::readlinkat(in, name.constData(), target.data(), size_t(target.size() - 1));
            if (n < 0) return fail(rel, "can't read the link", errno);
            target.truncate(n);
            if (::symlinkat(target.constData(), out, name.constData()) != 0) return fail(rel, "can't make the link", errno);
            (void)!::fchownat(out, name.constData(), st.st_uid, st.st_gid, AT_SYMLINK_NOFOLLOW);
            const timespec t[2] = {st.st_mtim, st.st_mtim};
            (void)!::utimensat(out, name.constData(), t, AT_SYMLINK_NOFOLLOW);
            if (!known || !sameLook(*old, e)) ++done->changed;
            index->insert(rel, e);
            return true;
        }
        if (e.type == 'w' || e.type == 'p') {
            if (::mknodat(out, name.constData(), e.type == 'w' ? mode_t(S_IFCHR) : mode_t(S_IFIFO | (st.st_mode & 0777)), 0) != 0) return fail(rel, "can't make it", errno);
            if (!known || old->type != e.type) ++done->changed;
            index->insert(rel, e);
            return true;
        }

        // ---- A file
        ++done->files;
        const QByteArray lastPath = last.isEmpty() ? QByteArray() : last + '/' + rel;
        if (known && old->type == 'f' && sameLook(*old, e)) {
            // As it was: the last copy's file gets one more name. (The same bytes
            // are looked for when it's another file that only looks the same.)
            bool same = old->shared ? old->ino == e.ino : old->ino == e.ino && old->ctime == e.ctime && e.ctime != 0;
            if (!same) {
                Fd a(::openat(in, name.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NOCTTY | O_NONBLOCK)), b(::open(lastPath.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC));
                same = a >= 0 && b >= 0 && sameBytes(a, b, e.size);
            }
            if (same && ::linkat(AT_FDCWD, lastPath.constData(), out, name.constData(), 0) == 0) {
                e.shared = old->shared && old->ino == e.ino;
                index->insert(rel, e);
                return true;
            }
        }
        if (known && old->type == 'f' && old->shared && old->ino == e.ino && !sameLook(*old, e)) done->hurt << rel;
        ++done->changed;
        if (rules->share && rules->share(rel, e.size) && e.mtime <= began - rules->shareAge * 1000000000LL && !(known && old->shared && old->ino == e.ino) && ::linkat(in, name.constData(), out, name.constData(), 0) == 0) {
            e.shared = true;
            index->insert(rel, e);
            return true;
        }
        Fd i(::openat(in, name.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NOCTTY | O_NONBLOCK));
        if (i < 0) return errno == ENOENT ? true : fail(rel, "can't read it", errno);
        Fd o(::openat(out, name.constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600));
        if (o < 0) return fail(rel, "can't write its copy", errno);
        if (!copyBytes(i, o, e.size)) return fail(rel, "can't copy it", errno ? errno : EIO);
        struct stat after{};
        if (::fstat(i, &after) != 0 || ns(after.st_mtim) != e.mtime || after.st_size != st.st_size) return fail(rel, "it changed while it was being copied", EBUSY);
        if (!dress(i, o, st, rel)) return false;
        ++done->copied;
        done->bytes += (qint64(st.st_size) + 4095) / 4096 * 4096;
        index->insert(rel, e);
        return true;
    }

    // Owner, rights, marks and time, as the original's
    bool dress(int in, int out, const struct stat &st, const QByteArray &rel)
    {
        if (!copyMarks(in, out)) return fail(rel, "can't copy its marks", errno);
        struct stat now{};
        if (::fstat(out, &now) != 0) return fail(rel, "can't look at its copy", errno);
        if ((now.st_uid != st.st_uid || now.st_gid != st.st_gid) && ::fchown(out, st.st_uid, st.st_gid) != 0) return fail(rel, "can't give it its owner", errno);
        if (::fchmod(out, st.st_mode & 07777) != 0) return fail(rel, "can't give it its rights", errno);
        const timespec t[2] = {st.st_mtim, st.st_mtim};
        if (::futimens(out, t) != 0) return fail(rel, "can't give it its time", errno);
        return true;
    }
};

bool removeIn(int parent, const char *name, int depth)
{
    if (::unlinkat(parent, name, 0) == 0 || errno == ENOENT) return true;
    if ((errno != EISDIR && errno != EPERM) || depth > 220) return false;
    int fd = ::openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0 && errno == EACCES && ::fchmodat(parent, name, 0700, 0) == 0) fd = ::openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) return errno == ENOENT;
    struct stat st{};
    if (::fstat(fd, &st) == 0 && (st.st_mode & 0700) != 0700) (void)!::fchmod(fd, 0700);
    DIR *dir = ::fdopendir(fd);
    if (!dir) {
        ::close(fd);
        return false;
    }
    bool ok = true;
    QList<QByteArray> names;
    while (const dirent *d = ::readdir(dir))
        if (std::strcmp(d->d_name, ".") != 0 && std::strcmp(d->d_name, "..") != 0) names << QByteArray(d->d_name);
    for (const QByteArray &n : std::as_const(names)) ok = removeIn(::dirfd(dir), n.constData(), depth + 1) && ok;
    ::closedir(dir);
    return ::unlinkat(parent, name, AT_REMOVEDIR) == 0 && ok;
}
}

bool copyTree(const QByteArray &from, const QByteArray &to, const QByteArray &last, const Index *lastIndex, const TreeRules &rules,
              Index *index, TreeDone *done, const std::atomic<bool> *stop)
{
    index->clear();
    *done = {};
    Copier c;
    c.to = to;
    c.last = last;
    c.was = last.isEmpty() ? nullptr : lastIndex;
    c.rules = &rules;
    c.index = index;
    c.done = done;
    c.stop = stop;
    Fd in(::open(from.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
    struct stat st{};
    if (in < 0 || ::fstat(in, &st) != 0) return c.fail({}, "can't open the folder", errno);
    if (::mkdir(to.constData(), 0700) != 0) return c.fail({}, "can't make the copy's folder", errno);
    Fd out(::open(to.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
    if (out < 0) return c.fail({}, "can't open the copy's folder", errno);
    if (!c.folder(in, out, {}, 0) || !c.dress(in, out, st, {})) return false;
    // What was there last time and isn't now
    if (c.was)
        for (auto it = c.was->constBegin(); it != c.was->constEnd(); ++it)
            if (it->type != 'd' && !index->contains(it.key())) ++done->changed;
    return true;
}

bool removeTree(const QByteArray &path) { return !path.isEmpty() && path != "/" && removeIn(AT_FDCWD, path.constData(), 0); }

QByteArray packIndex(const Index &index)
{
    QByteArray raw;
    QDataStream s(&raw, QIODevice::WriteOnly);
    s.setVersion(QDataStream::Qt_6_8);
    s << quint32(0x44495831) << quint32(index.size());
    for (auto it = index.constBegin(); it != index.constEnd(); ++it)
        s << it.key() << quint8(it->type) << it->shared << it->ino << it->size << it->mtime << it->ctime << it->mode << it->uid << it->gid;
    return qCompress(raw, 1);
}

bool unpackIndex(const QByteArray &data, Index *index)
{
    index->clear();
    const QByteArray raw = qUncompress(data);
    QDataStream s(raw);
    s.setVersion(QDataStream::Qt_6_8);
    quint32 magic = 0, n = 0;
    s >> magic >> n;
    if (magic != 0x44495831) return false;
    for (quint32 i = 0; i < n && s.status() == QDataStream::Ok; ++i) {
        QByteArray k;
        quint8 type = 0;
        Entry e;
        s >> k >> type >> e.shared >> e.ino >> e.size >> e.mtime >> e.ctime >> e.mode >> e.uid >> e.gid;
        e.type = char(type);
        index->insert(k, e);
    }
    return s.status() == QDataStream::Ok;
}

bool syncDisk(const QByteArray &path)
{
    Fd fd(::open(path.constData(), O_RDONLY | O_CLOEXEC));
    return fd >= 0 && ::syncfs(fd) == 0;
}

bool exchange(const QByteArray &a, const QByteArray &b) { return ::renameat2(AT_FDCWD, a.constData(), AT_FDCWD, b.constData(), RENAME_EXCHANGE) == 0; }

quint64 inodeOfFolder(const QByteArray &path)
{
    struct stat st{};
    return ::lstat(path.constData(), &st) == 0 && S_ISDIR(st.st_mode) ? quint64(st.st_ino) : 0;
}
}
