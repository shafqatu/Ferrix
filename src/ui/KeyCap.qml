import QtQuick

// One key, as it looks on the keyboard: in Help's pages and on the guide's card.
Rectangle {
    id: cap
    property string text: ""
    property real size: 13
    readonly property var t: Theme.t
    readonly property bool mono: t.style === "mono"
    implicitWidth: Math.max(implicitHeight, label.implicitWidth + Theme.fs(size) * 1.3)
    implicitHeight: Math.round(Theme.fs(size) * 2.1)
    width: implicitWidth; height: implicitHeight
    radius: t.popRadius === 0 ? 0 : 5
    color: mono ? t.popSolid : Theme.c.sBg
    border.width: 1
    border.color: mono ? t.text : Theme.c.sBorder
    Rectangle {
        // The key's front edge
        anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width - Math.max(2, cap.radius * 1.4); height: 2
        color: cap.mono ? cap.t.text : Qt.darker(Theme.c.sBorder, 1.15)
    }
    Text {
        id: label
        anchors.centerIn: parent; anchors.verticalCenterOffset: -1
        text: cap.text
        color: cap.mono ? cap.t.text : Theme.c.sText
        font.family: cap.t.font; font.pixelSize: Theme.fs(cap.size); font.weight: Font.DemiBold
    }
}
