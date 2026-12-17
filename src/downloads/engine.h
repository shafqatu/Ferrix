#pragma once
// The download engine. Each file is fetched in pieces, each piece on its own
// connection, when the site allows ranges (HTTP 206): up to 8 per file and 3
// files at once by default. When a piece finishes, its connection takes over
// the second half of the piece with the most left ("work stealing"), so the
// connections stay busy to the end. A site that sends only whole files gets
// one connection.
//
// What has arrived is written straight into a hidden file next to where the
// download goes (folder/.name.<id>.part), and the pieces' progress is saved
// every few seconds, after the data itself is flushed to disk, so a restart
// or a power cut loses at most a few seconds. After a restart each piece asks
// for the rest of its bytes with If-Range, so a file that changed on its site
// starts over instead of being stitched from two versions.
#include <QDateTime>
#include <functional>
#include <QHash>
#include <QList>
#include <QNetworkCookie>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

#include "worker.h"

class DownloadSettings;
class Conditions;
class QNetworkAccessManager;

struct Piece
{
    qint64 start = 0;
    qint64 end = -1;      // exclusive; -1 while the size isn't known
    qint64 done = 0;
    Worker *worker = nullptr;
    int tries = 0;
    qint64 retryAt = 0;   // ms since epoch
    qint64 pos() const { return start + done; }
    qint64 left() const { return end < 0 ? -1 : end - pos(); }
    bool complete() const { return end >= 0 && pos() >= end; }
};

struct Download
{
    enum State { Queued, Active, Paused, Checking, Done, Failed, Mismatch, Removed };

    QString id;
    QUrl url;             // as given
    QUrl finalUrl;        // after redirects
    QString name;         // the file's name
    bool nameFixed = false;   // given by Firefox or the person: the site's name doesn't replace it
    QString folder;
    QString finalPath;    // once finished
    QString via;          // "you", "firefox", or an app's name
    QString page, referrer, mime;
    QByteArray userAgent;
    QList<QNetworkCookie> cookies;
    qint64 size = -1;
    bool ranges = false;
    bool probed = false;
    QByteArray etag, lastModified;
    QList<Piece> pieces;
    State state = Queued;
    QString error;
    QString sumAlgo, sumExpected, sumSource, sumResult;   // result: "match", "mismatch", "kept", ""
    QString sumActual;    // what the file that arrived hashes to, once checked
    bool sumLookupDone = false;
    QDateTime added, started, finished;
    bool startNow = false;     // goes outside the set hours
    bool anyway = false;       // goes on a metered network
    bool startedOver = false;  // the file changed on its site: began again
    int hostLimit = 0;         // connections the site took, once it refused more (0 = none seen)
    int failures = 0;          // in a row, without a byte arriving

    // Another app's download (an app in a Linux box, or a store app), as the
    // security service saw it being saved into Downloads (otherapps.h). That
    // app fetches it itself: Downloads lists it and checks its checksum, and
    // never fetches, pauses or carries it on.
    bool watched = false;
    QString watchKey;          // the file's device and inode, "dev:ino"
    QString appName, appIcon, appHome, appBadge, appHue, appKind;   // "Orbit Browser", its icon, "Debian apps box", "D", "#BE123C", "box" | "store"

    // Not saved
    int fd = -1;
    Worker *probe = nullptr;   // the first connection, until the size is known
    qint64 sampleDone = 0;
    double speed = 0;
    qint64 lastSave = 0;
    bool dirty = false;
    qint64 settleAt = 0;       // another app's file: looked at once its renames are over

    qint64 doneBytes() const;
    bool hasWork() const { return state == Queued || state == Active; }
    QString partPath() const;
    int workers() const;
};

class Engine : public QObject
{
    Q_OBJECT

  public:
    Engine(DownloadSettings *settings, Conditions *conditions, QObject *parent = nullptr);
    ~Engine() override;

    const QList<Download *> &downloads() const { return m_list; }
    Download *find(const QString &id) const;

    /** Load the saved list (call once, at start). */
    void load();
    /** True when there are downloads to carry on with (read without starting anything). */
    static bool hasUnfinishedWork();

    struct NewDownload
    {
        QUrl url;
        QString name;               // "" = from the site
        QString folder;             // "" = the setting
        QString via = QStringLiteral("you");   // "firefox", "browser:<Flatpak id>" (a Chrome-type browser's extension), an app's name
        QString viaName;            // for "browser:…": the browser's name ("Google Chrome")
        QString page, referrer, mime;
        QByteArray userAgent;
        QList<QNetworkCookie> cookies;
        qint64 size = -1;
        QString checksum;           // as pasted or found: "sha256:hex", a bare value...
        QString checksumSource;     // "page", "you"
        bool startNow = false;
        bool paused = false;
    };
    QString add(const NewDownload &n);

    /** Another app's big download, from the security service's note (otherapps.cpp). */
    struct OtherApp
    {
        QString event;      // "start" (being written, already big), "done" (written), "moved", "gone"
        QString path;       // the file now
        QString key;        // "dev:ino"
        qint64 size = -1;
        QString appName, appIcon, appHome, appBadge, appHue, appKind;
    };
    void otherApp(const OtherApp &o);
    /** The download whose file is (or was going to be) this one. */
    Download *findByFile(const QString &path) const;

    void pause(const QString &id);
    void resume(const QString &id);
    void pauseAll();
    void resumeAll();
    void startNow(const QString &id);        // outside the set hours, too
    void downloadAnyway();                   // on this metered network
    void retry(const QString &id);           // a failed one, or one whose checksum didn't match
    void remove(const QString &id, bool deleteFile);
    void keepAnyway(const QString &id);      // a file whose checksum didn't match
    void setChecksum(const QString &id, const QString &text);
    void clearFinished();

    /** Check links before adding them (the Add links sheet): emits inspected per link. */
    void inspect(const QStringList &urls);

    // Totals
    int activeCount() const;
    int waitingCount() const;
    double totalSpeed() const { return m_totalSpeed; }
    qint64 bytesLeft() const;
    double overallFraction() const;           // for the dock
    bool anyWork() const;
    /** Why a download that should be fetching isn't: "metered", "battery", "schedule", "slot", or "". */
    QString waitReason(const Download *d) const;
    /** Per-connection details of a download, for the details panel. */
    QVariantList lanes(const QString &id) const;
    /** The file in regions (for a row's bar): fraction done of each of n equal parts. */
    QList<double> regions(const Download *d, int n) const;

  signals:
    void changed();                       // the list or a state changed
    void ticked();                        // once a second while anything moves
    void inspected(const QVariantMap &result);
    void finishedOne(const QString &id);  // done, or checked
    void mismatch(const QString &id);
    void failedOne(const QString &id);
    void startedOver(const QString &id);

  private:
    void tick();
    void schedule();
    void startDownload(Download *d);
    void suspend(Download *d);            // stop its connections, keep its place
    void startProbe(Download *d);
    void ensureWorkers(Download *d);
    bool startPiece(Download *d, int index);
    Worker *takeWorker();
    void releaseWorker(Worker *w);
    void onHeaders(Download *d, Worker *w);
    void onReadable(Download *d, Worker *w);
    void onFinished(Download *d, Worker *w, QNetworkReply::NetworkError err, const QString &message);
    void pieceFailed(Download *d, int index, bool refused, const QString &message);
    void startOver(Download *d, bool siteChanged);
    void maybeComplete(Download *d);
    void finish(Download *d);
    void place(Download *d, const QString &result);
    void fail(Download *d, const QString &message);
    bool openPart(Download *d, bool truncate);
    void closePart(Download *d);
    void lookupChecksum(Download *d);
    void checkOther(Download *d);
    void hashThen(Download *d, const std::function<void(Download *, const QString &)> &then);
    void markOther(Download *d, const QString &result);
    void findChecksum(const QUrl &url, const QStringList &names, const QByteArray &userAgent,
                      const std::function<void(const QString &, const QString &, const QString &)> &done);
    void save(bool force = false);
    void markDirty(Download *d);
    qint64 grant(qint64 wanted);
    Worker::Context contextFor(const Download *d) const;
    QByteArray ifRange(const Download *d) const;
    int connectionsInUse() const;

    DownloadSettings *m_settings;
    Conditions *m_conditions;
    QList<Download *> m_list;
    QList<Worker *> m_idle;
    QHash<Worker *, Download *> m_owner;
    QTimer m_tick;
    QTimer m_refill;
    qint64 m_tokens = 0;
    QList<QPointer<Worker>> m_throttled;
    double m_totalSpeed = 0;
    bool m_anyway = false;      // Download anyway: until the network stops being metered
    QNetworkAccessManager *m_small = nullptr;   // checksum files and link checks
    bool m_loading = false;
};
