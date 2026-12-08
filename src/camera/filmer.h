#pragma once
// Films: WebM with VP9 picture (libvpx, real-time) and Opus sound (48 kHz
// stereo, 128 kbit/s), or AV1 (SVT-AV1, else libaom) as the option. No MP4
// or H.264 (patent fees). Written by FFmpeg's libraries on a thread of its
// own: pictures and sound wait in a short queue; when the computer can't keep
// up, pictures are left out rather than the film falling behind.
//
// Times come from when each picture arrived (microseconds, a steady clock),
// so a camera that slows down in the dark still makes a film that plays at
// the right speed. Pausing leaves the paused time out.
#include <QImage>
#include <QObject>
#include <QString>

#include <memory>

namespace Cam
{
struct FilmSettings
{
    QString path;
    QString codec = QStringLiteral("vp9");   // vp9 | av1
    int maxHeight = 1080;                    // 1080, 720, 480
    bool sound = true;
};

class Filmer : public QObject
{
    Q_OBJECT

  public:
    explicit Filmer(QObject *parent = nullptr);
    ~Filmer() override;

    // Opens the file; the first picture decides the size (no larger than maxHeight)
    bool start(const FilmSettings &settings, QString *error);
    // Any thread: a picture (its arrival time) and sound (stereo, interleaved, 48 kHz)
    void addPicture(const QImage &picture, qint64 usec);
    void addSound(const float *samples, int frames);
    void setPaused(bool paused);
    // Finishes the file; returns its length in seconds (0 when it failed)
    double stop(QString *error = nullptr);
    bool running() const;
    // Bytes written so far and seconds filmed (any thread)
    qint64 bytes() const;
    double seconds() const;
    // The first picture (for the film's poster)
    QImage poster() const;

    // Which encoders this FFmpeg has: "vp9", "av1"
    static QStringList codecs();

  public:
    struct Impl;

  private:
    std::unique_ptr<Impl> d;
};
}
