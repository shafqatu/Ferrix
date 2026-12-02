#include "updatesinfo.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>

UpdatesInfo::UpdatesInfo(QObject *parent) : QObject(parent) {}

QString UpdatesInfo::built() const
{
    // The image build writes os-release last
    const QFileInfo f(QStringLiteral("/usr/lib/os-release"));
    return f.exists() ? QLocale().toString(f.lastModified().date(), QStringLiteral("d MMMM yyyy")) : QString();
}

bool UpdatesInfo::encrypted() const
{
    // The device / is on, and whether it is a dm-crypt (LUKS) mapping
    QFile mounts(QStringLiteral("/proc/self/mountinfo"));
    if (!mounts.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
    QString majmin;
    while (!mounts.atEnd()) {
        const QStringList f = QString::fromUtf8(mounts.readLine()).split(' ');
        if (f.size() > 4 && f[4] == QLatin1String("/")) { majmin = f[2]; break; }
    }
    if (majmin.isEmpty()) return false;
    const QString dev = QFileInfo(QStringLiteral("/sys/dev/block/") + majmin).canonicalFilePath();
    // A partition of a mapping, or the mapping itself
    for (QString d = dev; d.startsWith(QLatin1String("/sys/devices")); d = QFileInfo(d).path()) {
        QFile uuid(d + QStringLiteral("/dm/uuid"));
        if (uuid.open(QIODevice::ReadOnly)) return uuid.readAll().startsWith("CRYPT-");
        // Or what it's made from (slaves): a LUKS volume under it
        const QDir slaves(d + QStringLiteral("/slaves"));
        for (const QString &s : slaves.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            QFile su(QStringLiteral("/sys/class/block/") + s + QStringLiteral("/dm/uuid"));
            if (su.open(QIODevice::ReadOnly) && su.readAll().startsWith("CRYPT-")) return true;
        }
    }
    return false;
}

void UpdatesInfo::prepareRecovery()
{
    if (m_busy) return;
    m_busy = true;
    m_error.clear();
    emit changed();
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus st) {
        m_busy = false;
        if (st == QProcess::NormalExit && code == 0) {
            emit recoveryReady();
        } else if (code == 126 || code == 127) {
            m_error = tr("Recovery mode needs an administrator’s password.");
        } else {
            const QStringList lines = QString::fromUtf8(p->readAllStandardError()).trimmed().split('\n');
            m_error = lines.isEmpty() || lines.last().isEmpty() ? tr("Recovery mode couldn’t be set up.") : lines.last();
        }
        p->deleteLater();
        emit changed();
    });
    p->start(QStringLiteral("pkexec"), {QStringLiteral("/usr/libexec/ferrix/ferrix-settings-helper"), QStringLiteral("recovery")});
}

void UpdatesInfo::restart()
{
    QProcess::startDetached(QStringLiteral("systemctl"), {QStringLiteral("reboot")});
}
