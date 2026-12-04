#pragma once
// An app's walls in plain words, from the permissions Flathub lists for it
// (the [Context] and bus policy of its Flatpak metadata): what it gets, what
// asks first, what stays walled off, and whether it is risky (full access to
// your files, all devices, or programs outside its walls), for the app's
// page drawing and the warning before installing.
#include <QByteArray>
#include <QVariantMap>

namespace store
{
/**
 * {items: [{side: "L"|"R", kind: "ok"|"ask"|"no"|"open", label, sub, icon}] (six for the drawing),
 *  all: [{kind, label, sub}] (everything, for the list under it),
 *  risky: bool, riskyRows: [{icon, title, text}], opened: bool,
 *  filesWord: "…" (one line about files, for cards), x11Only: bool}
 */
QVariantMap wallsFrom(const QByteArray &metadata);
}
