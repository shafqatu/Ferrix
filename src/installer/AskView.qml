import QtQuick
import Ferrix.Ui
import Ferrix.Installer

// The one question: who made it (Ferrix hasn't checked), what it can reach,
// and who gets it. What it says it can reach is what Ferrix really does with
// this kind of package today; nothing is sealed off that isn't.
FocusScope {
    id: view
    required property var info
    signal cancelRequested()
    readonly property var t: Theme.t
    readonly property var c: Theme.c
    readonly property string name: info.name || ""
    readonly property string kind: info.kind || ""
    readonly property bool checked: info.checked === true
    readonly property bool can: checked && info.canInstall === true
    readonly property bool busy: Installer.state === "busy"
    // Only one way is open for each kind today; that one is picked
    property bool everyone: info.forEveryone === true && info.forMe !== true
    onInfoChanged: everyone = info.forEveryone === true && info.forMe !== true
    implicitHeight: col.implicitHeight + 20 + 16
    focus: true
    Keys.onEscapePressed: if (!busy) view.cancelRequested()
    Keys.onReturnPressed: installButton.clicked()
    Keys.onEnterPressed: installButton.clicked()

    readonly property string check: "M5 12l5 5l9-10"
    readonly property string cross: "M6 6l12 12 M18 6L6 18"
    readonly property var reach: kind === "deb"
        ? [{ path: cross, ink: warnInk, text: qsTr("It installs for everyone and its installer runs as administrator: it can change the whole system") },
           { path: check, ink: c.ok, text: qsTr("It can be uninstalled from Applications") }]
        : kind === "appimage"
        ? [{ path: check, ink: c.ok, text: qsTr("Your files and the internet, like other apps you run") },
           { path: cross, ink: c.bad, text: qsTr("It can’t change the system") }]
        : [{ path: check, ink: c.ok, text: qsTr("What its maker allowed it, inside its own sandbox") },
           { path: cross, ink: c.bad, text: qsTr("It can’t change the system") }]

    // The amber warning, by theme (Mono: black on white)
    readonly property color warnBg: c.mono ? "#FFFFFF" : "#FEF3C7"
    readonly property color warnBorder: c.mono ? "#000000" : "#FCD34D"
    readonly property color warnInk: c.mono ? "#000000" : "#B45309"

    Column {
        id: col
        x: 22; y: 20
        width: parent.width - 44
        spacing: 10

        Header {
            width: parent.width
            icon: view.info.icon || ""
            title: !view.checked ? qsTr("Looking at %1…").arg(view.name)
                 : view.can ? qsTr("Install %1?").arg(view.name)
                 : qsTr("%1 can’t be installed").arg(view.name)
            subtitle: [view.name + (view.info.version ? " " + view.info.version : ""), view.info.sizeText || ""].filter(s => s !== "").join(" · ")
        }

        // Why not, in plain words
        Text {
            visible: view.checked && !view.can
            width: parent.width
            wrapMode: Text.Wrap
            text: view.info.reason || ""
            color: view.c.text
            font.family: view.t.font; font.pixelSize: Theme.fs(13)
        }
        Text {
            visible: view.checked && !view.can && (view.info.details || "") !== ""
            width: parent.width
            wrapMode: Text.Wrap
            text: qsTr("Details: %1").arg(view.info.details || "")
            color: view.c.muted
            font.family: view.t.font; font.pixelSize: Theme.fs(12)
        }

        // Who made it
        Rectangle {
            visible: view.can
            width: parent.width
            height: warnText.implicitHeight + 20
            radius: view.c.square ? 0 : 8
            color: view.warnBg
            border.width: 1; border.color: view.warnBorder
            PathIcon {
                x: 12; y: 11
                size: 18; lineWidth: 2
                path: "M12 3l9.5 17h-19z M12 10v4.5 M12 17.5h.01"
                color: view.warnInk
            }
            Text {
                id: warnText
                x: 40; y: 10
                width: parent.width - 52
                wrapMode: Text.Wrap
                textFormat: Text.StyledText
                lineHeight: 1.15
                text: qsTr("<b>Ferrix hasn’t checked who made %1.</b> Install it only if you trust where you downloaded it.").arg(view.name)
                color: view.c.mono ? "#000000" : "#422006"
                font.family: view.t.font; font.pixelSize: Theme.fs(13)
            }
        }
        Text {
            visible: view.can && (view.info.note || "") !== ""
            width: parent.width
            wrapMode: Text.Wrap
            text: view.info.note || ""
            color: view.c.muted
            font.family: view.t.font; font.pixelSize: Theme.fs(12)
        }

        // What it can reach
        Text {
            visible: view.can
            topPadding: 2
            text: qsTr("What %1 can reach").arg(view.name)
            color: view.c.text
            font.family: view.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.DemiBold
        }
        Repeater {
            model: view.can ? view.reach : []
            delegate: Item {
                required property var modelData
                width: col.width
                height: rowText.implicitHeight
                PathIcon { y: 1; size: 16; lineWidth: 2.2; path: modelData.path; color: modelData.ink }
                Text {
                    id: rowText
                    x: 26; width: parent.width - 26
                    wrapMode: Text.Wrap
                    text: modelData.text
                    color: view.c.text
                    font.family: view.t.font; font.pixelSize: Theme.fs(13)
                }
            }
        }

        // Who gets it
        Text {
            visible: view.can
            topPadding: 4
            text: qsTr("Install for")
            color: view.c.text
            font.family: view.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.DemiBold
        }
        Column {
            visible: view.can
            width: parent.width
            spacing: 8
            Accessible.role: Accessible.Grouping
            Accessible.name: qsTr("Install for")
            Radio {
                width: parent.width
                text: Installer.userName ? qsTr("Only me (%1)").arg(Installer.userName) : qsTr("Only me")
                hint: view.info.forMe ? "" : qsTr("This app can only be installed for everyone.")
                enabled: view.info.forMe === true && !view.busy
                checked: !view.everyone
                onClicked: view.everyone = false
            }
            Radio {
                width: parent.width
                text: qsTr("Everyone on this computer (needs an administrator)")
                hint: view.info.forEveryone ? "" : qsTr("This app can only be installed for you.")
                enabled: view.info.forEveryone === true && !view.busy
                checked: view.everyone
                onClicked: view.everyone = true
            }
        }

        Text {
            visible: Installer.error !== ""
            width: parent.width
            wrapMode: Text.Wrap
            text: Installer.error
            color: view.c.bad
            font.family: view.t.font; font.pixelSize: Theme.fs(12)
        }

        Item {
            width: parent.width; height: 34
            Row {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                spacing: 8
                PushButton {
                    text: view.checked && !view.can ? qsTr("Close") : qsTr("Cancel")
                    onClicked: view.cancelRequested()
                }
                PushButton {
                    id: installButton
                    visible: !view.checked || view.can
                    text: qsTr("Install")
                    primary: true
                    enabled: view.can
                    onClicked: if (enabled) Installer.install(view.everyone)
                }
            }
        }
    }
}
