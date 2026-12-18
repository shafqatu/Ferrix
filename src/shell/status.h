#pragma once
// What the top bar's activity meters and privacy capsule show.
//
// ActivityMonitor: processor, graphics, memory and swap use, sampled every two
// seconds while some meter is on screen, with a short history for the graphs.
// Graphics is read where the driver reports it (amdgpu's busy percent, the
// idle residency of i915 and xe); elsewhere it is -1 and the meter stays hidden.
//
// PrivacyMonitor: whether a camera or a microphone is in use, and by which
// programs. Cameras: open /dev/video* handles of this user's processes, and
// PipeWire video capture streams. Microphones: PipeWire audio capture streams
// that are running. A screen share (the red sharing light says that) is
// neither; a recording of the sound apps play (fed by a speaker's monitor)
// counts as "sound", which the top bar names as the computer's sound. Polled every three seconds;
// nothing leaves the computer.
#include <QElapsedTimer>
#include <QJsonArray>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

class QProcess;

class ActivityMonitor : public QObject
{
    Q_OBJECT
public:
    explicit ActivityMonitor(QObject *parent = nullptr);
    void setRunning(bool on);
    bool running() const { return m_timer.isActive(); }
    void setPace(int ms) { if (m_timer.interval() != ms) m_timer.setInterval(ms); }   // slower on battery
    /** {cpu, gpu, mem, swap: percent or -1 when there is none; memText, swapText;
     *  cpuHist, gpuHist, memHist, swapHist: the last 16 samples, oldest first;
     *  net: percent of the recent peak, netDown, netUp: bytes a second, netText, netShort, netHist} */
    QVariantMap values() const { return m_values; }
signals:
    void changed();
private:
    void sample();
    void findGpu();
    QTimer m_timer;
    quint64 m_prevTotal = 0, m_prevIdle = 0;
    QString m_gpuBusyPath, m_gpuIdlePath;
    qint64 m_prevGpuIdleMs = -1;
    QElapsedTimer m_gpuClock;
    QList<int> m_hist[5];
    // Network: bytes in and out over every interface but loopback, and the
    // recent rates (the meter's scale is the busiest of the last 16 samples)
    quint64 m_prevRx = 0, m_prevTx = 0;
    QElapsedTimer m_netClock;
    QList<double> m_netRates;
    QVariantMap m_values;
};

class PrivacyMonitor : public QObject
{
    Q_OBJECT
public:
    explicit PrivacyMonitor(QObject *parent = nullptr);
    /** {camera, mic, sound: bool; cameraBy, micBy, soundBy: program names (process or PipeWire application names)}
     *  sound: what the speakers play is being recorded (a capture stream fed by a speaker's monitor) */
    QVariantMap values() const { return m_values; }
signals:
    void changed();
private:
    void sample();                    // only when PipeWire or the cameras can't be followed: every 3 s
    void followMode();
    void watchCameras();
    QStringList cameraHolders() const;
    void finish(const QStringList &cameraProcs, const QJsonArray &pipewire);
    QTimer m_timer, m_scanSoon;
    QProcess *m_dump = nullptr;
    QVariantMap m_values;
    QStringList m_cameraProcs;        // this user's programs holding /dev/video*
    int m_inotify = -1;               // /dev and the cameras in it
};
