import QtQuick
import Ferrix.Ui

// A pop-up menu in the theme's style, for right clicks and menu bars.
// Entries: { id, label, shortcut?, enabled?, checked?, danger?, separator? }
// Keys: Up and Down move, Enter chooses, Escape closes; Left and Right ask
// a menu bar for the neighbouring menu (sideways).
Item {
    id: menu
    anchors.fill: parent
    visible: false
    z: 100
    property var entries: []
    property int current: -1
    property real menuWidth: 230
    // Areas that keep the menu open when pressed (a menu bar handles them)
    property Item passThrough: null
    signal chosen(string id)
    signal closed()
    signal sideways(int step)
    readonly property var t: Theme.t
    readonly property alias cardX: card.x

    function usable(i) {
        const e = entries[i]
        return !!e && !e.separator && e.enabled !== false
    }
    function step(from, dir) {
        for (let n = 0, i = from; n < entries.length; ++n) {
            i = (i + dir + entries.length) % entries.length
            if (usable(i)) return i
        }
        return -1
    }
    function openAt(x, y, list, fromKeyboard) {
        entries = list
        current = fromKeyboard ? step(-1, 1) : -1
        visible = true
        card.x = Math.max(4, Math.min(x, width - card.width - 4))
        card.y = Math.max(4, Math.min(y, height - card.height - 4))
        card.forceActiveFocus()
    }
    function close() { if (visible) { visible = false; closed() } }
    function choose(i) {
        if (!usable(i)) return
        const id = entries[i].id
        close()
        chosen(id)
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onPressed: (e) => {
            if (menu.passThrough) {
                const p = mapToItem(menu.passThrough, e.x, e.y)
                if (menu.passThrough.contains(p)) { e.accepted = false; return }
            }
            menu.close()
        }
    }

    Glass {
        id: card
        kind: "menu"
        width: menu.menuWidth
        height: col.implicitHeight + 12
        focus: true
        Accessible.role: Accessible.PopupMenu
        Keys.onEscapePressed: menu.close()
        Keys.onUpPressed: menu.current = menu.step(menu.current < 0 ? 0 : menu.current, -1)
        Keys.onDownPressed: menu.current = menu.step(menu.current, 1)
        Keys.onLeftPressed: menu.sideways(-1)
        Keys.onRightPressed: menu.sideways(1)
        Keys.onReturnPressed: menu.choose(menu.current)
        Keys.onEnterPressed: menu.choose(menu.current)
        Keys.onSpacePressed: menu.choose(menu.current)

        Column {
            id: col
            x: 6; y: 6
            width: parent.width - 12
            Repeater {
                model: menu.entries
                delegate: Item {
                    id: entry
                    required property var modelData
                    required property int index
                    readonly property bool usable: modelData.enabled !== false
                    readonly property bool lit: menu.current === index && usable && !modelData.separator
                    width: col.width
                    height: modelData.separator ? 9 : 30
                    Accessible.role: modelData.separator ? Accessible.Separator : Accessible.MenuItem
                    Accessible.name: modelData.label || ""
                    Accessible.checkable: modelData.checked !== undefined
                    Accessible.checked: !!modelData.checked
                    Rectangle {
                        visible: !!entry.modelData.separator
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width; height: 1; color: menu.t.divider
                    }
                    Rectangle {
                        visible: !entry.modelData.separator
                        anchors.fill: parent
                        radius: menu.t.popRadius > 0 ? 5 : 0
                        // Classic themes highlight in the selection colour
                        readonly property bool strong: menu.t.appRadius === 0 || menu.t.style === "gel"
                        color: entry.lit ? (strong ? menu.t.cSelBg : menu.t.hover) : "transparent"
                        readonly property color ink: entry.lit && strong ? menu.t.cSelText
                                                   : (entry.modelData.danger ? menu.t.danger : menu.t.text)
                        Text {
                            x: 10; anchors.verticalCenter: parent.verticalCenter
                            text: (entry.modelData.checked ? "✓  " : (entry.modelData.checked === false ? "     " : "")) + (entry.modelData.label || "")
                            color: parent.ink
                            opacity: entry.usable ? 1 : 0.45
                            font.family: menu.t.font; font.pixelSize: 13
                        }
                        Text {
                            anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
                            text: entry.modelData.shortcut || ""
                            color: entry.lit && parent.strong ? menu.t.cSelText : menu.t.muted
                            opacity: entry.usable ? 1 : 0.45
                            font.family: menu.t.font; font.pixelSize: 11
                        }
                        MouseArea {
                            anchors.fill: parent; hoverEnabled: true
                            enabled: entry.usable && !entry.modelData.separator
                            onEntered: menu.current = entry.index
                            onClicked: menu.choose(entry.index)
                        }
                    }
                }
            }
        }
    }
}
