#include "crawler.h"
#include "kinds.h"
#include "settings.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <dirent.h>
#include <fcntl.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <unistd.h>

namespace
{
constexpr int kDirsPerStep = 30;
constexpr qint64 kReadLimit = 300LL * 1024 * 1024;   // bigger files: names only
constexpr uint32_t kMask = IN_CREATE | IN_CLOSE_WRITE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_DELETE_SELF | IN_MOVE_SELF | IN_ONLYDIR;

bool hidden(const char *name) { return name[0] == '.'; }
}

Crawler::Crawler(Index *index, Settings *settings, QObject *parent) : QObject(parent), m_index(index), m_settings(settings)
{
    m_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (m_fd >= 0) {
        m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
        connect(m_notifier, &QSocketNotifier::activated, this, &Crawler::onInotify);
    }
    m_dirtyTimer.setSingleShot(true);
    m_dirtyTimer.setInterval(1500);
    connect(&m_dirtyTimer, &QTimer::timeout, this, &Crawler::flushDirty);
}

Crawler::~Crawler()
{
    if (m_fd >= 0) ::close(m_fd);
}

void Crawler::setPaused(bool on)
{
    if (m_paused == on) return;
    m_paused = on;
    if (!on && !m_stack.isEmpty()) QTimer::singleShot(0, this, &Crawler::step);
}

bool Crawler::leftOut(const QString &dir) const
{
    for (const QString &rule : m_settings->leftOut()) {
        const qsizetype stars = rule.indexOf(QLatin1String("/**/"));
        if (stars >= 0) {
            // "~/Projects/**/node_modules": every node_modules inside Projects
            const QString under = rule.left(stars), name = rule.mid(stars + 4);
            if (dir.startsWith(under + QLatin1Char('/')) && QFileInfo(dir).fileName() == name) return true;
        } else if (dir == rule || dir.startsWith(rule + QLatin1Char('/'))) {
            return true;
        }
    }
    return false;
}

int Crawler::doneFor(const QString &path, qint64 size, const QString &reader) const
{
    if (reader.isEmpty() || size > kReadLimit || kinds::namesOnlyByKind(path)) return 3;
    for (const QString &d : m_settings->namesOnly())
        if (path.startsWith(d + QLatin1Char('/'))) return 3;
    const kinds::Kind k = kinds::of(QFileInfo(path).fileName());
    if (!m_settings->reads(QString::fromLatin1(k.group))) return 3;
    return 0;
}

void Crawler::putFile(const QString &path, qint64 size, qint64 mtime)
{
    const kinds::Kind k = kinds::of(QFileInfo(path).fileName());
    m_index->put(path, size, mtime, doneFor(path, size, QString::fromLatin1(k.reader)));
}

// A folder on another file system that lives somewhere else: a cloud drive
// (rclone and the like, FUSE), a network share (NFS, SMB, sshfs) or a
// virtual machine's shared folder. Never walked: listing it would reach the
// network, and opening a file in it could download it.
bool Crawler::elsewhere(const QString &path, dev_t dev) const
{
    if (dev == m_homeDev) return false;
    struct statfs sf;
    if (statfs(QFile::encodeName(path).constData(), &sf) != 0) return true;
    switch (static_cast<unsigned long>(sf.f_type)) {
    case 0x65735546UL:   // FUSE (rclone, sshfs, gvfs, …)
    case 0x6969UL:       // NFS
    case 0xFF534D42UL:   // CIFS
    case 0xFE534D42UL:   // SMB2
    case 0x517BUL:       // SMB
    case 0x01021997UL:   // 9p (a machine's shared folder)
    case 0x564C:         // NCP
        return true;
    default:
        return false;
    }
}

void Crawler::rescan()
{
    struct stat home;
    m_homeDev = ::stat(QFile::encodeName(QDir::homePath()).constData(), &home) == 0 ? home.st_dev : 0;
    m_known = m_index->known();
    m_seen.clear();
    m_stack = QStringList{QDir::homePath()} + m_extraRoots;
    m_fullWalk = true;
    QTimer::singleShot(0, this, &Crawler::step);
}

void Crawler::walkAllNow()
{
    rescan();
    while (!m_stack.isEmpty()) {
        m_index->begin();
        for (int i = 0; i < 500 && !m_stack.isEmpty(); ++i) walkDir(m_stack.takeLast());
        m_index->commit();
    }
    step();   // the end of the walk: what's gone goes
}

void Crawler::watch(const QString &dir)
{
    if (m_fd < 0 || m_watchOf.contains(dir)) return;
    const int wd = inotify_add_watch(m_fd, QFile::encodeName(dir).constData(), kMask);
    if (wd < 0) return;   // out of watches: the folder is still found at the next walk
    m_watches.insert(wd, dir);
    m_watchOf.insert(dir, wd);
}

void Crawler::walkDir(const QString &dir)
{
    DIR *d = opendir(QFile::encodeName(dir).constData());
    if (!d) return;
    watch(dir);
    const int dfd = dirfd(d);
    while (const dirent *e = readdir(d)) {
        if (hidden(e->d_name)) continue;   // ".", "..", and every hidden file and folder
        struct stat st;
        if (fstatat(dfd, e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0) continue;
        const QString path = dir + QLatin1Char('/') + QFile::decodeName(e->d_name);
        if (S_ISDIR(st.st_mode)) {
            if (leftOut(path) || elsewhere(path, st.st_dev)) continue;
            m_seen.insert(path);
            const auto k = m_known.constFind(path);
            if (k == m_known.constEnd() || k->mtime != qint64(st.st_mtime)) m_index->put(path, 0, st.st_mtime, 3, true);
            m_stack.append(path);
        } else if (S_ISREG(st.st_mode)) {
            // A cloud drive's download still under way (rclone): not a file yet
            if (path.endsWith(QLatin1String(".partial"))) continue;
            m_seen.insert(path);
            const auto k = m_known.constFind(path);
            const kinds::Kind kind = kinds::of(QFile::decodeName(e->d_name));
            const int want = doneFor(path, st.st_size, QString::fromLatin1(kind.reader));
            if (k != m_known.constEnd() && k->size == qint64(st.st_size) && k->mtime == qint64(st.st_mtime) && ((want == 3) == (k->done == 3)))
                continue;
            m_index->put(path, st.st_size, st.st_mtime, want);
        }
        // links, sockets, devices: never
    }
    closedir(d);
}

void Crawler::step()
{
    if (m_paused) return;
    if (!m_stack.isEmpty()) {
        m_index->begin();
        for (int i = 0; i < kDirsPerStep && !m_stack.isEmpty(); ++i) walkDir(m_stack.takeLast());
        m_index->commit();
        emit changed();
        QTimer::singleShot(m_stack.isEmpty() ? 0 : 2, this, &Crawler::step);
        return;
    }
    if (m_fullWalk) {
        // Whatever the index knew that the walk didn't find has gone
        m_fullWalk = false;
        m_index->begin();
        for (auto it = m_known.cbegin(); it != m_known.cend(); ++it)
            if (!m_seen.contains(it.key())) m_index->remove(it->id);
        m_index->setKv(QStringLiteral("firstLook"), m_index->kv(QStringLiteral("firstLook")).isEmpty()
                                                         ? QString::number(QDateTime::currentSecsSinceEpoch())
                                                         : m_index->kv(QStringLiteral("firstLook")));
        m_index->commit();
        m_known.clear();
        m_seen.clear();
        emit walkDone();
        emit changed();
    }
}

void Crawler::onInotify()
{
    alignas(inotify_event) char buf[16384];
    for (;;) {
        const ssize_t n = ::read(m_fd, buf, sizeof buf);
        if (n <= 0) break;
        for (ssize_t at = 0; at < n;) {
            const auto *ev = reinterpret_cast<const inotify_event *>(buf + at);
            at += ssize_t(sizeof(inotify_event) + ev->len);
            if (ev->mask & IN_Q_OVERFLOW) {
                rescan();
                continue;
            }
            const QString dir = m_watches.value(ev->wd);
            if (ev->mask & IN_IGNORED) {
                m_watchOf.remove(dir);
                m_watches.remove(ev->wd);
                continue;
            }
            if (dir.isEmpty() || ev->len == 0 || hidden(ev->name)) continue;
            const QString path = dir + QLatin1Char('/') + QFile::decodeName(ev->name);
            if (ev->mask & (IN_DELETE | IN_MOVED_FROM)) {
                m_gone.insert(path);
                m_dirtyFiles.remove(path);
                m_dirtyDirs.remove(path);
            } else if (ev->mask & IN_ISDIR) {
                if (ev->mask & (IN_CREATE | IN_MOVED_TO)) {
                    m_gone.remove(path);
                    m_dirtyDirs.insert(path);
                }
            } else if (ev->mask & (IN_CLOSE_WRITE | IN_MOVED_TO | IN_CREATE)) {
                m_gone.remove(path);
                m_dirtyFiles.insert(path);
            }
        }
    }
    if (!m_gone.isEmpty() || !m_dirtyFiles.isEmpty() || !m_dirtyDirs.isEmpty()) m_dirtyTimer.start();
}

void Crawler::flushDirty()
{
    m_index->begin();
    for (const QString &p : std::as_const(m_gone)) {
        m_index->removeUnder(p);
        if (const int wd = m_watchOf.take(p)) m_watches.remove(wd);
    }
    for (const QString &p : std::as_const(m_dirtyFiles)) {
        struct stat st;
        if (lstat(QFile::encodeName(p).constData(), &st) == 0 && S_ISREG(st.st_mode)) putFile(p, st.st_size, st.st_mtime);
    }
    for (const QString &p : std::as_const(m_dirtyDirs)) {
        if (leftOut(p)) continue;
        struct stat st;
        if (lstat(QFile::encodeName(p).constData(), &st) != 0 || !S_ISDIR(st.st_mode)) continue;
        m_index->put(p, 0, st.st_mtime, 3, true);
        m_stack.append(p);
    }
    m_index->setKv(QStringLiteral("lastChange"), QString::number(QDateTime::currentSecsSinceEpoch()));
    m_index->commit();
    m_gone.clear();
    m_dirtyFiles.clear();
    m_dirtyDirs.clear();
    if (!m_stack.isEmpty()) QTimer::singleShot(0, this, &Crawler::step);
    emit changed();
}
