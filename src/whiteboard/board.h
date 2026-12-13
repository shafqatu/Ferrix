#pragma once
// A whiteboard: its elements bottom to top, the pictures kept inside it,
// undo and redo, and its file. Boards save themselves (to Documents › Boards
// unless opened from elsewhere) a moment after every change, in Ferrix's own
// board file: JSON with the pictures inside, so a board opens the same on
// another computer. A PNG exported from a board can carry the board in a
// text chunk; opening that picture opens the board again.
#include "element.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace Wb
{
class Board : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Boards come from WhiteboardApp")
    Q_PROPERTY(QString name READ name NOTIFY nameChanged)
    Q_PROPERTY(QString path READ path NOTIFY pathChanged)
    Q_PROPERTY(QString saveState READ saveState NOTIFY saveStateChanged)   // new, edited, saving, saved, error
    Q_PROPERTY(QString saveError READ saveError NOTIFY saveStateChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY undoChanged)
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    Q_PROPERTY(QVariantList frames READ frames NOTIFY changed)              // [{id, name, order, number}]
    Q_PROPERTY(bool fromPicture READ fromPicture NOTIFY pathChanged)        // opened from a PNG that carried it

  public:
    struct Picture {
        QByteArray data;
        QString mime;
        QSize size;
        mutable QImage image;       // decoded on first use
        mutable QImage screen;      // at most 2048 px on the long side, for the screen
    };

    explicit Board(QObject *parent = nullptr);
    ~Board() override;

    static QString boardsFolder();          // ~/Documents/Boards
    static QString extension() { return QStringLiteral("fxboard"); }
    static QString pngKey() { return QStringLiteral("ferrix-board"); }

    QString name() const { return m_name; }
    QString path() const { return m_path; }
    QString saveState() const { return m_saveState; }
    QString saveError() const { return m_saveError; }
    bool fromPicture() const { return m_fromPicture; }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    int count() const { return int(m_elements.size()); }
    int revision() const { return m_revision; }
    QVariantList frames() const;
    bool isEmpty() const { return m_elements.isEmpty(); }

    // ---- elements ------------------------------------------------------------
    const QList<Element> &elements() const { return m_elements; }
    const Element *find(int id) const;
    int indexOf(int id) const;
    QList<int> ids() const;

    // Changes. Everything between begin() and commit() is one undo step;
    // a change made outside them is a step of its own.
    void begin();
    void commit();
    void cancel();                  // back to how it was at begin()
    bool changing() const { return m_depth > 0; }
    // Joins this step to the last one when that had the same key and was
    // moments ago (typing in the Mermaid editor is one undo step, not one per key)
    void mergeWithLast(const QString &key) { m_mergeKey = key; }

    int add(Element e, int index = -1);        // gives it an id, a seed and a revision; returns the id
    Element *edit(int id);                      // to change it (counts as a change)
    void remove(const QList<int> &ids);
    void setElements(const QList<Element> &list);
    void toFront(const QList<int> &ids);
    void toBack(const QList<int> &ids);
    void forward(const QList<int> &ids);
    void backward(const QList<int> &ids);
    // Lines and arrows follow the shapes they join, each end at its own spot;
    // called by commit() and while dragging. Ends joined to shapes that are
    // gone come loose; lines with wire jumps hop where they cross others.
    void refresh();
    int newGroupId();
    quint32 newSeed();

    // ---- pictures ------------------------------------------------------------
    QString addPicture(const QByteArray &data);     // "" when it isn't a picture
    QString addImage(const QImage &image);
    const Picture *picture(const QString &id) const;
    QImage pictureImage(const QString &id) const;
    QImage screenImage(const QString &id) const;
    QSize pictureSize(const QString &id) const;

    // ---- undo ---------------------------------------------------------------
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    void dropLastUndo();            // forget the step just taken (an empty text that went away)

    // ---- geometry -------------------------------------------------------------
    QRectF contentBounds(const QSet<int> &only = {}) const;   // drawn bounds, frames' labels included
    QList<int> frameContents(int frameId) const;              // what lies inside a frame
    QList<int> slides() const;                                 // frames in slide order
    QList<int> children(int id) const;                         // mind map
    QList<int> descendants(int id) const;
    int mindRoot(int id) const;
    int mindLevel(int id) const;
    void layoutMind(int anyId);                                // both sides of the root, laid out again
    QString labelOf(int id) const;                             // its words, or its kind

    // ---- the file ------------------------------------------------------------
    QByteArray toJson(const QSet<int> &only = {}, bool compact = true) const;
    bool fromJson(const QByteArray &json, QString *error);
    // A part of a board (copy and paste): elements with new ids, placed `offset` away
    QList<int> paste(const QByteArray &json, QPointF offset, QPointF *centreOut = nullptr);
    bool open(const QString &path, QString *error);
    Q_INVOKABLE bool save();
    Q_INVOKABLE bool rename(const QString &name);
    void startNew(const QString &name = QString());
    void setView(const QVariantMap &view) { m_view = view; }
    QVariantMap view() const { return m_view; }
    bool hasUnsavedChanges() const { return m_dirty; }
    // Only the open board saves itself (previews and tests don't)
    void setAutoSave(bool on) { m_autoSave = on; }
    // The board inside a PNG's text chunk (exported with "Keep the board inside")
    static QByteArray boardInPng(const QString &path);
    static QString uniquePath(const QString &folder, const QString &name, const QString &ext);

    // ---- templates -------------------------------------------------------------
    // Blank, flowchart, mindmap, taskboard, meeting; drawn in the style given
    void applyTemplate(const QString &name, const Element &style);

  signals:
    void changed();
    void nameChanged();
    void pathChanged();
    void saveStateChanged();
    void undoChanged();
    void loaded();                  // a different board (or undo) replaced the elements

  private:
    void touched();
    void reindex() const;
    void refreshJumps();
    void scheduleSave();
    void setSaveState(const QString &state, const QString &error = QString());
    void layoutSide(int id, bool right, qreal x, qreal centreY, int level);
    qreal subtreeHeight(int id, int level) const;
    void dropUnusedPictures();

    QList<Element> m_elements;
    mutable QHash<int, int> m_index;
    mutable bool m_indexStale = true;
    QHash<QString, Picture> m_pictures;
    QList<QList<Element>> m_undo, m_redo;
    QList<Element> m_before;
    QString m_mergeKey, m_lastMergeKey;
    QElapsedTimer m_mergeClock;
    int m_depth = 0;
    bool m_stepChanged = false;
    int m_nextId = 1;
    int m_nextGroup = 1;
    quint32 m_seedState = 0;
    quint64 m_rev = 0;
    int m_revision = 0;
    QString m_name, m_path, m_saveState = QStringLiteral("new"), m_saveError;
    bool m_dirty = false;
    bool m_fromPicture = false;
    bool m_autoSave = false;
    bool m_notifyPending = false;
    QVariantMap m_view;
    QTimer m_saveTimer;
};
}
