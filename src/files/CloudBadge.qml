import QtQuick
import Ferrix.Ui

// Where a file in a cloud drive is, as a small round badge on its icon (the
// canvas board "Cloud drives in Files"):
//   kept       a filled check: kept on this computer (a kept folder)
//   here       an outlined check: here for now (opened lately, in the cache)
//   online     a cloud: only at the service; opening fetches it
//   uploading  an arrow up: changed here, going up
//   fetching   an arrow down: coming down (a kept folder filling)
//   needs      "!": changed in two places, or an upload that keeps failing
Item {
    id: badge
    property string state_: ""
    property real size: 18
    readonly property var t: Theme.t
    readonly property bool mono: t.style === "mono"
    visible: state_ !== ""
    width: size; height: size

    readonly property color fill: {
        if (mono) return state_ === "kept" || state_ === "needs" || state_ === "uploading" || state_ === "fetching" ? t.cText : t.cBg
        if (state_ === "kept") return t.okDot
        if (state_ === "here") return t.dark ? "#14281C" : "#FFFFFF"
        if (state_ === "online") return t.dark ? "#1E293B" : "#FFFFFF"
        if (state_ === "uploading" || state_ === "fetching") return t.dark ? "#3B82F6" : "#2563EB"
        if (state_ === "needs") return t.dark ? "#F59E0B" : "#D97706"
        return "transparent"
    }
    readonly property color ink: {
        if (mono) return state_ === "kept" || state_ === "needs" || state_ === "uploading" || state_ === "fetching" ? t.cBg : t.cText
        if (state_ === "here") return t.okDot
        if (state_ === "online") return t.dark ? "#CBD5E1" : "#475569"
        return "#FFFFFF"
    }
    readonly property string path: state_ === "kept" || state_ === "here" ? "M6.5 12.5l3.5 3.5 7.5-8"
                                  : state_ === "online" ? "M7.5 16.5a3 3 0 0 1-.4-6A4.5 4.5 0 0 1 15.8 9a3.4 3.4 0 0 1 .7 6.7z"
                                  : state_ === "uploading" ? "M12 17V7.5 M8 11l4-4 4 4"
                                  : state_ === "fetching" ? "M12 7v9.5 M8 13l4 4 4-4"
                                  : "M12 7v6 M12 16.5h.01"

    Rectangle {
        anchors.fill: parent
        radius: badge.t.appRadius === 0 ? 2 : width / 2
        color: badge.fill
        border.width: badge.mono || badge.state_ === "here" || badge.state_ === "online" ? 1.5 : (badge.t.dark ? 0 : 1.5)
        border.color: badge.mono ? badge.t.cText : badge.state_ === "here" ? badge.t.okDot
                    : badge.state_ === "online" ? (badge.t.dark ? Qt.rgba(1, 1, 1, 0.35) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.25))
                    : (badge.t.dark ? "transparent" : "#FFFFFF")
    }
    PathIcon {
        anchors.centerIn: parent
        size: badge.size * 0.78
        lineWidth: badge.state_ === "online" ? 1.7 : 2.4
        path: badge.path
        color: badge.ink
    }
    Accessible.role: Accessible.StaticText
    Accessible.name: state_ === "kept" ? qsTr("Kept on this computer") : state_ === "here" ? qsTr("Here for now")
                   : state_ === "online" ? qsTr("Online only") : state_ === "uploading" ? qsTr("Uploading")
                   : state_ === "fetching" ? qsTr("Coming down") : qsTr("Needs you")
}
