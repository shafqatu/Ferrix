import QtQuick
import Ferrix.Ui

// A picture over a few words: one of the answers (choice: true), or one of
// the things to know.
Rectangle {
    id: card
    property bool choice: false
    property bool on: false
    property color hue: FriendLook.teal          // the wash behind the picture
    property color ring: FriendLook.accent       // the edge and the dot when picked
    property string title: ""
    property string text: ""
    property string link: ""
    property real titleSize: 14
    property real textSize: 12
    property real footHeight: 82
    property real artWidth: 192
    property real artHeight: 108
    default property alias drawing: box.content
    signal picked()
    signal linkClicked()
    readonly property real footNeeded: Math.max(footHeight, words.implicitHeight + 24)
    // The cards of one row have feet of one height, whoever needs the most
    readonly property real foot: {
        let most = footNeeded
        for (const other of parent ? parent.children : []) most = Math.max(most, other.footNeeded ?? 0)
        return most
    }
    implicitHeight: foot + 118
    radius: choice ? FriendLook.heroR : FriendLook.cardR
    color: FriendLook.card
    border.width: on ? 2 : 1
    border.color: on ? ring : choice ? FriendLook.ringOff : FriendLook.cardBorder
    activeFocusOnTab: choice
    // (No Accessible.onPressAction: another program could answer for the
    // person. A screen reader presses Space.)
    Accessible.role: choice ? Accessible.RadioButton : Accessible.Grouping
    Accessible.name: title
    Accessible.description: text
    Accessible.checked: on
    Keys.onSpacePressed: if (choice) card.picked()
    Rectangle { visible: card.activeFocus; anchors.fill: parent; anchors.margins: -3; radius: parent.radius + (parent.radius > 0 ? 3 : 0); color: "transparent"; border.width: 2; border.color: FriendLook.accent }
    Rectangle {
        id: shelf
        x: card.border.width; y: card.border.width
        width: parent.width - 2 * x; height: parent.height - card.foot - y
        radius: Math.max(0, card.radius - 1); bottomLeftRadius: 0; bottomRightRadius: 0
        color: FriendLook.hue(card.hue).soft
        clip: true
        ArtBox {
            id: box
            anchors.centerIn: parent
            width: Math.min(card.artWidth, parent.width - 24); height: Math.min(card.artHeight, parent.height - 10)
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: FriendLook.line }
    }
    Item {
        y: parent.height - card.foot; width: parent.width; height: card.foot
        RadioDot { id: dot; visible: card.choice; x: 16; anchors.verticalCenter: parent.verticalCenter; on: card.on; hue: card.ring }
        Column {
            id: words
            anchors { left: parent.left; leftMargin: card.choice ? 46 : 18; right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
            spacing: 3
            TwoLines { width: parent.width; title: card.title; text: card.text; titleSize: card.titleSize; textSize: card.textSize; titleWeight: card.choice ? Font.DemiBold : Font.Bold; spacing: card.choice ? 1 : 4 }
            LinkText { visible: card.link !== ""; text: card.link; font.pixelSize: Theme.fs(12.5); onClicked: card.linkClicked() }
        }
    }
    MouseArea { anchors.fill: parent; enabled: card.choice; cursorShape: Qt.PointingHandCursor; onClicked: card.picked() }
}
