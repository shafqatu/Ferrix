import QtQuick
import Ferrix.Ui

// One of the toolbar's tools (34 × 32), lit while chosen; its name and key
// show after a moment.
Item {
    id: button
    property string icon: ""
    property string tip: ""
    property string key: ""
    property bool checked: false
    property bool enabled: true
    property int iconSize: 18
    signal clicked()
    implicitWidth: 34
    implicitHeight: 32
    opacity: enabled ? 1 : 0.4
    Accessible.role: Accessible.Button
    Accessible.name: tip
    Accessible.checkable: true
    Accessible.checked: checked

    Rectangle {
        anchors.fill: parent
        radius: Tokens.btnRadius
        color: button.checked ? Tokens.toolOnBg : (mouse.containsMouse && button.enabled ? Tokens.hover : "transparent")
        border.width: button.checked && Tokens.t.bevel ? 1 : 0
        border.color: Tokens.t.divider
    }
    PathIcon {
        anchors.centerIn: parent
        size: button.iconSize
        lineWidth: 2
        path: button.icon
        color: button.checked ? Tokens.toolOnFg : Tokens.toolFg
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        enabled: button.enabled
        onClicked: button.clicked()
    }
    // Its name, after a moment
    Glass {
        kind: "menu"
        visible: mouse.containsMouse && tipTimer.done && button.tip !== ""
        z: 100
        x: Math.round((parent.width - width) / 2); y: parent.height + 6
        width: tipText.implicitWidth + 16; height: tipText.implicitHeight + 8
        Text {
            id: tipText
            anchors.centerIn: parent
            text: button.key ? qsTr("%1 (%2)").arg(button.tip).arg(Tokens.keys(button.key)) : button.tip
            color: Theme.t.text; font.family: Theme.t.font; font.pixelSize: Theme.fs(12)
        }
    }
    Timer {
        id: tipTimer
        property bool done: false
        interval: 600
        running: mouse.containsMouse
        onRunningChanged: if (!running) done = false
        onTriggered: done = true
    }
}
