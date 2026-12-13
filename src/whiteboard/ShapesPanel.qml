import QtQuick
import Ferrix.Ui
import Ferrix.Whiteboard
import "WbIcons.js" as Icons

// Shape libraries (board WhiteboardMore › Libraries): flowchart symbols,
// computers and network, arrows and callouts. Drag one onto the board (or
// click it to put it in the middle); it takes the board's style.
Popover {
    id: panel
    property BoardCanvas canvas
    property Item board              // the item the canvas fills, for dropping
    property string search: ""
    width: 268
    padding: 12
    spacing: 10
    fixedHeight: true

    // The shape being dragged: shown over the board where it would land
    property string dragging: ""
    property string draggingName: ""
    property point dropAt: Qt.point(-1, -1)

    Text {
        text: qsTr("Shapes")
        color: Tokens.text; font.family: Theme.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.DemiBold
    }
    Field {
        width: parent.width
        placeholder: qsTr("Search shapes")
        name: qsTr("Search shapes")
        onEdited: panel.search = text.toLowerCase()
    }
    Flickable {
        width: parent.width
        height: panel.height - 2 * panel.padding - 18 - 34 - 2 * panel.spacing
        contentHeight: sections.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        interactive: panel.dragging === ""
        Column {
            id: sections
            width: parent.width
            spacing: 12
            Repeater {
                model: Icons.libraries
                Column {
                    id: section
                    required property var modelData
                    readonly property var items: modelData.items.filter((it) => panel.search === ""
                                                     || qsTranslate("Whiteboard", it.name).toLowerCase().indexOf(panel.search) >= 0)
                    visible: items.length > 0
                    width: parent.width
                    spacing: 6
                    Text {
                        text: qsTranslate("Whiteboard", section.modelData.title)
                        color: Tokens.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5); font.weight: Font.DemiBold
                    }
                    Grid {
                        columns: 3
                        spacing: 6
                        Repeater {
                            model: section.items
                            delegate: Item {
                                id: tile
                                required property var modelData
                                width: Math.floor((sections.width - 13) / 3); height: 66
                                Rectangle {
                                    anchors.fill: parent
                                    radius: Tokens.square ? 0 : 7
                                    color: tileMouse.containsMouse ? Tokens.hover : "transparent"
                                    border.width: 1
                                    border.color: Tokens.line
                                }
                                BoardThumb {
                                    x: (parent.width - 52) / 2; y: 6
                                    width: 52; height: 39
                                    paper: false
                                    padding: 4
                                    symbol: tile.modelData.id
                                    sketchy: !panel.canvas || panel.canvas.defaults.style !== "normal"
                                    ink: Tokens.mono ? Tokens.text : (Tokens.dark ? "#E2E8F0" : "#1E293B")
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    y: 46
                                    width: parent.width - 4
                                    horizontalAlignment: Text.AlignHCenter
                                    elide: Text.ElideRight
                                    text: qsTranslate("Whiteboard", tile.modelData.name)
                                    color: Tokens.text; font.family: Theme.t.font; font.pixelSize: Theme.fs(11)
                                }
                                MouseArea {
                                    id: tileMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    preventStealing: true
                                    property bool moved: false
                                    onPressed: moved = false
                                    onPositionChanged: (e) => {
                                        if (!pressed) return
                                        const p = mapToItem(panel.board, e.x, e.y)
                                        if (!moved && (Math.abs(e.x - width / 2) > 10 || Math.abs(e.y - height / 2) > 10)) moved = true
                                        if (moved) {
                                            panel.dragging = tile.modelData.id
                                            panel.draggingName = qsTranslate("Whiteboard", tile.modelData.name)
                                            panel.dropAt = Qt.point(p.x, p.y)
                                        }
                                    }
                                    onReleased: (e) => {
                                        const p = mapToItem(panel.board, e.x, e.y)
                                        const overPanel = panel.contains(mapToItem(panel, e.x, e.y))
                                        if (!moved) panel.canvas.addSymbol(tile.modelData.id, -1, -1)
                                        else if (!overPanel && p.x >= 0 && p.y >= 0 && p.x < panel.board.width && p.y < panel.board.height)
                                            panel.canvas.addSymbol(tile.modelData.id, p.x, p.y)
                                        panel.dragging = ""
                                    }
                                    onCanceled: panel.dragging = ""
                                }
                                Accessible.role: Accessible.Button
                                Accessible.name: qsTranslate("Whiteboard", modelData.name)
                            }
                        }
                    }
                }
            }
        }
    }
}
