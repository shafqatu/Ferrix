// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The 256 pictures, for the windows (../pictures.h). In QML: "Pictures", and
// the drawings at image://friendpicture/<id>/<fill>/<light>/<line> (rrggbb).
#include "pictures.h"

#include <QObject>
#include <QtQml/qqmlregistration.h>

class PictureNames : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Pictures)
    QML_SINGLETON

public:
    using QObject::QObject;
    Q_INVOKABLE QString name(const QString &id) const { return friendpictures::name(id); }
    Q_INVOKABLE QString hue(const QString &id) const { return friendpictures::hue(id); }        // "#0F766E"
    Q_INVOKABLE QString spoken(const QString &number) const { return friendpictures::spoken(number.toInt()); }   // "forty-two" or ""
    Q_INVOKABLE QStringList matching(const QString &typed) const { return friendpictures::matching(typed); }     // ids; "" → all
    Q_INVOKABLE QString exactly(const QString &typed) const { return friendpictures::exactly(typed); }           // an id or ""
};
