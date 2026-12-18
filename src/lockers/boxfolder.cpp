#include "boxfolder.h"
#include "boxanswers.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/openat2.h>
#include <sched.h>
#include <string>
#include <sys/file.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

#ifndef OPEN_TREE_CLONE
#include <linux/mount.h>
#endif

namespace lockers
{
namespace
{
int openNoLinks(int dir, const char *path, int flags)
{
    struct open_how how {};
    how.flags = __u64(flags | O_CLOEXEC);
    how.resolve = RESOLVE_NO_SYMLINKS;
    return int(syscall(SYS_openat2, dir, path, &how, sizeof how));
}

int openNs(pid_t pid, const char *what)
{
    const std::string p = "/proc/" + std::to_string(pid) + "/ns/" + what;
    return open(p.c_str(), O_RDONLY | O_CLOEXEC);
}

quint64 mountIdOf(int fd)
{
    struct statx sx {};
    return statx(fd, "", AT_EMPTY_PATH, STATX_MNT_ID, &sx) == 0 && (sx.stx_mask & STATX_MNT_ID) ? sx.stx_mnt_id : 0;
}

// A child that joins the box and does `work` there; what it writes to the
// pipe comes back. (This program has no threads, so the child may do more
// than system calls.)
QByteArray inBox(pid_t conmon, pid_t box, int (*work)(int boxMnt, int out, void *with), void *with, int *error)
{
    *error = 0;
    const int user = openNs(conmon, "user"), podman = openNs(conmon, "mnt"), inside = openNs(box, "mnt");
    int pipes[2] = {-1, -1};
    QByteArray back;
    if (user < 0 || podman < 0 || inside < 0 || pipe2(pipes, O_CLOEXEC) != 0) {
        *error = errno ? errno : EIO;
    } else if (const pid_t pid = fork(); pid < 0) {
        *error = errno;
    } else if (pid == 0) {
        ::close(pipes[0]);
        int e = 0;
        if (setns(user, CLONE_NEWUSER) != 0 || setns(podman, CLONE_NEWNS) != 0) e = errno;
        else e = work(inside, pipes[1], with);
        _exit(e < 0 || e > 254 ? EIO : e);
    } else {
        ::close(pipes[1]);
        pipes[1] = -1;
        char buf[4096];
        ssize_t n;
        while ((n = read(pipes[0], buf, sizeof buf)) > 0 || (n < 0 && errno == EINTR))
            if (n > 0) back.append(buf, n);
        int status = 0;
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
        *error = WIFEXITED(status) ? WEXITSTATUS(status) : EIO;
    }
    for (int fd : {user, podman, inside, pipes[0], pipes[1]})
        if (fd >= 0) ::close(fd);
    return back;
}

struct Going
{
    QByteArray path;
    dev_t dev;
    ino_t ino;
    bool gitToo;
};

// In the child: the folder, cloned in Podman's namespace, attached in the box's
int putIn(int boxMnt, int out, void *with)
{
    const Going *in = static_cast<const Going *>(with);
    const int src = openNoLinks(AT_FDCWD, in->path.constData(), O_PATH | O_DIRECTORY);
    if (src < 0) return errno;
    struct stat st;
    // The folder that was checked, not one that took its place since
    if (fstat(src, &st) != 0 || st.st_dev != in->dev || st.st_ino != in->ino) return ESTALE;
    auto cloned = [](int fd, bool readOnly) {
        // (With something mounted further down, the kernel only clones all of
        // it or nothing: an ordinary user can't uncover what lies under a mount)
        unsigned all = 0;
        int tree = int(open_tree(fd, "", AT_EMPTY_PATH | OPEN_TREE_CLONE | OPEN_TREE_CLOEXEC));
        if (tree < 0 && errno == EINVAL) {
            all = AT_RECURSIVE;
            tree = int(open_tree(fd, "", AT_EMPTY_PATH | AT_RECURSIVE | OPEN_TREE_CLONE | OPEN_TREE_CLOEXEC));
        }
        if (tree < 0) return -errno;
        struct mount_attr a {};
        a.attr_set = MOUNT_ATTR_NOSUID | MOUNT_ATTR_NODEV | (readOnly ? MOUNT_ATTR_RDONLY : 0);
        if (mount_setattr(tree, "", AT_EMPTY_PATH | all, &a, sizeof a) != 0) { const int e = errno; ::close(tree); return -e; }
        return tree;
    };
    const int tree = cloned(src, false);
    if (tree < 0) return -tree;
    int git = -1;
    if (!in->gitToo) {
        const int g = openNoLinks(src, ".git", O_PATH);
        if (g >= 0) {
            git = cloned(g, true);
            if (git < 0) return -git;
        }
        // (no .git, or one that is a link: nothing to put over it)
    }
    if (setns(boxMnt, CLONE_NEWNS) != 0) return errno;
    // The way there, without following a link the box may have left on it
    int at = open("/", O_PATH | O_DIRECTORY | O_CLOEXEC);
    std::string path;
    for (const QByteArray &part : in->path.split('/')) {
        if (part.isEmpty()) continue;
        path += '/' + part.toStdString();
        int next = openat(at, part.constData(), O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (next < 0 && errno == ENOENT) {
            if (mkdirat(at, part.constData(), 0755) != 0) return errno;
            const std::string line = "made " + path + '\n';
            (void)!write(out, line.data(), line.size());
            next = openat(at, part.constData(), O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        }
        if (next < 0) return errno;
        ::close(at);
        at = next;
    }
    if (move_mount(tree, "", at, "", MOVE_MOUNT_F_EMPTY_PATH | MOVE_MOUNT_T_EMPTY_PATH) != 0) return errno;
    const std::string line = "mount " + std::to_string(mountIdOf(tree)) + '\n';
    (void)!write(out, line.data(), line.size());
    if (git >= 0) {
        const int g = openNoLinks(AT_FDCWD, (in->path + "/.git").constData(), O_PATH);
        if (g < 0 || move_mount(git, "", g, "", MOVE_MOUNT_F_EMPTY_PATH | MOVE_MOUNT_T_EMPTY_PATH) != 0) {
            const int e = errno;
            umount2(in->path.constData(), MNT_DETACH | UMOUNT_NOFOLLOW);
            return e;
        }
        const std::string l = "git " + std::to_string(mountIdOf(git)) + '\n';
        (void)!write(out, l.data(), l.size());
    }
    return 0;
}

int takeOut(int boxMnt, int, void *with)
{
    const QByteArray *path = static_cast<const QByteArray *>(with);
    if (setns(boxMnt, CLONE_NEWNS) != 0) return errno;
    return umount2(path->constData(), MNT_DETACH | UMOUNT_NOFOLLOW) == 0 ? 0 : errno;
}

int removeMade(int boxMnt, int, void *with)
{
    const QList<QByteArray> *made = static_cast<const QList<QByteArray> *>(with);
    if (setns(boxMnt, CLONE_NEWNS) != 0) return errno;
    // (only folders that are empty: rmdir does nothing else)
    for (auto it = made->crbegin(); it != made->crend(); ++it) {
        const qsizetype cut = it->lastIndexOf('/');
        const int dir = openNoLinks(AT_FDCWD, cut > 0 ? it->left(cut).constData() : "/", O_PATH | O_DIRECTORY);
        if (dir < 0) continue;
        unlinkat(dir, it->mid(cut + 1).constData(), AT_REMOVEDIR);
        ::close(dir);
    }
    return 0;
}

struct Mounted { QByteArray path, root; bool readOnly = false; };

// The box's mounts: /proc/PID/mountinfo, ID → where it is now
QHash<quint64, Mounted> mountsOf(pid_t pid)
{
    QHash<quint64, Mounted> out;
    QFile f(QStringLiteral("/proc/%1/mountinfo").arg(pid));
    if (!f.open(QIODevice::ReadOnly)) return out;
    auto plain = [](const QByteArray &s) {
        QByteArray r;
        for (qsizetype i = 0; i < s.size(); ++i) {
            if (s.at(i) == '\\' && i + 3 < s.size()) { r += char(s.mid(i + 1, 3).toInt(nullptr, 8)); i += 3; }
            else r += s.at(i);
        }
        return r;
    };
    for (const QByteArray &l : f.readAll().split('\n')) {
        const QList<QByteArray> p = l.split(' ');
        if (p.size() < 6) continue;
        out.insert(p.at(0).toULongLong(), {plain(p.at(4)), plain(p.at(3)), p.at(5).split(',').contains("ro")});
    }
    return out;
}

pid_t parentOf(pid_t pid)
{
    QFile f(QStringLiteral("/proc/%1/status").arg(pid));
    if (f.open(QIODevice::ReadOnly))
        for (const QByteArray &l : f.readAll().split('\n'))
            if (l.startsWith("PPid:")) return pid_t(l.mid(5).trimmed().toInt());
    return 0;
}

QJsonObject record(int fd)
{
    QByteArray data;
    char buf[4096];
    ssize_t n;
    off_t at = 0;
    while ((n = pread(fd, buf, sizeof buf, at)) > 0) { data.append(buf, n); at += n; }
    return QJsonDocument::fromJson(data).object();
}
bool setRecord(int fd, const QJsonObject &o)
{
    const QByteArray data = QJsonDocument(o).toJson(QJsonDocument::Compact);
    return ftruncate(fd, 0) == 0 && pwrite(fd, data.constData(), size_t(data.size()), 0) == data.size();
}

class Gate
{
  public:
    explicit Gate(const QString &dir)
    {
        m_fd = ::open(QFile::encodeName(dir + QStringLiteral("/gate")).constData(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
        if (m_fd >= 0)
            while (flock(m_fd, LOCK_EX) != 0 && errno == EINTR) {}
    }
    ~Gate() { if (m_fd >= 0) ::close(m_fd); }
    Gate(const Gate &) = delete;

  private:
    int m_fd;
};

QString openDir(const QString &box) { return answers::runtimeDir() + QStringLiteral("/open/") + box; }
}   // namespace

BoxFolders::BoxFolders(const QString &box, pid_t boxPid, const QString &boxHome)
    : m_box(box), m_home(boxHome), m_dir(openDir(box)), m_pid(boxPid)
{
    QDir().mkpath(m_dir);
    if (boxPid > 1) m_conmon = parentOf(boxPid);
}

BoxFolders::~BoxFolders()
{
    for (int fd : std::as_const(m_holds)) ::close(fd);
}

BoxFolders::Result BoxFolders::open(const QString &folder, bool gitToo, const QString &what, QString *error)
{
    const QByteArray path = QFile::encodeName(folder);
    struct stat st;
    if (m_pid <= 1 || m_conmon <= 1 || lstat(path.constData(), &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != getuid()) {
        if (error) *error = QString::fromLocal8Bit(strerror(errno ? errno : ENOENT));
        return Failed;
    }
    const Gate gate(m_dir);
    const QHash<quint64, Mounted> mounts = mountsOf(m_pid);
    const QString file = m_dir + '/' + QString::fromLatin1(QCryptographicHash::hash(path, QCryptographicHash::Sha256).toHex().left(32)) + QStringLiteral(".json");
    // Given to the box when it was made (ticked in New Linux box), or a folder above it
    const QByteArray home = QFile::encodeName(QDir::homePath());
    QSet<quint64> ours;
    for (const QFileInfo &fi : QDir(m_dir).entryInfoList({QStringLiteral("*.json")}, QDir::Files)) {
        QFile f(fi.filePath());
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
            ours << quint64(o.value("mount").toInteger()) << quint64(o.value("git").toInteger());
        }
    }
    for (auto it = mounts.begin(); it != mounts.end(); ++it) {
        const QByteArray &at = it.value().path;
        if (ours.contains(it.key()) || at == "/" || at == home) continue;
        if (path != at && !path.startsWith(at + '/')) continue;
        if (!at.startsWith(home + '/') && !at.startsWith("/run/media/") && !at.startsWith("/media/")) continue;
        m_readOnly = it.value().readOnly;
        return Already;
    }
    const int fd = ::open(QFile::encodeName(file).constData(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) { if (error) *error = QString::fromLocal8Bit(strerror(errno)); return Failed; }
    // (those that have it open share the lock, so this can be written beside them)
    QJsonObject o = record(fd);
    const quint64 was = quint64(o.value("mount").toInteger());
    const bool there = was && o.value("pid").toInt() == int(m_pid) && mounts.contains(was) && mounts.value(was).root == o.value("root").toString().toUtf8();
    if (!there) {
        Going in{path, st.st_dev, st.st_ino, gitToo};
        int e = 0;
        const QByteArray back = inBox(m_conmon, m_pid, putIn, &in, &e);
        QJsonArray made = o.value("made").toArray();
        quint64 id = 0, git = 0;
        for (const QByteArray &l : back.split('\n')) {
            if (l.startsWith("made ")) made.append(QString::fromUtf8(l.mid(5)));
            else if (l.startsWith("mount ")) id = l.mid(6).toULongLong();
            else if (l.startsWith("git ")) git = l.mid(4).toULongLong();
        }
        const auto now = mountsOf(m_pid);
        if (e != 0 || !id || !now.contains(id)) {
            setRecord(fd, {{"path", folder}, {"made", made}});
            ::close(fd);
            tidy();
            if (error) *error = QString::fromLocal8Bit(strerror(e ? e : EIO));
            return Failed;
        }
        setRecord(fd, {{"path", folder}, {"pid", int(m_pid)}, {"mount", qint64(id)}, {"git", qint64(git)},
                       {"root", QString::fromUtf8(now.value(id).root)}, {"made", made}, {"what", what}});
    } else if (gitToo && o.value("git").toInteger()) {
        // Another command has it open with .git read only; this one is git itself
        QByteArray at = mounts.value(quint64(o.value("git").toInteger())).path;
        int e = 0;
        if (!at.isEmpty()) inBox(m_conmon, m_pid, takeOut, &at, &e);
        o.insert("git", 0);
        o.insert("what", what);
        setRecord(fd, o);
    } else if (o.value("what").toString() != what) {
        o.insert("what", what);
        setRecord(fd, o);
    }
    while (flock(fd, LOCK_SH) != 0 && errno == EINTR) {}
    m_holds << fd;
    return In;
}

void BoxFolders::close()
{
    const Gate gate(m_dir);
    for (int fd : std::as_const(m_holds)) ::close(fd);
    m_holds.clear();
    tidy();
}

// With the gate held: takes out every folder nobody holds. More than once
// around, since one can lie over another (a project inside a project).
void BoxFolders::tidy()
{
    const bool alive = m_pid > 1 && m_conmon > 1 && QFileInfo::exists(QStringLiteral("/proc/%1").arg(m_pid));
    const QStringList files = QDir(m_dir).entryList({QStringLiteral("*.json")}, QDir::Files);
    for (bool removed = true; removed;) {
        removed = false;
        // Those in use: a folder above one of them stays, or that one would go with it
        QStringList held;
        QHash<QString, QString> heldFile;
        for (const QString &name : files) {
            const int fd = ::open(QFile::encodeName(m_dir + '/' + name).constData(), O_RDWR | O_CLOEXEC | O_NOFOLLOW);
            if (fd < 0) continue;
            if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
                held << record(fd).value("path").toString();
                heldFile.insert(held.constLast(), name);
            }
            ::close(fd);
        }
        for (const QString &name : files) {
            const QString file = m_dir + '/' + name;
            const int fd = ::open(QFile::encodeName(file).constData(), O_RDWR | O_CLOEXEC | O_NOFOLLOW);
            if (fd < 0) continue;
            if (flock(fd, LOCK_EX | LOCK_NB) != 0) { ::close(fd); continue; }
            const QJsonObject o = record(fd);
            const QString above = o.value("path").toString() + '/';
            if (std::any_of(held.begin(), held.end(), [&above](const QString &h) { return h.startsWith(above); })) { ::close(fd); continue; }
            const quint64 id = quint64(o.value("mount").toInteger());
            bool gone = true;
            if (alive && id && o.value("pid").toInt() == int(m_pid)) {
                for (int i = 0; i < 4; ++i) {
                    const auto mounts = mountsOf(m_pid);
                    if (!mounts.contains(id) || mounts.value(id).root != o.value("root").toString().toUtf8()) break;
                    QByteArray at = mounts.value(id).path;
                    int e = 0;
                    inBox(m_conmon, m_pid, takeOut, &at, &e);
                    gone = !mountsOf(m_pid).contains(id);
                    if (gone || e == EINVAL) break;   // (EINVAL: another one lies over it; that goes first)
                }
            }
            if (!gone) { ::close(fd); continue; }
            // The empty folders made for it: in the box, or, when it's stopped, in its home
            QList<QByteArray> made;
            for (const QJsonValue &v : o.value("made").toArray()) {
                // (one on the way to a folder still in use goes with that one)
                const QString way = v.toString();
                const auto under = std::find_if(held.begin(), held.end(), [&way](const QString &h) { return h.startsWith(way + '/'); });
                if (under == held.end()) { made << way.toUtf8(); continue; }
                const int other = ::open(QFile::encodeName(m_dir + '/' + heldFile.value(*under)).constData(), O_RDWR | O_CLOEXEC | O_NOFOLLOW);
                if (other < 0) continue;
                QJsonObject theirs = record(other);
                QJsonArray all = theirs.value("made").toArray();
                if (!all.contains(way)) {
                    all.prepend(way);
                    theirs.insert("made", all);
                    setRecord(other, theirs);
                }
                ::close(other);
            }
            // The deepest first (they are taken from the end)
            std::sort(made.begin(), made.end(), [](const QByteArray &a, const QByteArray &b) { return a.size() < b.size(); });
            if (!made.isEmpty() && alive) {
                int e = 0;
                inBox(m_conmon, m_pid, removeMade, &made, &e);
            } else if (!made.isEmpty() && !m_home.isEmpty()) {
                const QByteArray home = QFile::encodeName(QDir::homePath());
                for (auto it = made.crbegin(); it != made.crend(); ++it) {
                    if (!it->startsWith(home + '/')) continue;
                    const QByteArray there = QFile::encodeName(m_home) + it->mid(home.size());
                    const qsizetype cut = there.lastIndexOf('/');
                    const int dir = openNoLinks(AT_FDCWD, there.left(cut).constData(), O_PATH | O_DIRECTORY);
                    if (dir < 0) continue;
                    unlinkat(dir, there.mid(cut + 1).constData(), AT_REMOVEDIR);
                    ::close(dir);
                }
            }
            QFile::remove(file);
            ::close(fd);
            removed = true;
        }
    }
}

QHash<QString, QString> BoxFolders::openNow(const QString &box)
{
    QHash<QString, QString> out;
    if (!QFileInfo::exists(openDir(box))) return out;
    const Gate gate(openDir(box));
    for (const QFileInfo &fi : QDir(openDir(box)).entryInfoList({QStringLiteral("*.json")}, QDir::Files)) {
        const int fd = ::open(QFile::encodeName(fi.filePath()).constData(), O_RDONLY | O_CLOEXEC);
        if (fd < 0) continue;
        if (flock(fd, LOCK_EX | LOCK_NB) != 0) { const QJsonObject o = record(fd); out.insert(o.value("path").toString(), o.value("what").toString()); }
        else flock(fd, LOCK_UN);
        ::close(fd);
    }
    return out;
}
}
