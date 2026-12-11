#pragma once
// Colours in the text of a Markdown note while it's edited: headings in bold,
// *emphasis*, `code` and fenced blocks, links, list markers and quotes, in the
// theme's colours. Only the look of the text changes; the text itself doesn't.
#include <QColor>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickTextDocument>
#include <QSyntaxHighlighter>

class MdHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickTextDocument *document READ document WRITE setDocument NOTIFY documentChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(QColor headingColor MEMBER m_heading WRITE setHeadingColor NOTIFY coloursChanged)
    Q_PROPERTY(QColor markColor MEMBER m_mark WRITE setMarkColor NOTIFY coloursChanged)
    Q_PROPERTY(QColor codeColor MEMBER m_code WRITE setCodeColor NOTIFY coloursChanged)
    Q_PROPERTY(QColor linkColor MEMBER m_link WRITE setLinkColor NOTIFY coloursChanged)
    Q_PROPERTY(QColor quoteColor MEMBER m_quote WRITE setQuoteColor NOTIFY coloursChanged)

  public:
    explicit MdHighlighter(QObject *parent = nullptr);

    QQuickTextDocument *document() const { return m_document; }
    void setDocument(QQuickTextDocument *doc);
    bool active() const { return m_active; }
    void setActive(bool on);
    void setHeadingColor(const QColor &c);
    void setMarkColor(const QColor &c);
    void setCodeColor(const QColor &c);
    void setLinkColor(const QColor &c);
    void setQuoteColor(const QColor &c);

  signals:
    void documentChanged();
    void activeChanged();
    void coloursChanged();

  protected:
    void highlightBlock(const QString &text) override;

  private:
    void attach();
    QPointer<QQuickTextDocument> m_document;
    bool m_active = false;
    QColor m_heading = QColor("#1D4ED8"), m_mark = QColor("#64748B"), m_code = QColor("#B45309"),
           m_link = QColor("#2563EB"), m_quote = QColor("#475569");
};
