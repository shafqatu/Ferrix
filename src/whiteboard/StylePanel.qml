import QtQuick
import Ferrix.Ui
import Ferrix.Draw
import Ferrix.Whiteboard
import "WbIcons.js" as Icons

// The Style card (board Whiteboard › Styles): how the selection looks, or
// how the next shape will look while a drawing tool is chosen. Every change
// is one undo step and becomes the style for the next shapes too.
Popover {
    id: panel
    property BoardCanvas canvas
    // What the card is about: the selection's kind, or the tool's
    readonly property string toolType: ({ rect: "rect", ellipse: "ellipse", diamond: "diamond", triangle: "triangle",
                                          line: "line", arrow: "arrow", text: "text", sticky: "sticky" })[canvas.tool] || ""
    readonly property bool forSelection: canvas.selectionCount > 0
    readonly property string type: forSelection ? canvas.selectionType : toolType
    readonly property var s: forSelection ? canvas.selectionStyle : canvas.defaults
    readonly property bool locked: forSelection && canvas.selectionLocked
    readonly property bool sketchy: s.style !== "normal"
    readonly property string title: forSelection ? canvas.selectionLabel : (toolType ? qsTr("New %1").arg(toolName(toolType)) : "")
    width: 294
    padding: 12
    spacing: 6

    function toolName(t) {
        return ({ rect: qsTr("rectangle"), ellipse: qsTr("ellipse"), diamond: qsTr("diamond"), triangle: qsTr("triangle"),
                  line: qsTr("line"), arrow: qsTr("arrow"), text: qsTr("text"), sticky: qsTr("sticky note") })[t] || t
    }
    function takes(key) {
        if (type === "mixed") return key === "opacity" || key === "stroke" || key === "style" || key === "rough" || key === "dash" || key === "width"
        return Icons.takes(type, key)
    }
    function opts(list) { return list.map(([label, value]) => ({ label: label, value: value })) }
    function set(key, value) { panel.canvas.setStyle(key, value) }

    Item {
        width: parent.width; height: 20
        Text {
            text: panel.title
            color: Tokens.text
            font.family: Theme.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.DemiBold
        }
        Text {
            anchors.right: parent.right; anchors.baseline: parent.children[0].baseline
            text: panel.locked ? qsTr("Locked") : (panel.forSelection ? qsTr("%n selected", "", panel.canvas.selectionCount) : "")
            color: Tokens.muted
            font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5)
        }
    }

    Column {
        width: parent.width
        spacing: 2
        enabled: !panel.locked
        opacity: panel.locked ? 0.5 : 1

        StyleRow {
            visible: panel.takes("style")
            label: qsTr("Style")
            Choice {
                width: parent.width
                options: panel.opts([[qsTr("Sketchy"), "sketchy"], [qsTr("Normal"), "normal"]])
                current: panel.s.style
                onPicked: (v) => panel.set("style", v)
            }
        }
        StyleRow {
            visible: panel.takes("rough")
            label: qsTr("How sketchy")
            Choice {
                width: parent.width
                enabled: panel.sketchy
                options: panel.opts([[qsTr("A little"), "little"], [qsTr("Medium"), "medium"], [qsTr("Very"), "very"]])
                current: panel.s.rough
                onPicked: (v) => panel.set("rough", v)
            }
        }
        StyleRow {
            visible: panel.takes("stroke")
            label: panel.type === "text" ? qsTr("Colour") : qsTr("Line colour")
            ColourSwatches {
                colours: Tokens.mono ? Icons.monoInks : (panel.type === "highlighter" ? Icons.highlights : Icons.inks)
                current: panel.s.stroke || "#1E293B"
                onPicked: (c) => panel.set("stroke", c.toString().toUpperCase())
            }
        }
        StyleRow {
            visible: panel.takes("fillKind")
            label: qsTr("Fill")
            Choice {
                width: parent.width
                options: panel.opts([[qsTr("None"), "none"], [qsTr("Solid"), "solid"], [qsTr("Hatched"), "hatched"]])
                current: panel.s.fillKind
                onPicked: (v) => panel.set("fillKind", v)
            }
        }
        StyleRow {
            visible: panel.takes("fill")
            label: panel.type === "sticky" ? qsTr("Note colour") : qsTr("Fill colour")
            ColourSwatches {
                colours: Tokens.mono ? Icons.monoFills : Icons.fills
                current: (panel.type === "sticky" && !panel.forSelection ? panel.s.stickyColour : panel.s.fill) || "#BFDBFE"
                enabled: panel.type === "sticky" || panel.s.fillKind !== "none"
                onPicked: (c) => panel.set(panel.type === "sticky" && !panel.forSelection ? "stickyColour" : "fill", c.toString().toUpperCase())
            }
        }
        StyleRow {
            visible: panel.takes("width")
            label: qsTr("Width")
            Choice {
                width: parent.width
                readonly property bool pen: panel.type === "pen" || panel.type === "highlighter"
                options: pen ? panel.opts([[qsTr("Fine"), "fine"], [qsTr("Medium"), "medium"], [qsTr("Bold"), "bold"]])
                             : panel.opts([[qsTr("Thin"), "thin"], [qsTr("Medium"), "medium"], [qsTr("Bold"), "bold"]])
                current: panel.s.width
                onPicked: (v) => panel.set("width", v)
            }
        }
        StyleRow {
            visible: panel.takes("dash")
            label: qsTr("Line")
            Choice {
                width: parent.width
                options: panel.opts([[qsTr("Solid"), "solid"], [qsTr("Dashed"), "dashed"], [qsTr("Dotted"), "dotted"]])
                current: panel.s.dash
                onPicked: (v) => panel.set("dash", v)
            }
        }
        StyleRow {
            visible: panel.takes("corners")
            label: qsTr("Corners")
            Choice {
                width: parent.width
                options: panel.opts([[qsTr("Sharp"), "sharp"], [qsTr("Round"), "round"]])
                current: panel.s.corners
                onPicked: (v) => panel.set("corners", v)
            }
        }
        StyleRow {
            visible: panel.takes("ends")
            label: qsTr("Arrowheads")
            Choice {
                width: parent.width
                options: panel.opts([[qsTr("None"), "none"], [qsTr("End", "arrow"), "end"], [qsTr("Both"), "both"]])
                current: panel.s.ends
                onPicked: (v) => panel.set("ends", v)
            }
        }
        StyleRow {
            visible: panel.takes("path")
            label: qsTr("Path")
            Choice {
                width: parent.width
                options: panel.opts([[qsTr("Straight"), "straight"], [qsTr("Curved"), "curved"]])
                current: panel.s.path || "straight"
                onPicked: (v) => panel.set("path", v)
            }
        }
        StyleRow {
            visible: panel.takes("jumps")
            label: qsTr("Wire jumps")
            Choice {
                width: parent.width
                options: panel.opts([[qsTr("Off"), "off"], [qsTr("Hop over"), "on"]])
                current: panel.s.jumps || "off"
                onPicked: (v) => panel.set("jumps", v)
            }
        }
        StyleRow {
            visible: panel.takes("opacity")
            label: qsTr("Opacity")
            Item {
                width: parent.width; height: 24
                ValueSlider {
                    width: parent.width - 44
                    anchors.verticalCenter: parent.verticalCenter
                    from: 10; to: 100; step: 10
                    value: panel.s.opacity === undefined ? 100 : panel.s.opacity
                    name: qsTr("Opacity")
                    onMoved: (v) => panel.set("opacity", Math.round(v / 5) * 5)
                }
                Text {
                    anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                    text: (panel.s.opacity === undefined ? 100 : panel.s.opacity) + "%"
                    color: Tokens.text
                    font.family: Theme.t.font; font.pixelSize: Theme.fs(12); font.features: { "tnum": 1 }
                }
            }
        }
        StyleRow {
            visible: panel.takes("text")
            label: qsTr("Text")
            Choice {
                width: parent.width
                options: [{ label: qsTr("Hand-drawn"), value: "hand", font: WhiteboardApp.handFont },
                          { label: qsTr("Normal"), value: "normal" }]
                current: panel.s.text
                onPicked: (v) => panel.set("text", v)
            }
        }
        StyleRow {
            visible: panel.takes("size")
            label: qsTr("Text size")
            Choice {
                width: parent.width
                options: panel.opts([["S", "s"], ["M", "m"], ["L", "l"], ["XL", "xl"]])
                current: panel.s.size
                onPicked: (v) => panel.set("size", v)
            }
        }
    }

    // Lining several things up
    Row {
        visible: panel.forSelection && panel.canvas.selectionCount > 1 && !panel.locked
        width: parent.width
        spacing: 2
        Repeater {
            model: [["alignLeft", "left", qsTr("Line up left edges")], ["alignCentre", "hcentre", qsTr("Line up centres")],
                    ["alignRight", "right", qsTr("Line up right edges")], ["alignTop", "top", qsTr("Line up tops")],
                    ["alignMiddle", "vcentre", qsTr("Line up middles")], ["alignBottom", "bottom", qsTr("Line up bottoms")],
                    ["spreadH", "hspread", qsTr("Space evenly across")], ["spreadV", "vspread", qsTr("Space evenly down")]]
            ToolButton {
                required property var modelData
                width: (panel.width - 2 * panel.padding - 14) / 8; height: 28
                iconSize: 16
                icon: Icons.icons[modelData[0]]
                tip: modelData[2]
                enabled: modelData[1].indexOf("spread") < 0 || panel.canvas.selectionCount > 2
                onClicked: panel.canvas.align(modelData[1])
            }
        }
    }

    // Order, group and lock
    Rectangle { width: parent.width; height: 1; color: Tokens.line; visible: panel.forSelection }
    Row {
        visible: panel.forSelection
        width: parent.width
        spacing: 6
        Repeater {
            model: [
                { icon: "back", tip: qsTr("Send to back"), act: "back" },
                { icon: "front", tip: qsTr("Bring to front"), act: "front" },
                { icon: "group", tip: panel.canvas.selectionGrouped ? qsTr("Ungroup") : qsTr("Group", "verb"), act: "group",
                  on: panel.canvas.selectionGrouped, off: panel.canvas.selectionCount < 2 && !panel.canvas.selectionGrouped },
                { icon: panel.locked ? "lock" : "unlock", tip: panel.locked ? qsTr("Unlock") : qsTr("Lock"), act: "lock", on: panel.locked }
            ]
            delegate: Item {
                id: lb
                required property var modelData
                width: (panel.width - 2 * panel.padding - 18) / 4; height: 28
                opacity: modelData.off ? 0.4 : 1
                Rectangle {
                    anchors.fill: parent
                    radius: Tokens.btnRadius
                    color: lb.modelData.on ? Tokens.toolOnBg : (lbMouse.containsMouse ? Tokens.hover : (Tokens.glass && !Tokens.dark ? "#FFFFFF" : Theme.c.sBg))
                    border.width: 1
                    border.color: Tokens.glass && !Tokens.dark ? Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.18) : Theme.c.sBorder
                }
                PathIcon {
                    anchors.centerIn: parent
                    size: 15; lineWidth: 2
                    path: Icons.icons[lb.modelData.icon]
                    color: lb.modelData.on ? Tokens.toolOnFg : (Tokens.glass && !Tokens.dark ? "#0F172A" : Theme.c.sText)
                }
                MouseArea {
                    id: lbMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: !lb.modelData.off && (!panel.locked || lb.modelData.act === "lock")
                    onClicked: {
                        const c = panel.canvas
                        if (lb.modelData.act === "back") c.sendToBack()
                        else if (lb.modelData.act === "front") c.bringToFront()
                        else if (lb.modelData.act === "group") c.selectionGrouped ? c.ungroup() : c.group()
                        else c.toggleLock()
                    }
                }
                Accessible.role: Accessible.Button
                Accessible.name: modelData.tip
            }
        }
    }
}
