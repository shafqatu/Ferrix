#pragma once
// PipeWire as it changes, for the whole shell: one `pw-dump -m` that stays
// running and prints the objects that change, in place of a pw-dump every 3 s
// (the camera and microphone lights), a wpctl every 5 s (the volume) and a
// pw-metadata every 10 s (the camera guard). Each of those was a PipeWire
// client coming and going, which WirePlumber looked at too.
//
// The objects are pw-dump's JSON. Only changes to nodes, links, devices and
// metadata count as a change: clients coming and going (a wpctl, an app
// starting) don't, so a reader that starts wpctl on a change doesn't call
// itself again.

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QTimer>

class QProcess;

class PipeWireWatch : public QObject
{
    Q_OBJECT
public:
    static PipeWireWatch *instance();
    /** Following PipeWire: pw-dump runs and its first picture is in. When not
     *  (no pw-dump, or PipeWire restarting), readers look for themselves. */
    bool live() const { return m_live; }
    /** Every object, as `pw-dump` lists them */
    QJsonArray objects() const;
    /** The metadata object with this metadata.name (an empty object if there's none) */
    QJsonObject metadata(const QString &name) const;

signals:
    /** Nodes, links, devices or metadata changed (several changes close together come as one) */
    void changed();
    void liveChanged();

private:
    explicit PipeWireWatch(QObject *parent);
    void start();
    void read();
    void take(const QByteArray &array, bool first);
    QJsonObject mergeMetadata(const QJsonObject &old, const QJsonObject &update);
    void rereadObject(int id);
    void setLive(bool live);

    QProcess *m_proc = nullptr;
    QByteArray m_buffer;
    bool m_first = true;          // the next array is the whole picture
    bool m_live = false;
    int m_restarts = 0;
    QHash<int, QJsonObject> m_objects;
    QTimer m_soon;                // changes close together come as one
};
