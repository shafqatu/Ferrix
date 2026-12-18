// SPDX-License-Identifier: GPL-3.0-or-later
// The part of pictures.h that the desktop needs too: the pictures of a new code.
#include "pictures.h"

#include <QRandomGenerator>

#include <algorithm>

namespace friendpictures
{
bool known(const QString &id)
{
    return std::any_of(std::begin(kNames), std::end(kNames), [&](const Name &x) { return id == QLatin1String(x.id); });
}

QStringList three()
{
    QStringList out;
    for (int i = 0; i < 3; ++i) out << QString::fromLatin1(kNames[QRandomGenerator::system()->bounded(kCount)].id);
    return out;
}
}
