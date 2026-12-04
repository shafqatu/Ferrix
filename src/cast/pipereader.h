#pragma once
// Reads a pipe without letting it run ahead of the reader: chunks come out
// through onData, and pause() stops reading, so the pipe fills and the writer
// (ffmpeg, the mirror) waits instead of this process piling up video in
// memory. Also starts a program with its standard output on such a pipe.
#include <QByteArray>
#include <QObject>
#include <QProcess>
#include <QSocketNotifier>

#include <functional>

class PipeReader : public QObject
{
    Q_OBJECT

  public:
    /** Takes the descriptor (closes it when done). */
    explicit PipeReader(int fd, QObject *parent = nullptr);
    ~PipeReader() override;
    void pause();
    void resume();
    bool atEnd() const { return m_fd < 0; }

    std::function<void(const QByteArray &)> onData;

  signals:
    void finished();   // end of file or an error

  private:
    void readSome();
    int m_fd;
    QSocketNotifier *m_notifier = nullptr;
};

/**
 * A program whose standard output is a PipeReader. stderr is kept (the last
 * 8 KB) for the log. Killed when destroyed.
 */
class PipedProcess : public QObject
{
    Q_OBJECT

  public:
    explicit PipedProcess(QObject *parent = nullptr);
    ~PipedProcess() override;
    bool start(const QString &program, const QStringList &args, QString *error = nullptr);
    PipeReader *output() const { return m_reader; }
    QProcess *process() { return &m_process; }
    QByteArray errors() const { return m_stderr; }
    void stop();

  signals:
    /** The program ended and its output is read to the end. */
    void finished(int exitCode, const QByteArray &errors);

  private:
    void maybeFinished();
    QProcess m_process;
    PipeReader *m_reader = nullptr;
    QByteArray m_stderr;
    bool m_exited = false, m_drained = false;
    int m_exitCode = -1;
};
