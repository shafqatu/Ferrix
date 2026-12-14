#pragma once
// The board open in Whiteboard, for AI apps (aitools.h): a local socket only
// this computer's account can reach (never the network). `Whiteboard --mcp`,
// started by the AI app, passes its calls in here; each is done as one undo
// step named for the app, and while it works the person sees a bot sign:
// the app's name at a pointer where it worked, a glow on what it changed, and
// "<App> is editing · Stop" (Main.qml). Stop refuses its calls until the person
// allows them again. An organization can turn it off (policy.h, AllowAI).
//
// On the socket, a line of JSON each way:
//   → {"id": 1, "client": "Claude", "tool": "add_part", "args": {…}}
//   ← {"id": 1, "result": {…}, "error": "…", "image": "<PNG in base64>"}
#include <QJsonObject>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QTimer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class QLocalServer;
class QLocalSocket;

namespace Wb
{
class Board;
class Canvas;

class AiBridge : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Whiteboard has one: WhiteboardApp.ai")
    Q_PROPERTY(bool allowed READ allowed NOTIFY stateChanged)        // the organization lets AI apps in
    Q_PROPERTY(bool listening READ listening NOTIFY stateChanged)
    Q_PROPERTY(bool stopped READ stopped NOTIFY stateChanged)        // the person pressed Stop
    Q_PROPERTY(bool editing READ editing NOTIFY activityChanged)     // an AI changed the board in the last few seconds
    Q_PROPERTY(QString client READ client NOTIFY activityChanged)    // its app: "Claude", "Codex"
    Q_PROPERTY(QString lastStep READ lastStep NOTIFY activityChanged) // "added a NAND gate"
    Q_PROPERTY(qreal x READ x NOTIFY activityChanged)                // where it last worked (board pixels)
    Q_PROPERTY(qreal y READ y NOTIFY activityChanged)
    Q_PROPERTY(int page READ page NOTIFY activityChanged)
    Q_PROPERTY(QVariantList glow READ glow NOTIFY activityChanged)   // ids it changed lately

  public:
    AiBridge(Board *board, QObject *parent = nullptr);
    ~AiBridge() override;
    static QString socketPath();

    void setCanvas(Canvas *c) { m_canvas = c; }
    void start();                       // listen (when allowed and no other Whiteboard already is)
    bool allowed() const;
    bool listening() const { return m_listening; }
    bool stopped() const { return m_stopped; }
    bool editing() const { return m_editing; }
    QString client() const { return m_client; }
    QString lastStep() const { return m_lastStep; }
    qreal x() const { return m_at.x(); }
    qreal y() const { return m_at.y(); }
    int page() const { return m_page; }
    QVariantList glow() const { return m_glow; }

    Q_INVOKABLE void stop();
    Q_INVOKABLE void allow();
    // A call as it comes over the socket (tests use it directly)
    QJsonObject handle(const QJsonObject &request);

  signals:
    void stateChanged();
    void activityChanged();
    void openRequested(const QString &path);     // open_board, for the app

  private:
    void readFrom(QLocalSocket *s);
    void worked(const QList<int> &ids, const QString &client, const QString &step);

    Board *m_board;
    QPointer<Canvas> m_canvas;
    QLocalServer *m_server = nullptr;
    bool m_listening = false, m_stopped = false, m_editing = false;
    QString m_client, m_lastStep;
    QPointF m_at;
    int m_page = 0;
    QVariantList m_glow;
    QTimer m_fade;
};
}
