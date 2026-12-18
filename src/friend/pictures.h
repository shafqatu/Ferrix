// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The 256 pictures a code is made of, beside its number (CONTRACT.md, "The
// code"): their ids, their names in the person's language, finding one by what
// was typed, and drawing them.
#include <QString>
#include <QStringList>
#include <QtQml/qqmlregistration.h>
#include <QQuickImageProvider>

namespace friendpictures
{
constexpr int kCount = 256;
struct Name {
    const char *id;
    const char *english;
};
extern const Name kNames[kCount];   // picturenames.cpp

/** A picture's name in the person's language; "" if there's no such picture. */
QString name(const QString &id);
bool known(const QString &id);
/** Three pictures from the system's random numbers (one may come twice). */
QStringList three();
/** The pictures whose name, in the person's language or in English, begins with
 *  (first) or contains what was typed; all of them, by name, for "". */
QStringList matching(const QString &typed);
/** The one picture that was typed in full, or "". */
QString exactly(const QString &typed);
/** "42 teapot lantern anchor", in any order of languages: {number, id, id, id}, or {}. */
QStringList code(const QString &words);
/** A number in words ("forty-two"), or "" where the language has none. */
QString spoken(int number);
/** What "Copy as words" gives: in the person's language, and in English after it where that's another. */
QString words(const QString &number, const QStringList &ids);

// image://friendpicture/<id>/<fill>/<light>/<line>, colours as rrggbb
class Provider : public QQuickImageProvider
{
public:
    Provider() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};
/** The hue a picture is drawn in, "#RRGGBB". */
QString hue(const QString &id);
}
