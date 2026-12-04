#include "trash.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUrl>

#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Rec::Trash
{
QString folder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash");
}

QString move(const QString &file, const QString &originalPath, QString *error)
{
    auto fail = [error](const QString &why) {
        if (error) *error = why;
        return QString();
    };
    const QFileInfo fi(file);
    if (!fi.exists()) return fail(QObject::tr("“%1” isn't there any more.").arg(fi.fileName()));
    const QString original = QFileInfo(originalPath.isEmpty() ? file : originalPath).absoluteFilePath();

    const QString trash = folder();
    const QString files = trash + QStringLiteral("/files"), info = trash + QStringLiteral("/info");
    for (const QString &d : {trash, files, info}) {
        if (!QDir().mkpath(d)) return fail(QObject::tr("The Trash couldn't be made."));
        ::chmod(QFile::encodeName(d).constData(), 0700);
    }
    // Not on the home disk: Qt knows the other trash folders ($topdir/.Trash-uid)
    struct stat a{}, b{};
    if (::stat(QFile::encodeName(file).constData(), &a) == 0 && ::stat(QFile::encodeName(files).constData(), &b) == 0 && a.st_dev != b.st_dev) {
        QString inTrash;
        if (QFile::moveToTrash(file, &inTrash)) return inTrash;
        return fail(QObject::tr("“%1” couldn't be moved to the Trash.").arg(fi.fileName()));
    }

    // A free name: "Recording.opus", then "Recording.2.opus" …; the info file
    // is made first (O_EXCL), which takes the name
    const QFileInfo orig(original);
    const QString base = orig.completeBaseName(), suffix = orig.suffix();
    const QString when = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss"));
    const QByteArray body = "[Trash Info]\nPath=" + QUrl::toPercentEncoding(original, "/") + "\nDeletionDate=" + when.toLatin1() + "\n";
    for (int n = 1; n < 10000; ++n) {
        QString name = n == 1 ? orig.fileName() : QStringLiteral("%1.%2").arg(base).arg(n) + (suffix.isEmpty() ? QString() : u'.' + suffix);
        const QString infoPath = info + u'/' + name + QStringLiteral(".trashinfo");
        const QString target = files + u'/' + name;
        const int fd = ::open(QFile::encodeName(infoPath).constData(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        if (fd < 0) {
            if (errno == EEXIST) continue;
            return fail(QObject::tr("The Trash couldn't be written."));
        }
        const bool wrote = ::write(fd, body.constData(), size_t(body.size())) == body.size();
        ::close(fd);
        if (!wrote || QFileInfo::exists(target)) {
            QFile::remove(infoPath);
            if (!wrote) return fail(QObject::tr("The Trash couldn't be written."));
            continue;
        }
        if (::rename(QFile::encodeName(file).constData(), QFile::encodeName(target).constData()) != 0) {
            QFile::remove(infoPath);
            return fail(QObject::tr("“%1” couldn't be moved to the Trash.").arg(fi.fileName()));
        }
        return target;
    }
    return fail(QObject::tr("The Trash is too full of files with this name."));
}
}
