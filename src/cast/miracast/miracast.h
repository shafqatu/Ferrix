#pragma once
// One Miracast cast: by Wi-Fi Direct (iwd links us to the display, which then
// calls our RTSP server on the direct link) or over the network (MS-MICE:
// we knock on the display's port 7250 with SOURCE_READY, and it calls our
// RTSP server over the local network). Either way the WFD source (wfd.h)
// agrees the size and sound with the display, says what picture it wants,
// and sends it as it comes.
//
// Phases: connecting → pin (the display shows a number to type) →
// negotiating → wants-picture (the shell starts the mirror) → playing → ended.
#include "discovery.h"
#include "wfd.h"

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QTcpSocket>
#include <QTimer>

class PipeReader;
class Door;
class P2P;

class MiracastSession : public QObject
{
    Q_OBJECT

  public:
    /** screen.kind "miracast" (screen.id names the iwd peer) or "mice". */
    MiracastSession(const Screen &screen, const QString &id, P2P *p2p, const QString &what, const QString &title, QObject *parent = nullptr);
    ~MiracastSession() override;
    QString id() const { return m_id; }
    const Screen &screen() const { return m_screen; }
    bool isEnded() const { return m_phase == QLatin1String("ended"); }
    void start(const QString &pin);
    /** The number the display shows (after phase "pin"). */
    void setPin(const QString &pin);
    /** The picture, as the session wanted it (MPEG-TS). Takes fd. */
    void givePicture(int fd);
    /** The same from a reader made here (tests). */
    void givePicture(PipeReader *reader);
    void stop(const QString &why = QString());
    QJsonObject status() const;

  signals:
    void changed();
    void ended(const QString &why);

  private:
    void linkUp(const QHostAddress &local, const QHostAddress &peer, const QString &interface);
    void sendMice(quint8 command);
    void setPhase(const QString &phase);
    void fail(const QString &why);

    QString m_id;
    Screen m_screen;
    P2P *m_p2p;
    QString m_what, m_title, m_phase = QStringLiteral("connecting"), m_why;
    qint64 m_since;
    wfd::Source *m_source = nullptr;
    Door *m_door = nullptr;
    QTcpSocket m_mice;
    QByteArray m_sourceId;
    QTimer m_linkWait;
    bool m_pinTried = false;
};
