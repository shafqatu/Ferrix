import QtQuick

// One of the shell's rarely used windows (the emoji picker, the on-screen
// keyboard, an alarm…), made the first time it is needed and kept from then
// on. Until then it costs nothing: no objects, no pictures (measured 9 Dec
// 2026, see Presence.qml). "when" is what first shows it; the window itself
// must work when it is made already shown, and must not be the one that
// listens for what opens it (MainParts.qml keeps the shortcuts).
//
//   Lazy { when: Emoji.open; sourceComponent: Component { EmojiPicker { … } } }
Loader {
    property bool when: false
    active: false
    onWhenChanged: if (when) active = true
    Component.onCompleted: if (when) active = true
}
