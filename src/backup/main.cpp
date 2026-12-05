// ferrix-backup: Ferrix Backup's background program, without a window (the
// Control Panel's Backup page is its face).
//
//   ferrix-backup run [--now]       back up if one is due (the user timer looks
//                                   every 15 minutes), or now; then thin out the
//                                   old backups by the keeping rule
//   ferrix-backup run --first       now, the most important folders first (after a
//                                   disk warning): passwords and keys, documents,
//                                   desktop, pictures, mail, each its own backup,
//                                   then everything as usual
//   ferrix-backup status            what happened, as JSON
//   ferrix-backup init --drive UUID [--folder F] [--existing]
//   ferrix-backup init --sftp sftp:user@host:/path [--existing]
//                                   make a new backup there, keeping a new password
//                                   in the keyring and printing it once (to be
//                                   written down); with --existing, use the backup
//                                   that's there, its password read from stdin
//   ferrix-backup restic CMD ARGS…  restic on the backup, with its password (for the
//                                   Control Panel: snapshots, ls, find, dump,
//                                   restore, stats, unlock)
//
// The password goes from the keyring to restic only through RESTIC_PASSWORD
// in restic's own environment: never in its arguments, never in a file.
#include "backupcore.h"
#include "backupsecret.h"
#include "runner.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QRandomGenerator>
#include <QSet>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>
#include <vector>

using namespace ferrix::backup;

namespace
{
QString tr(const char *text) { return QCoreApplication::translate("Backup", text); }

void complain(const QString &words) { std::fprintf(stderr, "%s\n", qPrintable(words)); }

void usage(FILE *to)
{
    std::fputs("Usage:\n"
               "  ferrix-backup run [--now] [--first]\n"
               "  ferrix-backup status\n"
               "  ferrix-backup init (--drive UUID [--folder FOLDER] | --sftp sftp:user@host:/path) [--existing]\n"
               "  ferrix-backup restic snapshots|ls|find|dump|restore|stats|unlock [ARGS…]\n",
               to);
}

// 30 characters in groups of five, from 32 that can't be mistaken for each
// other when written down (no 0/O, no 1/I): 150 bits.
QByteArray makePassword()
{
    static const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    QRandomGenerator *random = QRandomGenerator::system();
    QByteArray out;
    for (int i = 0; i < 30; ++i) {
        if (i > 0 && i % 5 == 0) out += '-';
        out += alphabet[random->bounded(32)];
    }
    return out;
}

// A typed password as it was printed: "abcde fghjk…" → "ABCDE-FGHJK-…"
QByteArray asPrinted(const QByteArray &typed)
{
    QByteArray letters;
    for (const char ch : typed)
        if (ch != '-' && ch != ' ') letters += char(std::toupper(static_cast<unsigned char>(ch)));
    if (letters.size() != 30) return {};
    QByteArray out;
    for (int i = 0; i < 30; ++i) {
        if (i > 0 && i % 5 == 0) out += '-';
        out += letters.at(i);
    }
    return out;
}

QString makeId()
{
    QByteArray bytes(16, Qt::Uninitialized);
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(bytes.data()), 4);
    return QString::fromLatin1(bytes.toHex());
}

// restic once, waiting for it (init and its checks)
int runRestic(const QStringList &args, const QString &repo, const QByteArray &password, const Config &c, QString *errorText)
{
    QProcess p;
    p.setProcessEnvironment(resticEnvironment(repo, password));
    p.setProcessChannelMode(QProcess::SeparateChannels);
    p.start(resticProgram(), args + extraOptions(c));
    if (!p.waitForStarted(30000)) {
        if (errorText) *errorText = p.errorString();
        return -1;
    }
    p.closeWriteChannel();
    p.waitForFinished(-1);
    if (errorText) *errorText = QString::fromUtf8(p.readAllStandardError());
    return p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1;
}

int init(const QStringList &args)
{
    QString uuid, folder, sftp;
    bool existing = false;
    for (int i = 0; i < args.size(); ++i) {
        const QString &a = args.at(i);
        if (a == QLatin1String("--drive") && i + 1 < args.size()) uuid = args.at(++i);
        else if (a == QLatin1String("--folder") && i + 1 < args.size()) folder = args.at(++i);
        else if (a == QLatin1String("--sftp") && i + 1 < args.size()) sftp = args.at(++i);
        else if (a == QLatin1String("--existing")) existing = true;
        else {
            usage(stderr);
            return 2;
        }
    }
    if (uuid.isEmpty() == sftp.isEmpty()) {
        usage(stderr);
        return 2;
    }
    if (resticProgram().isEmpty()) {
        complain(explain(NoRestic, {}, {}).words);
        return NoRestic;
    }

    // The settings stay (what's left out, how often); where changes
    const Config before = readConfig();
    Config c = before;
    QString repo;
    if (!uuid.isEmpty()) {
        const Drive d = driveByUuid(uuid);
        c.kind = QStringLiteral("drive");
        c.driveUuid = uuid;
        c.driveLabel = d.label;
        if (d.mount.isEmpty()) {
            complain(explain(DriveMissing, {}, c).words);
            return DriveMissing;
        }
        if (d.readOnly) {
            complain(tr("The drive “%1” can only be read, not written to.").arg(d.label));
            return Failed;
        }
        if (folder.isEmpty()) folder = QString::fromLatin1(kDriveFolder) + u'/' + hostFolderName();
        folder = QDir::cleanPath(folder);
        if (folder.startsWith(u'/') || folder.startsWith(QLatin1String("..")) || folder == QLatin1String(".")) {
            complain(tr("That folder isn’t on the drive."));
            return 2;
        }
        c.driveFolder = folder;
        c.driveSize = d.size;
        c.driveUsb = d.usb;
        c.sftp.clear();
        repo = d.mount + u'/' + folder;
    } else {
        if (!sftp.startsWith(QLatin1String("sftp:")) || serverName(sftp).isEmpty()) {
            complain(tr("That isn’t an SSH place (sftp:you@computer:/folder)."));
            return 2;
        }
        c.kind = QStringLiteral("sftp");
        c.sftp = sftp;
        c.driveUuid.clear();
        c.driveFolder.clear();
        c.driveLabel.clear();
        c.driveSize = 0;
        c.driveUsb = false;
        repo = sftp;
    }

    const QString id = makeId();
    const QString label = c.kind == QLatin1String("drive") ? tr("Ferrix Backup password (the drive “%1”)").arg(c.driveLabel)
                                                           : tr("Ferrix Backup password (%1)").arg(serverName(c.sftp));
    QByteArray password;
    QString why, errorText;
    if (existing) {
        // The person types it; check it opens the backup before keeping it
        std::string line;
        int ch;
        while ((ch = std::getchar()) != EOF && ch != '\n') line.push_back(char(ch));
        QByteArray typed(line.data(), qsizetype(line.size()));
        std::fill(line.begin(), line.end(), '\0');
        if (typed.endsWith('\r')) typed.chop(1);
        if (typed.isEmpty()) {
            complain(tr("Type the backup’s password."));
            return NoPassword;
        }
        QList<QByteArray> tries{typed};
        const QByteArray printed = asPrinted(typed);
        if (!printed.isEmpty() && printed != typed) tries << printed;
        int code = -1;
        for (QByteArray &t : tries) {
            code = runRestic({QStringLiteral("cat"), QStringLiteral("config")}, repo, t, c, &errorText);
            if (code == 0) {
                password = t;
                break;
            }
            if (explain(code, errorText, c).kind != QLatin1String("password")) break;
        }
        for (QByteArray &t : tries) wipe(t);
        wipe(typed);
        if (password.isEmpty()) {
            complain(explain(code, errorText, c).words);
            return code > 0 ? code : Failed;
        }
        if (!storePassword(id, label, password, &why)) {
            wipe(password);
            complain(why);
            return NoPassword;
        }
    } else {
        if (c.kind == QLatin1String("drive") && QFileInfo::exists(repo + QStringLiteral("/config"))) {
            complain(tr("There’s a backup on this drive already: use it, with its password."));
            return Exists;
        }
        password = makePassword();
        // Kept first: a backup whose password got lost would be no use to anyone
        if (!storePassword(id, label, password, &why)) {
            wipe(password);
            complain(why);
            return NoPassword;
        }
        if (c.kind == QLatin1String("drive")) QDir().mkpath(repo);
        const int code = runRestic({QStringLiteral("init")}, repo, password, c, &errorText);
        if (code != 0) {
            clearPassword(id);
            wipe(password);
            complain(explain(code, errorText, c).words);
            return code > 0 ? code : Failed;
        }
    }

    // The old backup's password stays in the keyring: it still opens the old backup
    c.repoId = id;
    c.ready = true;
    if (!writeConfig(c, &why)) {
        wipe(password);
        complain(tr("The settings couldn’t be saved: %1").arg(why));
        return Failed;
    }
    // A new place starts a new history; the same one again (its password
    // typed in again) keeps it
    const bool samePlace = before.ready && before.kind == c.kind && before.driveUuid == c.driveUuid
                        && before.driveFolder == c.driveFolder && before.sftp == c.sftp;
    if (!samePlace) writeStatus({});
    if (!existing) {
        std::fwrite(password.constData(), 1, size_t(password.size()), stdout);
        std::fputc('\n', stdout);
        std::fflush(stdout);
    }
    wipe(password);
    return Ok;
}

int resticCommand(int argc, char *argv[], int first)
{
    static const QSet<QByteArray> allowed{"snapshots", "ls", "find", "dump", "restore", "stats", "unlock"};
    if (first >= argc || !allowed.contains(QByteArray(argv[first]))) {
        complain(tr("ferrix-backup passes on only these restic commands: snapshots, ls, find, dump, restore, stats, unlock."));
        return NotAllowed;
    }
    const Config c = readConfig();
    int code = Ok;
    const QString repo = repository(c, &code);
    if (repo.isEmpty()) {
        complain(explain(code, {}, c).words);
        return code;
    }
    const QString program = resticProgram();
    if (program.isEmpty()) {
        complain(explain(NoRestic, {}, c).words);
        return NoRestic;
    }
    QString why;
    QByteArray password = readPassword(c.repoId, &why);
    if (password.isEmpty()) {
        complain(why);
        return NoPassword;
    }
    for (const QByteArray &k : foreignVariables()) ::unsetenv(k.constData());
    ::setenv("RESTIC_REPOSITORY", QFile::encodeName(repo).constData(), 1);
    ::setenv("RESTIC_PASSWORD", password.constData(), 1);
    ::setenv("SSH_ASKPASS_REQUIRE", "never", 1);
    wipe(password);

    // restic in this process's place: its output and exit code are the caller's
    std::vector<QByteArray> keep;
    keep.push_back(QFile::encodeName(program));
    keep.push_back(QByteArray(argv[first]));
    for (const QString &o : extraOptions(c)) keep.push_back(o.toLocal8Bit());
    for (int i = first + 1; i < argc; ++i) keep.push_back(QByteArray(argv[i]));
    std::vector<char *> list;
    for (QByteArray &b : keep) list.push_back(b.data());
    list.push_back(nullptr);
    std::fflush(stdout);
    std::fflush(stderr);
    ::execv(keep.front().constData(), list.data());
    complain(tr("restic couldn’t be started: %1").arg(QString::fromLocal8Bit(std::strerror(errno))));
    return NoRestic;
}

int status()
{
    QJsonObject s = readStatus();
    const Config c = readConfig();
    s.insert(QStringLiteral("ready"), c.ready);
    s.insert(QStringLiteral("enabled"), c.enabled);
    if (c.ready) {
        const QDateTime last = parseTime(s.value(QLatin1String("lastSuccess")).toString());
        s.insert(QStringLiteral("due"), isDue(last, c.every, QDateTime::currentDateTimeUtc()));
    }
    std::fputs(QJsonDocument(s).toJson(QJsonDocument::Indented).constData(), stdout);
    return Ok;
}
}   // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ferrix-backup"));
    const QString command = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();
    if (command == QLatin1String("run")) {
        const QStringList rest = app.arguments().mid(2);
        // --first: "Back up now" after a disk warning (the shell's notice, Hardware › Storage):
        // the most important folders first, each its own backup, then everything
        for (const QString &a : rest)
            if (a != QLatin1String("--now") && a != QLatin1String("--first")) {
                usage(stderr);
                return 2;
            }
        const bool first = rest.contains(QStringLiteral("--first"));
        return Runner(rest.contains(QStringLiteral("--now")) || first, first).exec();
    }
    if (command == QLatin1String("status")) return status();
    if (command == QLatin1String("init")) return init(app.arguments().mid(2));
    if (command == QLatin1String("restic")) return resticCommand(argc, argv, 2);
    if (command == QLatin1String("--help") || command == QLatin1String("-h")) {
        usage(stdout);
        return 0;
    }
    usage(stderr);
    return 2;
}
