import QtQuick
import Ferrix.Ui

// The classic menu bar: File, Edit, View. Pressing a title opens its menu;
// while one is open, moving across the titles switches menus, and Left/Right
// do the same from the keyboard.
Item {
    id: bar
    required property ContextMenu menu
    property var menus: []                 // [{ title, entries: function() -> list }]
    property int openIndex: -1
    signal chosen(string id)
    readonly property var t: Theme.t
    readonly property bool strong: t.appRadius === 0 || t.style === "gel"
    height: 28

    function open(i, fromKeyboard) {
        const item = titles.itemAt(i)
        if (!item) return
        openIndex = i
        const p = item.mapToItem(menu, 0, item.height)
        menu.openAt(p.x, p.y + 1, menus[i].entries(), fromKeyboard)
    }

    Rectangle { anchors.fill: parent; color: bar.t.sideSolid }
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: bar.t.toolBorder }

    Row {
        x: 6
        height: parent.height - 1
        Repeater {
            id: titles
            model: bar.menus
            delegate: Rectangle {
                id: title
                required property var modelData
                required property int index
                readonly property bool lit: bar.openIndex === index && bar.menu.visible
                width: label.implicitWidth + 20; height: parent.height
                radius: bar.t.appRadius > 0 ? 4 : 0
                color: lit ? (bar.strong ? bar.t.cSelBg : bar.t.sideHover)
                           : (mouse.containsMouse ? bar.t.sideHover : "transparent")
                Accessible.role: Accessible.MenuItem
                Accessible.name: modelData.title
                Text {
                    id: label
                    anchors.centerIn: parent
                    text: title.modelData.title
                    color: title.lit && bar.strong ? bar.t.cSelText : bar.t.sideText
                    font.family: bar.t.font; font.pixelSize: 13
                }
                MouseArea {
                    id: mouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onPressed: {
                        if (title.lit) bar.menu.close()
                        else bar.open(title.index, false)
                    }
                    onEntered: if (bar.menu.visible && bar.openIndex >= 0 && bar.openIndex !== title.index) bar.open(title.index, false)
                }
            }
        }
    }

    Connections {
        target: bar.menu
        function onSideways(step) {
            if (bar.openIndex < 0) return
            bar.open((bar.openIndex + step + bar.menus.length) % bar.menus.length, true)
        }
        function onClosed() { bar.openIndex = -1 }
    }
}
