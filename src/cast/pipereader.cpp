#include "pipereader.h"

#include <QTimer>

#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

PipeReader::PipeReader(int fd, QObject *parent)
    : QObject(parent)
    , m_fd(fd)
{
    fcntl(m_fd, F_SETFL, fcntl(m_fd, F_GETFL) | O_NONBLOCK);
    fcntl(m_fd, F_SETFD, FD_CLOEXEC);
    m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &PipeReader::readSome);
}

PipeReader::~PipeReader()
{
    if (m_fd >= 0) ::close(m_fd);
}

void PipeReader::pause()
{
    if (m_notifier) m_notifier->setEnabled(false);
}

void PipeReader::resume()
{
    if (m_notifier && m_fd >= 0) m_notifier->setEnabled(true);
}

void PipeReader::readSome()
{
    // A few reads per wake-up, then back to the event loop
    char buf[64 * 1024];
    for (int i = 0; i < 8 && m_fd >= 0 && m_notifier->isEnabled(); ++i) {
        const ssize_t n = ::read(m_fd, buf, sizeof buf);
        if (n > 0) {
            if (onData) onData(QByteArray(buf, qsizetype(n)));
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
        // 0: the writer closed its end; anything else: the pipe broke
        m_notifier->setEnabled(false);
        ::close(m_fd);
        m_fd = -1;
        emit finished();
        return;
    }
}

PipedProcess::PipedProcess(QObject *parent)
    : QObject(parent)
{
    m_process.setProcessChannelMode(QProcess::SeparateChannels);
    m_process.setStandardOutputFile(QProcess::nullDevice());
    connect(&m_process, &QProcess::readyReadStandardError, this, [this] {
        m_stderr += m_process.readAllStandardError();
        if (m_stderr.size() > 8192) m_stderr = m_stderr.right(8192);
    });
    connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_exited = true;
        m_exitCode = status == QProcess::NormalExit ? code : -1;
        maybeFinished();
    });
}

PipedProcess::~PipedProcess()
{
    stop();
}

bool PipedProcess::start(const QString &program, const QStringList &args, QString *error)
{
    int fds[2];
    if (pipe2(fds, O_CLOEXEC) != 0) {
        if (error) *error = QString::fromLocal8Bit(strerror(errno));
        return false;
    }
    const int writeEnd = fds[1];
    // In the child, after QProcess's own redirections: the pipe becomes
    // standard output (dup2 leaves the copy without close-on-exec)
    m_process.setChildProcessModifier([writeEnd] { ::dup2(writeEnd, 1); });
    m_process.start(program, args, QIODevice::ReadOnly);
    ::close(writeEnd);
    if (!m_process.waitForStarted(5000)) {
        ::close(fds[0]);
        if (error) *error = m_process.errorString();
        return false;
    }
    m_reader = new PipeReader(fds[0], this);
    connect(m_reader, &PipeReader::finished, this, [this] {
        m_drained = true;
        maybeFinished();
    });
    return true;
}

void PipedProcess::stop()
{
    if (m_process.state() == QProcess::NotRunning) return;
    m_process.terminate();
    if (!m_process.waitForFinished(1500)) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
}

void PipedProcess::maybeFinished()
{
    if (!m_exited || !m_drained) return;
    m_exited = false;   // once
    emit finished(m_exitCode, m_stderr);
}
