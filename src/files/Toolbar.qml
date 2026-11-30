import QtQuick
import QtQuick.Window
import Ferrix.Ui
import Ferrix.App
import Ferrix.Files

// The toolbar from the design: back, forward, the folder's name, (stripes in
// the classic themes) and search. Empty space moves the window.
Item {
    id: bar
    required property Window window
    required property FolderModel folder
    property real radius: 0
    property alias searchText: input.text
    signal escapePressed()
    readonly property var t: Theme.t
    readonly property color hoverColor: t.toolText === "#FFFFFF" ? Qt.rgba(1, 1, 1, 0.18) : t.cHover
    height: 50

    function focusSearch() { input.forceActiveFocus(); input.selectAll() }

    // Background, rounded at the top right only
    Item {
        anchors.fill: parent
        clip: true
        Rectangle {
            x: -bar.radius - 1
            width: parent.width + bar.radius + 1; height: parent.height + bar.radius
            radius: bar.radius
            gradient: Gradient {
                GradientStop { position: 0; color: bar.t.toolGrad.length === 2 ? bar.t.toolGrad[0] : bar.t.toolBg }
                GradientStop { position: 1; color: bar.t.toolGrad.length === 2 ? bar.t.toolGrad[1] : bar.t.toolBg }
            }
        }
    }
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: bar.t.toolBorder }

    MouseArea {
        anchors.fill: parent
        property point pressAt
        onPressed: (e) => pressAt = Qt.point(e.x, e.y)
        onPositionChanged: (e) => { if (pressed && (Math.abs(e.x - pressAt.x) > 3 || Math.abs(e.y - pressAt.y) > 3)) WindowControl.startMove(bar.window) }
        onDoubleClicked: WindowControl.toggleMaximize(bar.window)
    }

    component ToolButton: Rectangle {
        id: tb
        property string icon: ""
        property string label: ""
        property bool enabled: true
        signal clicked()
        width: 30; height: 30
        radius: bar.t.appRadius > 0 ? 5 : 0
        color: tb.enabled && mouse.containsMouse ? bar.hoverColor : "transparent"
        Accessible.role: Accessible.Button
        Accessible.name: label
        PathIcon { anchors.centerIn: parent; size: 18; path: tb.icon; color: tb.enabled ? bar.t.toolText : bar.t.toolMuted }
        MouseArea { id: mouse; anchors.fill: parent; hoverEnabled: true; enabled: tb.enabled; onClicked: tb.clicked() }
    }

    Row {
        id: nav
        x: 14; anchors.verticalCenter: parent.verticalCenter
        spacing: 6
        ToolButton { icon: "M15 6l-6 6l6 6"; label: qsTr("Back"); enabled: bar.folder.canGoBack; onClicked: bar.folder.back() }
        ToolButton { icon: "M9 6l6 6l-6 6"; label: qsTr("Forward"); enabled: bar.folder.canGoForward; onClicked: bar.folder.forward() }
        Text {
            id: title
            anchors.verticalCenter: parent.verticalCenter
            leftPadding: 6
            width: Math.min(implicitWidth, bar.width - 400)
            elide: Text.ElideRight
            text: bar.folder.title
            color: bar.t.toolText; font.family: bar.t.font; font.pixelSize: 15; font.weight: Font.DemiBold
        }
    }

    Stripes {
        anchors.left: nav.right; anchors.leftMargin: 12
        anchors.right: search.left; anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        height: 11
    }

    // Search: filters the folder as you type
    Rectangle {
        id: search
        anchors.right: parent.right; anchors.rightMargin: 14
        anchors.verticalCenter: parent.verticalCenter
        width: 200; height: 30
        radius: bar.t.appRadius > 0 ? 5 : 0
        color: bar.t.toolInputBg
        border.width: bar.t.toolInputBorder === "transparent" || bar.t.toolInputInset ? 0 : 1
        border.color: bar.t.toolInputBorder
        // Unix Classic: a sunken field
        Item {
            visible: bar.t.toolInputInset
            anchors.fill: parent
            Rectangle { width: parent.width; height: 2; color: "#5E6373" }
            Rectangle { width: 2; height: parent.height; color: "#5E6373" }
            Rectangle { y: parent.height - 2; width: parent.width; height: 2; color: "#E6E8EE" }
            Rectangle { x: parent.width - 2; width: 2; height: parent.height; color: "#E6E8EE" }
        }
        PathIcon { x: 10; anchors.verticalCenter: parent.verticalCenter; size: 14; lineWidth: 2; path: "M11 4a7 7 0 1 0 0 14a7 7 0 1 0 0-14z M20 20l-4-4"; color: bar.t.toolInputText }
        TextInput {
            id: input
            x: 30; width: parent.width - 40; height: parent.height
            verticalAlignment: TextInput.AlignVCenter
            clip: true
            color: bar.t.toolInputText
            selectionColor: bar.t.accent
            font.family: bar.t.font; font.pixelSize: 13
            onTextChanged: bar.folder.filter = text
            Keys.onEscapePressed: { text = ""; bar.escapePressed() }
            Accessible.name: qsTr("Search %1").arg(bar.folder.title)
            Text {
                visible: !input.text && !input.activeFocus
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Search")
                color: bar.t.toolInputText; opacity: 0.55
                font: input.font
            }
        }
    }

    Connections {
        target: bar.folder
        function onPathChanged() { input.text = "" }
    }
}
