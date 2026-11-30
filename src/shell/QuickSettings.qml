import QtQuick
import Ferrix.Ui
import Ferrix.Shell

// Quick settings: sound and brightness where the hardware has them, the
// network state, the look (theme, accent, effects, motion) and power.
Item {
    id: panel
    readonly property var t: Theme.t
    width: 340
    height: col.implicitHeight + 28

    component Slider: Item {
        id: slider
        property int value: 0
        property string label: ""
        signal moved(int value)
        width: parent.width; height: 40
        Text { text: slider.label; color: panel.t.muted; font.family: panel.t.font; font.pixelSize: 11; font.weight: Font.Medium }
        Item {
            y: 18; width: parent.width; height: 22
            Rectangle { anchors.verticalCenter: parent.verticalCenter; width: parent.width; height: 6; radius: 3; color: panel.t.tOff; border.width: panel.t.tOffBorder === "transparent" ? 0 : 1; border.color: panel.t.tOffBorder }
            Rectangle { anchors.verticalCenter: parent.verticalCenter; width: Math.max(6, parent.width * slider.value / 100); height: 6; radius: 3; color: panel.t.accent }
            Rectangle { x: (parent.width - 18) * slider.value / 100; anchors.verticalCenter: parent.verticalCenter; width: 18; height: 18; radius: 9; color: "#FFFFFF"; border.width: 1; border.color: panel.t.sBorder }
            MouseArea {
                anchors.fill: parent
                function set(mx) { slider.moved(Math.round(Math.max(0, Math.min(1, mx / width)) * 100)) }
                onPressed: (e) => set(e.x)
                onPositionChanged: (e) => { if (pressed) set(e.x) }
            }
        }
    }

    Column {
        id: col
        x: 14; y: 14
        width: parent.width - 28
        spacing: 12

        Slider { visible: Shell.sound.present === true; label: Shell.sound.muted ? "Volume (muted)" : "Volume"; value: Shell.sound.percent || 0; onMoved: (v) => Shell.setVolume(v) }
        Slider { visible: Shell.brightness.present === true; label: "Brightness"; value: Shell.brightness.percent || 0; onMoved: (v) => Shell.setBrightness(v) }

        // Network: the facts, until Wi-Fi management arrives with the security milestone.
        Glass {
            kind: "card"; shadow: false
            width: parent.width; height: 48
            Row {
                anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                spacing: 10
                Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 8; height: 8; radius: 4; color: Shell.network.up ? panel.t.okDot : panel.t.warnDot }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    Text { text: Shell.network.up ? (Shell.network.type === "wifi" ? "Wi-Fi" : "Wired network") : "No network"; color: panel.t.text; font.family: panel.t.font; font.pixelSize: 13; font.weight: Font.Medium }
                    Text { text: Shell.network.up ? "Connected · " + Shell.network.name : "Plug in a cable or join a Wi-Fi network"; color: panel.t.muted; font.family: panel.t.font; font.pixelSize: 11 }
                }
            }
        }

        // Look
        Text { text: "Look"; color: panel.t.muted; font.family: panel.t.font; font.pixelSize: 11; font.weight: Font.Medium }
        Grid {
            width: parent.width
            columns: 3; columnSpacing: 6; rowSpacing: 6
            Repeater {
                model: Theme.themeList
                delegate: Rectangle {
                    required property var modelData
                    width: (col.width - 12) / 3; height: 44
                    radius: panel.t.popRadius > 0 ? 7 : 0
                    color: Shell.themeName === modelData.name ? panel.t.press : (themeMouse.containsMouse ? panel.t.hover : "transparent")
                    border.width: Shell.themeName === modelData.name ? 1 : 0
                    border.color: panel.t.accent
                    Column {
                        anchors.centerIn: parent
                        Text { text: modelData.name; color: panel.t.text; font.family: panel.t.font; font.pixelSize: 12; font.weight: Font.Medium; anchors.horizontalCenter: parent.horizontalCenter }
                    }
                    MouseArea { id: themeMouse; anchors.fill: parent; hoverEnabled: true; onClicked: Shell.themeName = modelData.name }
                }
            }
        }
        // Accent colours: only Frosted takes one. The row keeps its place in the
        // other themes so the panel never changes height while it is open.
        Row {
            readonly property bool shown: Shell.themeName === "Frosted"
            opacity: shown ? 1 : 0
            enabled: shown
            spacing: 8
            Repeater {
                model: Theme.accents
                delegate: Rectangle {
                    required property var modelData
                    width: 22; height: 22; radius: 11
                    color: modelData
                    border.width: Shell.accent === modelData ? 3 : 0
                    border.color: panel.t.popSolid
                    Rectangle { visible: Shell.accent === modelData; anchors.fill: parent; anchors.margins: -2; radius: width / 2; color: "transparent"; border.width: 1; border.color: modelData }
                    MouseArea { anchors.fill: parent; onClicked: Shell.accent = modelData }
                }
            }
        }
        // Effects level: Auto follows the hardware probe.
        Rectangle {
            width: parent.width; height: 30
            radius: panel.t.popRadius > 0 ? 7 : 0
            color: panel.t.segBg; border.width: panel.t.segBorder === "transparent" ? 0 : 1; border.color: panel.t.segBorder
            Row {
                anchors.fill: parent; anchors.margins: 2
                Repeater {
                    model: ["Auto", "Full", "Balanced", "Basic"]
                    delegate: Rectangle {
                        required property var modelData
                        width: parent.width / 4; height: parent.height
                        radius: panel.t.popRadius > 0 ? 6 : 0
                        color: Shell.effects === modelData ? panel.t.segSelBg : "transparent"
                        Text {
                            anchors.centerIn: parent
                            text: modelData + (modelData === "Auto" ? " (" + Shell.level + ")" : "")
                            color: Shell.effects === modelData ? panel.t.segSelText : panel.t.segText
                            font.family: panel.t.font; font.pixelSize: 11; font.weight: Font.Medium
                        }
                        MouseArea { anchors.fill: parent; onClicked: Shell.effects = modelData }
                    }
                }
            }
        }
        Row {
            width: parent.width
            Text { width: parent.width - 40; anchors.verticalCenter: parent.verticalCenter; text: "Reduce motion"; color: panel.t.text; font.family: panel.t.font; font.pixelSize: 13 }
            FSwitch { checked: Shell.reduceMotion; onToggled: (on) => Shell.reduceMotion = on }
        }
        // Where the dock sits
        Row {
            width: parent.width
            spacing: 8
            Text { width: 52; anchors.verticalCenter: parent.verticalCenter; text: "Dock"; color: panel.t.text; font.family: panel.t.font; font.pixelSize: 13 }
            Rectangle {
                width: parent.width - 60; height: 30
                radius: panel.t.popRadius > 0 ? 7 : 0
                color: panel.t.segBg; border.width: panel.t.segBorder === "transparent" ? 0 : 1; border.color: panel.t.segBorder
                Accessible.role: Accessible.PageTabList
                Accessible.name: "Dock position"
                Row {
                    anchors.fill: parent; anchors.margins: 2
                    Repeater {
                        model: [{ id: "left", name: "Left" }, { id: "bottom", name: "Bottom" }, { id: "right", name: "Right" }]
                        delegate: Rectangle {
                            required property var modelData
                            readonly property bool on: Shell.dockPosition === modelData.id
                            width: parent.width / 3; height: parent.height
                            radius: panel.t.popRadius > 0 ? 6 : 0
                            color: on ? panel.t.segSelBg : "transparent"
                            Accessible.role: Accessible.PageTab
                            Accessible.name: modelData.name
                            Accessible.checked: on
                            Text {
                                anchors.centerIn: parent
                                text: modelData.name
                                color: parent.on ? panel.t.segSelText : panel.t.segText
                                font.family: panel.t.font; font.pixelSize: 11; font.weight: Font.Medium
                            }
                            MouseArea { anchors.fill: parent; onClicked: Shell.dockPosition = modelData.id }
                        }
                    }
                }
            }
        }

        Rectangle { width: parent.width; height: 1; color: panel.t.divider }

        // Power
        Flow {
            width: parent.width
            spacing: 6
            FButton { text: "Lock"; onClicked: Shell.lock() }
            FButton { text: "Log out"; onClicked: Shell.logOut() }
            FButton { text: "Restart"; onClicked: Shell.restart() }
            FButton { text: "Shut down"; onClicked: Shell.shutDown() }
        }
        Text {
            width: parent.width
            text: Shell.fullName + " · " + Shell.version + "\nGraphics: " + Shell.gpuName + (Shell.gpuAccelerated ? " (accelerated)" : " (software rendering)")
            color: panel.t.muted; font.family: panel.t.font; font.pixelSize: 11
            wrapMode: Text.Wrap
        }
    }
}
