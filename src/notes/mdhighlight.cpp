#include "mdhighlight.h"

#include <QRegularExpression>
#include <QTextDocument>

namespace
{
// Block states: -1/0 ordinary text; inside a fenced block: 1 + (fence length << 2) + (tilde ? 2 : 0)
int fenceState(int length, bool tilde) { return 1 + (length << 2) + (tilde ? 2 : 0); }
}

MdHighlighter::MdHighlighter(QObject *parent) : QSyntaxHighlighter(parent) {}

void MdHighlighter::setDocument(QQuickTextDocument *doc)
{
    if (m_document == doc) return;
    m_document = doc;
    attach();
    emit documentChanged();
}

void MdHighlighter::setActive(bool on)
{
    if (m_active == on) return;
    m_active = on;
    attach();
    emit activeChanged();
}

void MdHighlighter::attach()
{
    QTextDocument *target = m_active && m_document ? m_document->textDocument() : nullptr;
    if (QSyntaxHighlighter::document() != target) QSyntaxHighlighter::setDocument(target);
}

#define COLOUR_SETTER(name, member) \
    void MdHighlighter::name(const QColor &c) \
    { \
        if (member == c) return; \
        member = c; \
        emit coloursChanged(); \
        if (QSyntaxHighlighter::document()) rehighlight(); \
    }
COLOUR_SETTER(setHeadingColor, m_heading)
COLOUR_SETTER(setMarkColor, m_mark)
COLOUR_SETTER(setCodeColor, m_code)
COLOUR_SETTER(setLinkColor, m_link)
COLOUR_SETTER(setQuoteColor, m_quote)
#undef COLOUR_SETTER

void MdHighlighter::highlightBlock(const QString &text)
{
    static const QRegularExpression fenceRe(QStringLiteral("^ {0,3}(`{3,}|~{3,})"));
    static const QRegularExpression headingRe(QStringLiteral("^ {0,3}(#{1,6})(\\s|$)"));
    static const QRegularExpression setextRe(QStringLiteral("^ {0,3}(=+|-{2,})\\s*$"));
    static const QRegularExpression quoteRe(QStringLiteral("^\\s{0,3}(>\\s?)+"));
    static const QRegularExpression listRe(QStringLiteral("^\\s*([-*+]|\\d{1,9}[.)])\\s+(\\[[ xX]\\]\\s)?"));
    static const QRegularExpression ruleRe(QStringLiteral("^ {0,3}([-*_])(\\s*\\1){2,}\\s*$"));
    static const QRegularExpression refRe(QStringLiteral("^ {0,3}\\[[^\\]]+\\]:\\s*\\S.*$"));
    static const QRegularExpression codeRe(QStringLiteral("(`+)(.+?)\\1"));
    static const QRegularExpression boldRe(QStringLiteral("(\\*\\*|__)(?=\\S)(.+?)(?<=\\S)\\1"));
    static const QRegularExpression italicRe(QStringLiteral("(?<![*\\w])\\*(?=[^\\s*])([^*]+?)(?<=\\S)\\*(?!\\*)|(?<![_\\w])_(?=\\S)([^_]+?)(?<=\\S)_(?![_\\w])"));
    static const QRegularExpression linkRe(QStringLiteral("!?\\[([^\\]\\n]*)\\](\\([^)\\n]*\\)|\\[[^\\]\\n]*\\])"));
    static const QRegularExpression autoRe(QStringLiteral("<https?://[^>\\s]+>|https?://[^\\s<>()]+"));
    static const QRegularExpression strikeRe(QStringLiteral("~~(?=\\S)(.+?)(?<=\\S)~~"));

    const int previous = previousBlockState();
    QTextCharFormat mark;
    mark.setForeground(m_mark);
    QTextCharFormat code;
    code.setForeground(m_code);

    // Inside a fenced block: all of it is code, until the fence closes
    if (previous > 0) {
        setFormat(0, int(text.size()), code);
        const int length = previous >> 2;
        const QChar ch = (previous & 2) ? QChar('~') : QChar('`');
        int sp = 0;
        while (sp < text.size() && text.at(sp) == ' ') ++sp;
        int k = sp;
        while (k < text.size() && text.at(k) == ch) ++k;
        const bool closes = sp <= 3 && k - sp >= length && text.mid(k).trimmed().isEmpty();
        if (closes) setFormat(0, int(text.size()), mark);
        setCurrentBlockState(closes ? 0 : previous);
        return;
    }
    const auto fence = fenceRe.match(text);
    if (fence.hasMatch()) {
        setFormat(0, int(text.size()), mark);
        setCurrentBlockState(fenceState(int(fence.capturedLength(1)), fence.captured(1).startsWith('~')));
        return;
    }
    setCurrentBlockState(0);

    const auto heading = headingRe.match(text);
    if (heading.hasMatch()) {
        QTextCharFormat h;
        h.setForeground(m_heading);
        h.setFontWeight(QFont::Bold);
        setFormat(0, int(text.size()), h);
        QTextCharFormat hm = h;
        hm.setForeground(m_mark);
        setFormat(int(heading.capturedStart(1)), int(heading.capturedLength(1)), hm);
        return;
    }
    if (ruleRe.match(text).hasMatch() || setextRe.match(text).hasMatch() || refRe.match(text).hasMatch()) {
        setFormat(0, int(text.size()), mark);
        return;
    }

    int from = 0;
    const auto quote = quoteRe.match(text);
    if (quote.hasMatch()) {
        QTextCharFormat q;
        q.setForeground(m_quote);
        q.setFontItalic(true);
        setFormat(0, int(text.size()), q);
        setFormat(0, int(quote.capturedLength()), mark);
        from = int(quote.capturedLength());
    }
    const auto list = listRe.match(text.mid(from));
    if (list.hasMatch()) {
        QTextCharFormat lm;
        lm.setForeground(m_heading);
        lm.setFontWeight(QFont::Bold);
        setFormat(from + int(list.capturedStart(1)), int(list.capturedLength(1)), lm);
        if (list.capturedLength(2) > 0) setFormat(from + int(list.capturedStart(2)), 3, lm);
    }

    // Inline: emphasis, links, then code (which wins over the others)
    for (auto it = boldRe.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        for (int i = int(m.capturedStart()); i < m.capturedEnd(); ++i) {
            QTextCharFormat f = format(i);
            f.setFontWeight(QFont::Bold);
            setFormat(i, 1, f);
        }
        setFormat(int(m.capturedStart()), 2, mark);
        setFormat(int(m.capturedEnd()) - 2, 2, mark);
    }
    for (auto it = italicRe.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        for (int i = int(m.capturedStart()); i < m.capturedEnd(); ++i) {
            QTextCharFormat f = format(i);
            f.setFontItalic(true);
            setFormat(i, 1, f);
        }
    }
    for (auto it = strikeRe.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        for (int i = int(m.capturedStart()); i < m.capturedEnd(); ++i) {
            QTextCharFormat f = format(i);
            f.setFontStrikeOut(true);
            setFormat(i, 1, f);
        }
    }
    QTextCharFormat link;
    link.setForeground(m_link);
    for (auto it = linkRe.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        setFormat(int(m.capturedStart()), int(m.capturedLength()), mark);
        setFormat(int(m.capturedStart(1)), int(m.capturedLength(1)), link);
    }
    for (auto it = autoRe.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        setFormat(int(m.capturedStart()), int(m.capturedLength()), link);
    }
    for (auto it = codeRe.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        setFormat(int(m.capturedStart()), int(m.capturedLength()), code);
    }
}
