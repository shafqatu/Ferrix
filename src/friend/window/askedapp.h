// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The window "Get help from a friend", for the one who is helped. The desktop
// started it (ferrix-friend --asked) and holds everything: this shows what the
// desktop says (one JSON object a line on a private socket: src/shell/friend.*)
// and passes on what was clicked. In QML: the singleton "Asked".
#include <QElapsedTimer>
#include <QObject>
#include <QSocketNotifier>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class AskedApp : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Asked)
    QML_SINGLETON
    // ask: how did this start?   stop: put the phone down   how: how the two of you meet
    // making: a code is on its way   code   door: the friend is there   after: they've gone
    // trouble: it didn't work (why)   live: the friend is in; the window is away meanwhile
    Q_PROPERTY(QString page READ page NOTIFY changed)
    Q_PROPERTY(bool shown READ shown NOTIFY changed)
    Q_PROPERTY(QString me READ me NOTIFY changed)                 // "Anna"
    Q_PROPERTY(QString friendName READ friendName NOTIFY changed) // "Sam" once they're at the door
    // ---- code ----
    Q_PROPERTY(QString number READ number NOTIFY changed)         // "42"
    Q_PROPERTY(QStringList pictures READ pictures NOTIFY changed) // three ids
    Q_PROPERTY(int left READ left NOTIFY leftChanged)             // seconds
    Q_PROPERTY(int total READ total NOTIFY changed)               // 600
    Q_PROPERTY(bool far READ far NOTIFY changed)                  // it works from another home too
    Q_PROPERTY(bool near READ near NOTIFY changed)                // it works on this network
    Q_PROPERTY(QString farWhy READ farWhy NOTIFY changed)         // if not far: off | refused | unreachable
    // ---- door ----
    // [{id: 12, title: "Letter to the school", app: "Ferrix Office", icon: "…", thumb: "file:///….png" or ""}]
    Q_PROPERTY(QVariantList windows READ windows NOTIFY changed)
    // ---- trouble: wrong | expired | blocked | lost | refused | unreachable | off | rubbish | setup | crashed ----
    Q_PROPERTY(QString why READ why NOTIFY changed)
    // ---- after: {id, name, start, end (seconds since 1970), minutes, used (minutes), changes, files,
    //   spans: [{kind: "point"|"use"|"pause", from, to}]  (0…1 of the visit, in order, without gaps)
    //   marks: [{at (0…1), text}]   rows: [{n, at: "15:04", who: "me"|"friend", text, note, changed, back: can be
    //   changed back, wasBack: has been}]} ----
    Q_PROPERTY(QVariantMap after READ after NOTIFY changed)

public:
    explicit AskedApp(QObject *parent = nullptr);
    ~AskedApp() override;
    static void setSample(const QString &sample) { s_sample = sample; }
    static bool takeSocket();   // the desktop's socket, from the environment; false: not started by it

    QString page() const { return m_page.isEmpty() ? m_state.value(QStringLiteral("page")).toString() : m_page; }
    bool shown() const { return page() != QLatin1String("live"); }
    QString me() const { return m_state.value(QStringLiteral("me")).toString(); }
    QString friendName() const { return m_state.value(QStringLiteral("friend")).toString(); }
    QString number() const { return m_state.value(QStringLiteral("number")).toString(); }
    QStringList pictures() const { return m_state.value(QStringLiteral("pictures")).toStringList(); }
    int left() const { return m_left; }
    int total() const { return qMax(1, m_state.value(QStringLiteral("total"), 600).toInt()); }
    bool far() const { return m_state.value(QStringLiteral("far")).toBool(); }
    bool near() const { return m_state.value(QStringLiteral("near")).toBool(); }
    QString farWhy() const { return m_state.value(QStringLiteral("farWhy")).toString(); }
    QVariantList windows() const { return m_state.value(QStringLiteral("windows")).toList(); }
    QString why() const { return m_state.value(QStringLiteral("trouble")).toString(); }
    QVariantMap after() const { return m_state.value(QStringLiteral("after")).toMap(); }

    Q_INVOKABLE void show(const QString &page);     // ask, stop, how ("" goes back to what the desktop says)
    Q_INVOKABLE void makeCode();
    Q_INVOKABLE void newCode();
    Q_INVOKABLE void copyWords();                   // the code, as words
    Q_INVOKABLE void letIn(const QString &may, bool oneWindow, int window);   // may: see | point | use
    Q_INVOKABLE void sendAway();
    Q_INVOKABLE void lookForWindows();              // fills "windows"
    Q_INVOKABLE void putBack(int row);              // "Change back"
    Q_INVOKABLE void openSecurity();
    Q_INVOKABLE void openSharing();                 // Control Panel › Sharing
    Q_INVOKABLE void openNetwork();                 // Control Panel › Network
    Q_INVOKABLE void helpAFriend();                 // the other window instead
    Q_INVOKABLE void cancel();                      // and closes the window
    Q_INVOKABLE void close();                       // the window's X, Esc, Done

signals:
    void changed();
    void leftChanged();
    void toast(const QString &words);

private:
    void send(const QVariantMap &what);
    void read();
    void sample();
    QVariantMap m_state;
    QString m_page;             // a page of the window's own, over what the desktop says
    int m_left = 0;
    qint64 m_leftAtStart = 0;
    QElapsedTimer m_since;
    QTimer m_tick;
    QByteArray m_in;
    QSocketNotifier *m_heard = nullptr;
    static int s_fd;
    static QString s_sample;
};
