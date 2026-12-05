#pragma once
// The emoji picker, Super+. (canvas board TypingClipboardEmoji, steps
// "Emoji", "Kaomoji", "Symbols"; docs/design.md "Emoji picker"): emoji in
// Unicode's groups with their names, kaomoji in groups, and symbols
// (currency, arrows, maths, accented letters, punctuation) with their
// Unicode names; search by name, recent and often-used ones first, one skin
// tone picked once (pref emoji.tone, 0 none … 5 dark). The list is
// src/shell/emoji/emoji.json (made from Unicode's emoji-test.txt and
// UnicodeData.txt), built into the shell.
//
// What's picked is typed in through Fcitx (typing.h), so the clipboard is
// untouched; in a window with no text box it goes by the clipboard and
// Ctrl+V, and the copy that was there comes back a moment later.
#include <QHash>
#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;

class EmojiPicker : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Emoji)
    QML_SINGLETON
    Q_PROPERTY(bool open READ isOpen NOTIFY openChanged)
    // emoji, kaomoji, symbols
    Q_PROPERTY(QString tab READ tab WRITE setTab NOTIFY openChanged)
    // [{name, icon, items: [{e, n, tone}]}] for the tab (tones applied)
    Q_PROPERTY(QVariantList groups READ groups NOTIFY listChanged)
    // Used lately and often (emoji tab), tone applied
    Q_PROPERTY(QVariantList recent READ recent NOTIFY listChanged)
    Q_PROPERTY(int tone READ tone WRITE setTone NOTIFY listChanged)

public:
    explicit EmojiPicker(QObject *parent = nullptr);
    static EmojiPicker *instance();
    static EmojiPicker *create(QQmlEngine *, QJSEngine *);

    bool isOpen() const { return m_open; }
    QString tab() const { return m_tab; }
    void setTab(const QString &tab);
    QVariantList groups() const;
    QVariantList recent() const;
    int tone() const;
    void setTone(int tone);

    Q_INVOKABLE void toggle();
    Q_INVOKABLE void close();
    /** Up to 60 matches for the words typed, in this tab: [{e, n, tone}] */
    Q_INVOKABLE QVariantList search(const QString &words) const;
    /** Type it where the cursor is (and remember it as used) */
    Q_INVOKABLE void pick(const QString &text, const QString &name);
    Q_INVOKABLE void clearRecent();

signals:
    void openChanged();
    void listChanged();

private:
    void load();
    void loadRecent();
    void saveRecent();
    QString withTone(const QString &e, bool takesTone) const;

    bool m_open = false;
    QString m_tab = QStringLiteral("emoji");
    QHash<QString, QVariantList> m_data;     // tab -> groups as in the file
    QHash<QString, bool> m_takesTone;        // emoji that take a skin tone
    struct Used { QString text, name; int count = 0; qint64 last = 0; };
    QList<Used> m_used;
};
