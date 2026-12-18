#pragma once
// SPDX-License-Identifier: GPL-3.0-or-later
// What names a packed folder in the small files programs keep (recent files,
// playlists, last folders): taken out, kept for the store, and put back where
// it was. JSON, lines of text, and recently-used.xbel.
#include <QByteArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QStringList>

namespace travel
{
class TextTraces
{
  public:
    /** The folders, whole paths ("/home/ana/Work"). */
    explicit TextTraces(const QStringList &folders);
    /** It is one of the folders, or in one; a path or a file: link. */
    bool mentions(const QString &text) const;
    /** It is in there somewhere (a line of text). */
    bool mentionsIn(const QByteArray &line) const;

    /** The document without them, `removed` gets them (empty when there were none: the text is as it was). */
    QByteArray fromJson(const QByteArray &text, QJsonObject *removed) const;
    QByteArray intoJson(const QByteArray &text, const QJsonObject &removed) const;
    QByteArray fromLines(const QByteArray &text, QByteArray *removed) const;
    QByteArray intoLines(const QByteArray &text, const QByteArray &removed) const;
    QByteArray fromXbel(const QByteArray &text, QByteArray *removed) const;
    QByteArray intoXbel(const QByteArray &text, const QByteArray &removed) const;

  private:
    bool mentionsDeep(const QJsonValue &v) const;
    QJsonValue strip(const QJsonValue &v, const QJsonArray &at, QJsonArray *removed) const;
    QStringList m_folders;
    QList<QByteArray> m_plain, m_links;
};
}
