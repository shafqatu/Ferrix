import QtQuick
import Ferrix.Ui

// The top of a page: its tile, its name and what it's for.
Item {
    id: header
    property var item: null
    // A page's own buttons at the right (a page sets headerTools: Software's Open Ferrix Store)
    property Component tools: null
    readonly property var c: Theme.c
    implicitHeight: Math.max(44, texts.implicitHeight)
    Tile { id: tile; item: header.item; size: 44; anchors.verticalCenter: parent.verticalCenter }
    Column {
        id: texts
        anchors.left: tile.right; anchors.leftMargin: 14
        anchors.right: toolsLoader.left; anchors.rightMargin: toolsLoader.item ? 14 : 0
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        Text {
            width: parent.width
            text: header.item ? header.item.label : ""
            wrapMode: Text.Wrap
            color: header.c.text
            font.family: Theme.t.font; font.pixelSize: Theme.fs(20); font.weight: Font.DemiBold
            Accessible.role: Accessible.Heading
        }
        Text {
            width: parent.width
            visible: text !== ""
            text: header.item ? header.item.long : ""
            wrapMode: Text.Wrap
            color: header.c.muted
            font.family: Theme.t.font; font.pixelSize: Theme.fs(13)
        }
    }
    Loader {
        id: toolsLoader
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: item ? item.implicitWidth : 0
        sourceComponent: header.tools
    }
}
