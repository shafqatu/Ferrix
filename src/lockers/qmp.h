#pragma once
// A small client for QEMU's control protocol (QMP) on a Unix socket: JSON
// lines, one command at a time per id, events, and an open file handed over
// with a command (SCM_RIGHTS; getfd and add-fd take it from there).
#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QString>

#include <functional>

class QSocketNotifier;

namespace lockers
{
class Qmp : public QObject
{
    Q_OBJECT
public:
    using Reply = std::function<void(const QJsonValue &ret, const QString &error)>;
    explicit Qmp(const QString &path, QObject *parent = nullptr);
    ~Qmp() override;

    // Connects and says hello (qmp_capabilities); ready() or failed()
    void open();
    bool isReady() const { return m_ready; }
    QString path() const { return m_path; }
    // fd >= 0: handed over with this command (the caller keeps its copy)
    void call(const QString &command, const QJsonObject &args = {}, Reply done = {}, int fd = -1);
    void close();

signals:
    void ready();
    void failed(const QString &why);
    void event(const QString &name, const QJsonObject &data);
    void closed();

private:
    void readSome();
    void handle(const QJsonObject &o);
    bool send(const QByteArray &line, int fd);

    QString m_path;
    int m_fd = -1;
    QSocketNotifier *m_notifier = nullptr;
    QByteArray m_buffer;
    bool m_ready = false;
    bool m_greeted = false;
    int m_next = 1;
    QHash<int, Reply> m_waiting;
};
}
