import QtQuick

// A thin line between groups on the floating tool bar
Item {
    implicitWidth: 9; implicitHeight: 28
    Rectangle { anchors.centerIn: parent; width: 1; height: 20; color: Tokens.pillSep }
}
