#pragma once
// SPDX-License-Identifier: GPL-3.0-or-later
// Files as the kernel names them (bytes, never text: a name that isn't UTF-8
// comes back as it was), and the list of what is packed: the manifest. One
// line per file, folder or link, with what the comparing found: its SHA-256.
#include <QByteArray>
#include <QHash>
#include <QList>
#include <QMap>
#include <QString>

#include <functional>
#include <vector>

#include <sys/stat.h>
#include <sys/types.h>

namespace travel
{
struct Entry
{
    char type = 'f';            // f file, d folder, l link, o other (a socket or pipe: nothing to keep)
    qint64 size = 0;
    qint64 mtime = 0, ctime = 0;   // nanoseconds
    quint64 ino = 0;
    quint32 mode = 0;
    quint32 nlink = 1;
    QByteArray path;            // under the home folder, no leading "/"
    QByteArray hash;            // SHA-256 (hex) of what was read back; links: their target, percent-encoded
    QMap<QByteArray, QByteArray> xattrs;   // user.* only (Files' tags)
    bool compared = false;      // read back from the store and equal, byte for byte (not kept in the file)
};

class Manifest
{
  public:
    std::vector<Entry> entries;
    int find(const QByteArray &path) const { return m_at.value(path, -1); }
    Entry *at(const QByteArray &path) { const int i = find(path); return i < 0 ? nullptr : &entries[size_t(i)]; }
    const Entry *at(const QByteArray &path) const { const int i = find(path); return i < 0 ? nullptr : &entries[size_t(i)]; }
    void add(Entry e);
    void index();
    qint64 bytes() const;
    qint64 files() const;
    QByteArray toText() const;
    static bool fromText(const QByteArray &text, Manifest *out);

  private:
    QHash<QByteArray, int> m_at;
};

Entry entryOf(const struct stat &st);
/** The same size, times, inode: nobody has written to it since. */
bool unchanged(const Entry &e, const struct stat &st);

struct WalkProblem
{
    QByteArray path;
    int error = 0;              // errno; EXDEV: another disk is mounted there
};
/**
 * Everything under `home`/`rel` (rel itself included), folders before what's in
 * them. Links are never followed; another filesystem mounted inside is a problem.
 */
void walk(const QByteArray &home, const QByteArray &rel, Manifest *out, QList<WalkProblem> *problems, const std::function<bool()> &stop = {});

QByteArray percent(const QByteArray &name);
QByteArray unpercent(const QByteArray &text);

/** A whole file, or an empty one when it can't be read (ok says which). */
QByteArray readFile(const QByteArray &path, bool *ok = nullptr, qint64 most = 512 * 1024 * 1024);
/** Written beside it, synced, renamed over it, the folder synced: after a power cut it's the old or the new. */
bool writeFile(const QByteArray &path, const QByteArray &data, mode_t mode = 0600, QString *why = nullptr);
/** mkdir -p, 0700 for what it makes. */
bool makeFolders(const QByteArray &path, mode_t mode = 0700);
bool syncFolder(const QByteArray &path);
/** This file's bytes are on the disk (whoever wrote them). */
bool syncFile(const QByteArray &path);
/**
 * The disk a folder is on, opened before something is written there: flush()
 * says whether everything written since, by anyone, has got there. 0, or what
 * went wrong: said once, so whoever asks has to act on it.
 */
class Disk
{
public:
    explicit Disk(const QByteArray &folder);
    ~Disk();
    Q_DISABLE_COPY(Disk)
    int flush();

private:
    int m_fd = -1, m_error = 0;
};
QByteArray folderOf(const QByteArray &path);
QByteArray nameOf(const QByteArray &path);
QMap<QByteArray, QByteArray> userXattrs(int fd);
QString errorText(int error);

/** SHA-256 (hex) of a file, "" when it can't be read; `size` gets its length. */
QByteArray hashFile(const QByteArray &path, qint64 *size = nullptr, const std::function<bool()> &stop = {});
/** The same bytes in both. */
bool sameContent(const QByteArray &a, const QByteArray &b);
}
