import QtQuick
import QtQuick.Effects

// An app's icon for the current theme. Ferrix's own apps show their
// illustrated drawing (FxIcon, branding/icons: one drawing, painted the way
// each theme paints), so the dock and launcher look designed in every theme.
// Other apps keep their own icon on a tinted tile; Mono shows it in black and
// white and Unix Classic in muted colours, so it doesn't shout over the rest.
Item {
    id: tile
    property string appId: ""
    property string icon: ""
    property int size: 48
    property int radius: Theme.t.tileRadius
    readonly property var t: Theme.t
    width: size; height: size

    // Ferrix's apps and their drawings (desktop id → FxIcon id)
    readonly property var drawings: ({
        "org.ferrix.Files": "files", "org.ferrix.Notes": "notes", "org.ferrix.Terminal": "terminal",
        "org.ferrix.ControlPanel": "controlpanel", "org.ferrix.TaskManager": "taskmanager", "org.ferrix.Console": "console",
        "org.ferrix.DiskUsage": "diskusage", "org.ferrix.Calculator": "calculator", "org.ferrix.Mail": "mail",
        "org.ferrix.Passwords": "passwords", "org.ferrix.PDFMason": "pdfmason", "org.ferrix.Installer": "installer",
        "org.ferrix.NetworkMonitor": "netmonitor", "org.ferrix.Downloads": "downloadmanager", "org.ferrix.Screenshot": "screenshot", "org.ferrix.Whiteboard": "whiteboard", "user-trash": "trash", "user-trash-full": "trash", "trash": "trash"
    })
    readonly property string drawing: drawings[appId.replace(/\.desktop$/, "")] || drawings[icon] || ""
    // True when the illustrated drawing shows (a Ferrix app, and the picture is installed)
    readonly property bool illustrated: fx.available

    FxIcon {
        id: fx
        anchors.fill: parent
        size: tile.size
        iconId: tile.drawing
    }

    // Everything else: the app's own icon on a tile tinted from its id
    readonly property var palette: ["#DBEAFE", "#E0E7FF", "#FCE7F3", "#FEE2E2", "#FFEDD5", "#DCFCE7", "#CCFBF1", "#E2E8F0", "#FEF3C7", "#EDE9FE"]
    function tint(id) {
        let h = 0
        for (let i = 0; i < id.length; i++) h = (h * 31 + id.charCodeAt(i)) & 0x7fffffff
        return palette[h % palette.length]
    }
    Item {
        anchors.fill: parent
        visible: !fx.available
        Rectangle {
            anchors.fill: parent
            radius: tile.radius
            color: tile.t.iconMono ? "#FFFFFF" : (tile.t.dark ? Qt.rgba(1, 1, 1, 0.14) : tile.tint(tile.appId))
            border.width: 1
            border.color: tile.t.tileBorder
            Rectangle {   // gel gloss
                visible: tile.t.tileGloss === true
                anchors.fill: parent; anchors.margins: 1; radius: Math.max(0, tile.radius - 1)
                gradient: Gradient { GradientStop { position: 0; color: Qt.rgba(1, 1, 1, 0.8) } GradientStop { position: 0.49; color: Qt.rgba(1, 1, 1, 0.2) } GradientStop { position: 0.51; color: Qt.rgba(1, 1, 1, 0) } GradientStop { position: 1; color: Qt.rgba(1, 1, 1, 0) } }
            }
            Item {   // bevel for the classic themes
                visible: tile.t.bevel === true
                anchors.fill: parent; anchors.margins: 1
                Rectangle { anchors { left: parent.left; right: parent.right; top: parent.top } height: 1; color: tile.t.bevelLight }
                Rectangle { anchors { left: parent.left; top: parent.top; bottom: parent.bottom } width: 1; color: tile.t.bevelLight }
                Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: tile.t.bevelDark }
                Rectangle { anchors { right: parent.right; top: parent.top; bottom: parent.bottom } width: 1; color: tile.t.bevelDark }
            }
        }
        Image {
            id: picture
            anchors.centerIn: parent
            width: Math.round(tile.size * 0.62); height: width
            source: tile.icon !== "" ? "image://themeicon/" + tile.icon : ""   // every Ferrix program registers this provider
            sourceSize: Qt.size(width * 2, height * 2)
            smooth: true
            asynchronous: true
            readonly property bool toned: tile.t.style === "mono" || tile.t.style === "unix"
            layer.enabled: toned
            layer.effect: MultiEffect {
                saturation: tile.t.style === "mono" ? -1 : -0.45
                contrast: tile.t.style === "mono" ? 0.55 : 0
            }
        }
    }
}
