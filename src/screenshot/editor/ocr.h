#pragma once
// Reading the text in a picture with Tesseract, on this computer only.
// recognize() works on a worker thread and answers with done(lines), each
// line { text, x, y, w, h, conf, words: [{ text, x, y, w, h, conf }] } in the
// picture's pixels, top to bottom in reading order.
#include <QImage>
#include <QObject>
#include <QStringList>
#include <QThreadPool>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>
#include <atomic>
#include <memory>

class Ocr : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

  public:
    explicit Ocr(QObject *parent = nullptr);
    ~Ocr() override;

    bool busy() const { return m_busy; }
    QString error() const { return m_error; }

    // A newer request replaces one still running (its answer is dropped)
    Q_INVOKABLE void recognize(const QImage &image, QString lang = QStringLiteral("eng"));
    Q_INVOKABLE void recognizeFile(const QString &path, const QString &lang = QStringLiteral("eng"));
    Q_INVOKABLE void cancel();

    // Installed languages ("eng", "deu", …) and their names in English
    Q_INVOKABLE static QStringList languages();
    Q_INVOKABLE static QString languageName(const QString &code);
    // The lines as one text, as Copy all gives it
    Q_INVOKABLE static QString joinLines(const QVariantList &lines, int from = 0, int to = -1);

    // The work itself, blocking (tests, and C++ callers on their own thread)
    static QVariantList recognizeNow(const QImage &image, const QString &lang, QString *error,
                                     const std::atomic_bool *cancelled = nullptr);

  signals:
    void done(QVariantList lines);
    void failed(QString message);
    void busyChanged();
    void errorChanged();

  private:
    void setBusy(bool on);
    QThreadPool m_pool;
    int m_job = 0;
    std::shared_ptr<std::atomic_bool> m_cancel;
    bool m_busy = false;
    QString m_error;
};
