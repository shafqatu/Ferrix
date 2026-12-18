// SPDX-License-Identifier: GPL-3.0-or-later
#include "store.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

namespace viruses
{
namespace
{
QString tr(const char *s) { return QCoreApplication::translate("Viruses", s); }

bool goodId(const QString &id)
{
    static const QRegularExpression re(QStringLiteral("^[0-9a-f]{16}$"));
    return re.match(id).hasMatch();
}

// One plain line: names come from sticks and downloads
QString plain(const QString &text, int most)
{
    QString s = text.left(most);
    for (QChar &c : s)
        if (c.category() == QChar::Other_Control || c.category() == QChar::Other_Format || c.category() == QChar::Separator_Line
            || c.category() == QChar::Separator_Paragraph)
            c = u' ';
    return s;
}

// Where it came from (the marks downloads carry), so that's known again when it's put back
QJsonObject marks(const QJsonObject &o)
{
    QJsonObject out;
    for (auto it = o.begin(); it != o.end() && out.size() < 8; ++it)
        if (it.key().startsWith(QLatin1String("user.")) && it.key().size() < 60) out.insert(it.key(), plain(it.value().toString(), 2000));
    return out;
}

struct Close
{
    int fd;
    ~Close() { if (fd >= 0) ::close(fd); }
};

bool writeAll(int fd, const uchar *data, qsizetype n)
{
    while (n > 0) {
        const ssize_t w = ::write(fd, data, size_t(n));
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return false;
        data += w;
        n -= w;
    }
    return true;
}

// The same both ways (AES-256 in counter mode): from one open file to another,
// with the SHA-256 of the side that can be read. Bytes, or -1
qint64 scramble(int from, int to, const QByteArray &key, const QByteArray &iv, bool hashInput, QByteArray *sha256, qint64 most)
{
    EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new();
    if (!c) return -1;
    qint64 done = -1;
    if (EVP_EncryptInit_ex(c, EVP_aes_256_ctr(), nullptr, reinterpret_cast<const uchar *>(key.constData()), reinterpret_cast<const uchar *>(iv.constData())) == 1) {
        QCryptographicHash hash(QCryptographicHash::Sha256);
        QByteArray in(1 << 18, Qt::Uninitialized), out(1 << 18, Qt::Uninitialized);
        done = 0;
        for (;;) {
            const ssize_t n = ::read(from, in.data(), size_t(in.size()));
            if (n < 0 && errno == EINTR) continue;
            if (n == 0) break;
            int made = 0;
            if (n < 0 || done + n > most
                || EVP_EncryptUpdate(c, reinterpret_cast<uchar *>(out.data()), &made, reinterpret_cast<const uchar *>(in.constData()), int(n)) != 1
                || !writeAll(to, reinterpret_cast<const uchar *>(out.constData()), made)) {
                done = -1;
                break;
            }
            hash.addData(QByteArrayView(hashInput ? in.constData() : out.constData(), n));
            done += n;
        }
        *sha256 = hash.result().toHex();
        OPENSSL_cleanse(in.data(), size_t(in.size()));
    }
    EVP_CIPHER_CTX_free(c);
    return done;
}

QByteArray randomBytes(int n)
{
    QByteArray b(n, Qt::Uninitialized);
    return RAND_bytes(reinterpret_cast<uchar *>(b.data()), n) == 1 ? b : QByteArray();
}

bool save(const QString &path, const QByteArray &data)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    f.write(data);
    return f.commit();
}
}   // namespace

QString Store::lockAway(uid_t who, int fd, const QJsonObject &about, QString *why) const
{
    struct stat st{};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        *why = tr("That isn’t a file.");
        return {};
    }
    if (st.st_size > kMostFile) {
        *why = tr("It’s larger than 2 GB: too big to lock away.");
        return {};
    }
    const QString dir = folder(who);
    QDir().mkpath(dir);
    QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    qint64 held = 0;
    for (const QFileInfo &i : QDir(dir).entryInfoList({QStringLiteral("*.locked")}, QDir::Files)) held += i.size();
    struct statvfs room{};
    if (held + st.st_size > kMostPerson) {
        *why = tr("Too much is locked away already. Delete something there first.");
        return {};
    }
    if (::statvfs(QFile::encodeName(dir).constData(), &room) == 0 && qint64(room.f_bavail) * qint64(room.f_frsize) < st.st_size + (256LL << 20)) {
        *why = tr("There’s no room on the disk to lock it away.");
        return {};
    }
    const QByteArray key = randomBytes(32), iv = randomBytes(16), name = randomBytes(8).toHex();
    if (key.isEmpty() || iv.isEmpty() || name.size() != 16) {
        *why = tr("It couldn’t be locked away.");
        return {};
    }
    const QString id = QString::fromLatin1(name), body = dir + u'/' + id + QStringLiteral(".locked");
    const Close out{::open(QFile::encodeName(body).constData(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600)};
    ::lseek(fd, 0, SEEK_SET);
    QByteArray sha;
    const qint64 bytes = out.fd < 0 ? -1 : scramble(fd, out.fd, key, iv, true, &sha, kMostFile);
    const QJsonObject o{{"name", plain(about.value(QLatin1String("name")).toString(), 255)}, {"place", plain(about.value(QLatin1String("place")).toString(), 4000)},
                        {"virus", plain(about.value(QLatin1String("virus")).toString(), 120)}, {"when", double(QDateTime::currentSecsSinceEpoch())},
                        {"mode", int(st.st_mode & 0777)}, {"marks", marks(about.value(QLatin1String("marks")).toObject())}, {"bytes", double(bytes)}, {"sha256", QString::fromLatin1(sha)},
                        {"key", QString::fromLatin1(key.toHex())}, {"iv", QString::fromLatin1(iv.toHex())}};
    if (bytes < 0 || ::fsync(out.fd) != 0 || !save(dir + u'/' + id + QStringLiteral(".json"), QJsonDocument(o).toJson(QJsonDocument::Compact))) {
        QFile::remove(body);
        *why = tr("It couldn’t be locked away.");
        return {};
    }
    return id;
}

QJsonObject Store::read(uid_t who, const QString &id) const
{
    if (!goodId(id)) return {};
    QFile f(folder(who) + u'/' + id + QStringLiteral(".json"));
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.read(64 * 1024)).object() : QJsonObject();
}

QJsonArray Store::list(uid_t who) const
{
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    QList<QJsonObject> all;
    for (const QFileInfo &i : QDir(folder(who)).entryInfoList({QStringLiteral("*.json")}, QDir::Files)) {
        const QJsonObject o = read(who, i.completeBaseName());
        if (o.isEmpty()) continue;
        const qint64 when = qint64(o.value(QLatin1String("when")).toDouble());
        const int days = int(std::clamp<qint64>((when + kDays * 86400LL - now + 86399) / 86400, 0, kDays));
        all << QJsonObject{{"id", i.completeBaseName()}, {"name", o.value(QLatin1String("name"))}, {"place", o.value(QLatin1String("place"))},
                           {"virus", o.value(QLatin1String("virus"))}, {"when", double(when)}, {"days", days}, {"bytes", o.value(QLatin1String("bytes"))},
                           {"mode", o.value(QLatin1String("mode"))}, {"marks", o.value(QLatin1String("marks"))}};
    }
    std::sort(all.begin(), all.end(), [](const QJsonObject &a, const QJsonObject &b) { return a.value(QLatin1String("when")).toDouble() > b.value(QLatin1String("when")).toDouble(); });
    QJsonArray out;
    for (const QJsonObject &o : std::as_const(all)) out << o;
    return out;
}

int Store::count(uid_t who) const { return int(QDir(folder(who)).entryList({QStringLiteral("*.json")}, QDir::Files).size()); }

int Store::putBack(uid_t who, const QString &id, QString *why) const
{
    const QJsonObject o = read(who, id);
    if (o.isEmpty()) {
        *why = tr("It isn’t locked away any more.");
        return -1;
    }
    const QString dir = folder(who);
    const Close in{::open(QFile::encodeName(dir + u'/' + id + QStringLiteral(".locked")).constData(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW)};
    const Close out{::open(QFile::encodeName(dir).constData(), O_TMPFILE | O_RDWR | O_CLOEXEC, 0600)};
    QByteArray sha;
    const QByteArray want = o.value(QLatin1String("sha256")).toString().toLatin1();
    const QByteArray key = QByteArray::fromHex(o.value(QLatin1String("key")).toString().toLatin1()), iv = QByteArray::fromHex(o.value(QLatin1String("iv")).toString().toLatin1());
    if (in.fd < 0 || out.fd < 0 || key.size() != 32 || iv.size() != 16 || scramble(in.fd, out.fd, key, iv, false, &sha, kMostFile) < 0 || sha != want) {
        *why = tr("It couldn’t be put back: what was locked away can’t be read any more.");
        return -1;
    }
    // Its own person may have it from now on: the check lets this one file through
    const QString listed = dir + QStringLiteral("/let-through");
    QFile f(listed);
    QList<QByteArray> all = f.open(QIODevice::ReadOnly) ? f.read(1 << 20).split('\n') : QList<QByteArray>();
    f.close();
    all.removeAll(QByteArray());
    all.removeAll(want);
    all.prepend(want);
    if (all.size() > 1000) all.resize(1000);
    save(listed, all.join('\n') + '\n');
    // To read only, from its start: what the person's program gets can't change what's here
    return ::open(QByteArray("/proc/self/fd/" + QByteArray::number(out.fd)).constData(), O_RDONLY | O_CLOEXEC);
}

bool Store::remove(uid_t who, const QString &id) const
{
    if (read(who, id).isEmpty()) return false;
    // (the key first: without it the rest is noise)
    const QString base = folder(who) + u'/' + id;
    const bool gone = QFile::remove(base + QStringLiteral(".json"));
    QFile::remove(base + QStringLiteral(".locked"));
    return gone;
}

bool Store::letThrough(uid_t who, const QString &sha256) const
{
    QFile f(folder(who) + QStringLiteral("/let-through"));
    return sha256.size() == 64 && f.open(QIODevice::ReadOnly) && f.read(1 << 20).split('\n').contains(sha256.toLatin1());
}

int Store::tidy(qint64 now) const
{
    int left = 0;
    for (const QString &person : QDir(m_root).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool ok = false;
        const uid_t who = person.toUInt(&ok);
        if (!ok) continue;
        for (const QFileInfo &i : QDir(folder(who)).entryInfoList({QStringLiteral("*.json")}, QDir::Files)) {
            const double when = read(who, i.completeBaseName()).value(QLatin1String("when")).toDouble();
            // (a clock that was wrong when it was locked away: thirty days from now)
            if (now - qint64(when) < kDays * 86400LL) ++left;
            else if (!remove(who, i.completeBaseName())) ++left;
        }
        // What a power cut left: a body without its card
        for (const QFileInfo &i : QDir(folder(who)).entryInfoList({QStringLiteral("*.locked")}, QDir::Files))
            if (!QFileInfo::exists(i.path() + u'/' + i.completeBaseName() + QStringLiteral(".json")) && i.lastModified().toSecsSinceEpoch() < now - 86400)
                QFile::remove(i.filePath());
    }
    return left;
}
}   // namespace viruses
