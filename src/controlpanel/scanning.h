#pragma once
// Control Panel › Printers & Scanners › Scan: scanning through SANE's
// scanimage (sane-utils). sane-airscan finds network scanners that need no
// driver (eSCL, WSD) by their announcements; scanners plugged in by USB that
// ipp-usb serves on localhost:60000–60009 can't be announced, so they're
// written into a private airscan.conf (SANE_CONFIG_DIR, this app's scanimage
// only). A 75 dpi preview first, which the page shows in colour, grey or
// black and white without scanning again; then the scan, into Documents as a
// PDF (QPdfWriter, every page from the feeder in one file), PNG or JPEG.
// scanimage runs as its own process, saving runs off the UI thread.
#include <QObject>
#include <QPair>
#include <QPointer>
#include <QQmlEngine>
#include <QVariantList>
#include <QVariantMap>

#include <functional>
#include <memory>

class QNetworkAccessManager;
class QProcess;
class QTemporaryDir;

class Scanning : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Scanning)
    QML_SINGLETON
    // [{device, name, label, network}]
    Q_PROPERTY(QVariantList scanners READ scanners NOTIFY changed)
    Q_PROPERTY(bool listed READ listed NOTIFY changed)            // looked at least once
    Q_PROPERTY(QString device READ device NOTIFY changed)
    // The chosen scanner's choices: {glass, feeder, dpis [150, 300, 600 as it has them], width, height (mm)}; {} until known
    Q_PROPERTY(QVariantMap options READ options NOTIFY changed)
    // "" (ready), listing, opening, previewing, scanning, saving
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(bool trouble READ trouble NOTIFY changed)          // the scanner didn't answer the last time
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)   // of this page, 0–1; -1 not known
    Q_PROPERTY(int page READ page NOTIFY progressChanged)              // the page being scanned
    Q_PROPERTY(QString preview READ preview NOTIFY previewChanged)     // file URL; "" before the first
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    explicit Scanning(QObject *parent = nullptr);
    ~Scanning() override;

    QVariantList scanners() const { return m_scanners; }
    bool listed() const { return m_listed; }
    QString device() const { return m_device; }
    QVariantMap options() const { return m_options; }
    QString state() const { return m_state; }
    bool trouble() const { return m_trouble; }
    double progress() const { return m_progress; }
    int page() const { return m_page; }
    QString preview() const { return m_preview; }
    QString error() const { return m_error; }

    // Look for scanners (again)
    Q_INVOKABLE void list();
    Q_INVOKABLE void choose(const QString &device);
    // Choose the scanner with this name once it's found (a scanner Printers & Scanners found on the network)
    Q_INVOKABLE void pick(const QString &hint);
    // colours: colour | grey | bw
    Q_INVOKABLE void runPreview(const QString &colours);
    // The preview in other colours, without scanning again
    Q_INVOKABLE void showAs(const QString &colours);
    // {source: glass|feeder, colours, dpi, format: pdf|png|jpeg, crop: {x, y, w, h} as parts of the page (glass only)}
    Q_INVOKABLE void scan(const QVariantMap &how);
    Q_INVOKABLE void cancel();
    // The name the next scan will have in Documents ("Scan 1 Dec 2026 19.30.pdf")
    Q_INVOKABLE QString fileName(const QString &format) const;
    // Open a saved scan in its app; "" or why not
    Q_INVOKABLE QString open(const QString &path) const;
    Q_INVOKABLE void clearError();

signals:
    void changed();
    void progressChanged();
    void previewChanged();
    void opened();                                   // the chosen scanner's choices are known
    void saved(const QString &path, int pages);

private:
    using Finished = std::function<void(int code, const QString &out, const QString &err)>;
    void run(const QStringList &args, int timeoutMs, const Finished &then);
    void readProgress(const QByteArray &bytes);
    void setState(const QString &state);
    void fail(int code, const QString &err, const QString &fallback);
    void findUsbScanners();
    void writeUsbConfig();
    void listDevices();
    void readOptions();
    bool parseOptions(const QString &out);
    void resetOptions();
    bool ensureTmp();
    QString uniqueBase(const QString &format, bool manyFiles) const;
    void save(const QStringList &pages, const QString &dir, const QString &format, const QString &colours, int dpi);

    QVariantList m_scanners;
    QVariantMap m_options;
    QString m_device, m_state, m_error, m_preview, m_previewBase, m_shown, m_hint, m_saneDir, m_stderr;
    // The scanner's own names for its choices
    QString m_glassSource, m_feederSource, m_colourMode, m_greyMode, m_bwMode;
    QList<int> m_dpis;
    int m_previewDpi = 0;
    double m_width = 0, m_height = 0;
    bool m_listed = false, m_trouble = false, m_cancelled = false;
    double m_progress = -1;
    int m_page = 0, m_serial = 0, m_probes = 0;
    QList<QPair<int, QString>> m_usb;             // ipp-usb ports with a scanner, and its model
    QPointer<QProcess> m_proc;
    QNetworkAccessManager *m_net = nullptr;
    std::unique_ptr<QTemporaryDir> m_tmp;
};
