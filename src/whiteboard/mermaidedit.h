#pragma once
// The Mermaid editor (canvas boards WhiteboardMermaid and
// WhiteboardMermaidTemplates): the text of the diagram being edited, drawn
// again a moment after each change; the marks for mistakes and skipped lines;
// the colours of the text; the templates; and Mermaid files from the computer.
#include "canvas.h"
#include "mermaid.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QQuickTextDocument>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace Wb
{
// Colours Mermaid text the way the editor shows it: kinds and words Mermaid
// knows, directions, arrows, labels, names, punctuation and comments
class MermaidHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
  public:
    explicit MermaidHighlighter(QTextDocument *doc);
    void setColours(const QVariantMap &colours);

  protected:
    void highlightBlock(const QString &text) override;

  private:
    QTextCharFormat m_kw, m_dir, m_arrow, m_label, m_id, m_punct, m_comment;
};

class MermaidEditor : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(Wb::Canvas *canvas READ canvas WRITE setCanvas NOTIFY canvasChanged)
    Q_PROPERTY(int diagramId READ diagramId NOTIFY diagramChanged)
    Q_PROPERTY(QString text READ text NOTIFY textChanged)              // as the board has it (load it into the editor)
    Q_PROPERTY(QString name READ name NOTIFY stateChanged)             // its title, or its kind
    Q_PROPERTY(QString kindName READ kindName NOTIFY stateChanged)
    Q_PROPERTY(int errorCount READ errorCount NOTIFY stateChanged)
    Q_PROPERTY(int warningCount READ warningCount NOTIFY stateChanged)
    Q_PROPERTY(int firstErrorLine READ firstErrorLine NOTIFY stateChanged)
    Q_PROPERTY(QString summary READ summary NOTIFY stateChanged)       // "7 shapes · 7 arrows"
    Q_PROPERTY(QVariantList marks READ marks NOTIFY stateChanged)      // [{line, error, column, length, message}]
    Q_PROPERTY(QVariantMap colours READ colours WRITE setColours NOTIFY coloursChanged)

  public:
    explicit MermaidEditor(QObject *parent = nullptr);

    Canvas *canvas() const { return m_canvas; }
    void setCanvas(Canvas *c);
    int diagramId() const { return m_id; }
    QString text() const { return m_text; }
    QString name() const;
    QString kindName() const { return m_kindName; }
    int errorCount() const { return m_errors; }
    int warningCount() const { return m_warnings; }
    int firstErrorLine() const { return m_firstError; }
    QString summary() const { return m_summary; }
    QVariantList marks() const { return m_marks; }
    QVariantMap colours() const { return m_colours; }
    void setColours(const QVariantMap &c);

    Q_INVOKABLE void open(int diagramId);
    Q_INVOKABLE void close();
    Q_INVOKABLE void typed(const QString &text);          // the editor's text changed: drawn again in a moment
    Q_INVOKABLE void flush();                             // drawn now (closing, switching)
    // The editor's text document: coloured; positions of lines and columns in it
    Q_INVOKABLE void attach(QQuickTextDocument *doc);
    Q_INVOKABLE int positionOf(QQuickTextDocument *doc, int line, int column) const;
    Q_INVOKABLE QVariantList lineColumnOf(QQuickTextDocument *doc, int position) const;   // [line, column], 1-based line
    // Suggestions at the caret: {from, to, context, items: [{label, insert, caret, detail, kind}]}
    Q_INVOKABLE QVariantMap complete(const QString &text, int position, bool forced = false) const;

    // Templates and checks (the gallery and its preview)
    Q_INVOKABLE QVariantList templates() const;           // [{id, name, group, description, text}]
    Q_INVOKABLE QVariantMap check(const QString &text) const;   // {ok, kind, kindName, summary, errors, warnings, marks, title}
    Q_INVOKABLE bool looksLikeMermaid(const QString &text) const { return Mermaid::looksLikeMermaid(text); }
    // A .mmd file (or Markdown: one diagram per mermaid block) onto the board,
    // centred at x, y (item pixels; -1: the middle). Returns how many diagrams.
    Q_INVOKABLE int openFile(const QString &pathOrUrl, qreal x = -1, qreal y = -1);
    Q_INVOKABLE static bool isMermaidFile(const QString &pathOrUrl);
    Q_INVOKABLE QVariantList mermaidFiles() const;        // [{path, name, folder, when}] newest first

  signals:
    void canvasChanged();
    void diagramChanged();
    void textChanged();
    void stateChanged();
    void coloursChanged();

  private:
    void boardChanged();
    void analyse(const QString &text);

    QPointer<Canvas> m_canvas;
    QPointer<Board> m_board;
    int m_id = 0;
    QString m_text;          // what the board has
    QString m_pending;       // typed, not drawn yet
    bool m_hasPending = false;
    QTimer m_timer;
    QString m_kindName, m_summary;
    int m_errors = 0, m_warnings = 0, m_firstError = 0;
    QVariantList m_marks;
    QVariantMap m_colours;
    QList<QPointer<MermaidHighlighter>> m_highlighters;
};

// A wavy line under a mistake (Qt Quick's text draws only straight underlines)
class WaveLine : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY changed)
  public:
    explicit WaveLine(QQuickItem *parent = nullptr);
    void paint(QPainter *p) override;
  signals:
    void changed();
  private:
    QColor m_color = QColor(0xDC, 0x26, 0x26);
};
}
