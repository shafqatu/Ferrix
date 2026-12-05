import QtQuick
import Ferrix.Ui
import Ferrix.Lockers

// One Linux box: its apps (each on the dock and in search, or not, with a
// badge naming the box), its commands for Ferrix Terminal, adding software
// from its own Linux, where its files are, and a terminal inside it.
Item {
    id: page
    property string name: ""
    readonly property var row: Lockers.totals.all >= 0 ? Lockers.item(name) : ({})
    property bool terminal: false
    readonly property var hero: Look.heroOf(row.hue || "#E95420")
    readonly property var uses: []

    PageHeader {
        id: head
        x: 18; y: 14; width: parent.width - 36
        backButton: true
        onBack: win.go("boxes")
        showTile: true; box: true; letter: page.row.letter || "?"; hue: page.row.hue || "#64748B"
        title: page.name
        sub: qsTr("%1 · Linux box · %2").arg(page.row.system || page.row.image || "").arg(page.row.running ? qsTr("running for %1").arg(page.row.since) : qsTr("stopped"))
        PushButton { text: page.terminal ? qsTr("Hide terminal") : qsTr("Terminal in it"); onClicked: page.terminal = !page.terminal }
        PushButton { text: page.row.running ? qsTr("Stop") : qsTr("Start"); onClicked: page.row.running ? Lockers.stop(page.name) : Lockers.start(page.name) }
        PushButton { text: qsTr("Remove…"); danger: true; onClicked: win.askRemove(page.row) }
    }

    Item {
        id: body
        anchors.top: head.bottom; anchors.topMargin: 12
        anchors.left: parent.left; anchors.leftMargin: 18
        anchors.right: parent.right; anchors.rightMargin: 18
        anchors.bottom: term.visible ? term.top : parent.bottom
        anchors.bottomMargin: term.visible ? 10 : 16

        // ---- left: its apps, its commands, more software ----
        Flickable {
            id: leftFlick
            width: Math.min(440, body.width * 0.56); height: parent.height
            contentHeight: leftCol.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: leftCol
                width: leftFlick.width - 12
                spacing: 10

                Rectangle {
                    width: parent.width
                    height: appsCol.implicitHeight
                    radius: Look.ir + 2
                    color: Look.card
                    border.width: 1; border.color: Look.cardBorder
                    clip: true
                    Column {
                        id: appsCol
                        width: parent.width
                        Item {
                            width: parent.width; height: 32
                            Text { x: 12; anchors.verticalCenter: parent.verticalCenter; text: Boxes.scanning ? qsTr("Looking for its apps…") : qsTr("Apps in this box"); color: Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5); font.weight: Font.DemiBold }
                            Text { x: parent.width - 104; width: 46; horizontalAlignment: Text.AlignHCenter; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Dock"); color: Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5); font.weight: Font.DemiBold }
                            Text { x: parent.width - 56; width: 46; horizontalAlignment: Text.AlignHCenter; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Search"); color: Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5); font.weight: Font.DemiBold }
                            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Look.line }
                        }
                        Repeater {
                            model: Boxes.apps
                            delegate: Item {
                                id: app
                                required property string key
                                required property string name
                                required property string comment
                                required property string iconPath
                                required property bool dock
                                required property bool search
                                required property string letter
                                required property string hue
                                width: appsCol.width; height: 48
                                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Look.line }
                                Item {
                                    x: 12; anchors.verticalCenter: parent.verticalCenter
                                    width: 30; height: 30
                                    Image { anchors.fill: parent; visible: app.iconPath !== ""; source: app.iconPath !== "" ? "file://" + app.iconPath : ""; sourceSize: Qt.size(60, 60); fillMode: Image.PreserveAspectFit; smooth: true }
                                    Tile { visible: app.iconPath === ""; size: 30; letter: app.letter; hue: app.hue }
                                    Tile { x: 18; y: 18; size: 15; box: false; letter: page.row.letter || "?"; hue: page.row.hue || "#64748B"; border.width: 1.5; border.color: Look.cardSolid }
                                }
                                Column {
                                    x: 52; anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width - 52 - 112
                                    Text { width: parent.width; elide: Text.ElideRight; text: app.name; color: Theme.c.text; font.family: Theme.t.font; font.pixelSize: Theme.fs(12.5); font.weight: Font.DemiBold }
                                    Text { width: parent.width; elide: Text.ElideRight; text: app.comment; color: Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11) }
                                }
                                Toggle { x: parent.width - 104 + 8; anchors.verticalCenter: parent.verticalCenter; checked: app.dock; onToggled: (on) => Boxes.setApp(app.key, on, on || app.search) }
                                Toggle { x: parent.width - 56 + 8; anchors.verticalCenter: parent.verticalCenter; checked: app.search; onToggled: (on) => Boxes.setApp(app.key, app.dock && on, on) }
                            }
                        }
                        Text {
                            visible: !Boxes.scanning && Boxes.apps.count === 0
                            x: 12; width: parent.width - 24
                            topPadding: 10; bottomPadding: 12
                            wrapMode: Text.Wrap
                            text: page.row.running ? qsTr("No apps with windows in it yet. Add some below.") : qsTr("Start the box to see its apps.")
                            color: Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(12)
                        }
                        // Commands for Ferrix Terminal
                        Item {
                            width: parent.width; height: cmdFlow.implicitHeight + 20
                            Flow {
                                id: cmdFlow
                                x: 12; y: 10; width: parent.width - 24
                                spacing: 6
                                Row {
                                    spacing: 6; height: 24
                                    PathIcon { anchors.verticalCenter: parent.verticalCenter; path: Look.icons.term; size: 15; lineWidth: 2.2; color: Theme.c.text }
                                    Text { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Commands for Ferrix Terminal:"); color: Theme.c.text; font.family: Theme.t.font; font.pixelSize: Theme.fs(12) }
                                }
                                Repeater {
                                    model: Boxes.commands
                                    delegate: Pill {
                                        required property string modelData
                                        height: 24
                                        tone: "info"; text: modelData + "  ✕"
                                        Accessible.role: Accessible.Button
                                        Accessible.name: qsTr("Remove %1").arg(modelData)
                                        Accessible.onPressAction: Boxes.removeCommand(modelData)
                                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: Boxes.removeCommand(parent.modelData) }
                                    }
                                }
                                Field { width: 120; mono: true; placeholder: qsTr("add one"); onAccepted: { Boxes.addCommand(text); text = "" } }
                            }
                        }
                    }
                }

                // Add software from the box's own Linux
                Text { text: qsTr("Add software from %1").arg(page.row.system || qsTr("its Linux")); color: Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(12); font.weight: Font.DemiBold }
                Row {
                    spacing: 8
                    Field { id: pkgField; width: leftCol.width - 90; placeholder: qsTr("A program or package, such as freecad"); onAccepted: Boxes.findPackages(text) }
                    PushButton { text: qsTr("Find"); enabled: Boxes.packageManager !== "" && page.row.running; onClicked: Boxes.findPackages(pkgField.text) }
                }
                Text {
                    visible: !!(Boxes.finding || (pkgField.text !== "" && (Boxes.found || []).length === 0))
                    text: Boxes.finding ? qsTr("Asking %1’s software…").arg(page.row.system) : qsTr("Press Find (or Enter).")
                    color: Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5)
                }
                Repeater {
                    model: Boxes.found
                    delegate: Rectangle {
                        required property var modelData
                        width: leftCol.width; height: 46
                        radius: Look.ir
                        color: Look.card
                        border.width: 1; border.color: Look.cardBorder
                        Column {
                            x: 12; anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - 12 - 100
                            Text { width: parent.width; elide: Text.ElideRight; text: modelData.name; color: Theme.c.text; font.family: Theme.t.font; font.pixelSize: Theme.fs(12.5); font.weight: Font.DemiBold }
                            Text { width: parent.width; elide: Text.ElideRight; text: modelData.summary; color: Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11) }
                        }
                        PushButton {
                            anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Install"); fontSize: 12; primary: true
                            enabled: !Boxes.installing.running
                            onClicked: Boxes.install(modelData.name)
                        }
                    }
                }
                Rectangle {
                    visible: Boxes.installing.name !== undefined && Boxes.installing.box === page.name
                    width: leftCol.width; height: 150
                    radius: Look.ir
                    color: Look.code
                    border.width: 1; border.color: Boxes.installing.running ? Look.accent : (Boxes.installing.ok ? Look.cardBorder : Look.tone("bad").ink)
                    Text {
                        id: instTitle
                        x: 10; y: 8
                        text: Boxes.installing.running ? qsTr("Installing %1…").arg(Boxes.installing.name) : (Boxes.installing.ok ? qsTr("%1 is installed").arg(Boxes.installing.name) : qsTr("%1 wasn’t installed").arg(Boxes.installing.name))
                        color: Theme.c.text; font.family: Theme.t.font; font.pixelSize: Theme.fs(12); font.weight: Font.DemiBold
                    }
                    Flickable {
                        id: logFlick
                        anchors.top: instTitle.bottom; anchors.topMargin: 6
                        x: 10; width: parent.width - 20; height: parent.height - 36
                        contentHeight: logText.implicitHeight
                        clip: true
                        onContentHeightChanged: contentY = Math.max(0, contentHeight - height)
                        Text { id: logText; width: parent.width; wrapMode: Text.WrapAnywhere; textFormat: Text.PlainText; text: (Boxes.installing.log || "").split("\n").slice(-60).join("\n"); color: Theme.c.muted; font.family: Theme.t.monoFont; font.pixelSize: Theme.fs(10.5) }
                    }
                }
                Text {
                    width: leftCol.width; wrapMode: Text.Wrap
                    text: qsTr("Ferrix itself stays sealed: what you add here lives in the box and goes away with it.")
                    color: Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5)
                }
            }
        }
        ScrollBar { flickable: leftFlick; anchors.left: leftFlick.right; anchors.leftMargin: -10; anchors.top: leftFlick.top; anchors.bottom: leftFlick.bottom; width: 10 }

        // ---- right: where its things are, what it can use ----
        Rectangle {
            anchors.left: leftFlick.right; anchors.leftMargin: 12
            anchors.right: parent.right
            height: parent.height
            radius: Look.heroR
            border.width: 1; border.color: page.hero.border
            gradient: Gradient { GradientStop { position: 0; color: page.hero.a } GradientStop { position: 1; color: page.hero.b } }
            clip: true
            Flickable {
                anchors.fill: parent; anchors.margins: 14
                contentHeight: rightCol.implicitHeight
                clip: true
                Column {
                    id: rightCol
                    width: parent.width
                    spacing: 10
                    Text { text: qsTr("WHERE ITS THINGS ARE"); color: page.hero.ink; font.family: Theme.t.font; font.pixelSize: Theme.fs(11); font.weight: Font.Bold; font.letterSpacing: 0.8 }
                    Rectangle {
                        width: parent.width; height: homeCol.implicitHeight + 18
                        radius: Look.ir
                        color: Look.cardSolid
                        border.width: 1; border.color: Look.cardBorder
                        Column {
                            id: homeCol
                            x: 11; y: 9; width: parent.width - 22
                            spacing: 4
                            Row {
                                spacing: 7
                                PathIcon { path: Look.icons.folder; size: 15; lineWidth: 2.2; color: Theme.c.text; anchors.verticalCenter: parent.verticalCenter }
                                Text { text: qsTr("Its home"); color: Theme.c.text; font.family: Theme.t.font; font.pixelSize: Theme.fs(12.5); font.weight: Font.DemiBold }
                            }
                            Text { width: parent.width; elide: Text.ElideMiddle; text: (page.row.boxHome || Boxes.homeOf(page.name)).replace(Lockers.homePath(), "~"); color: Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5) }
                            Text {
                                text: qsTr("Open in Files")
                                color: Look.accent; font.family: Theme.t.font; font.pixelSize: Theme.fs(12)
                                Accessible.role: Accessible.Button; Accessible.name: qsTr("Open in Files")
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: Qt.openUrlExternally("file://" + (page.row.boxHome || Boxes.homeOf(page.name))) }
                            }
                        }
                    }
                    WallsMini { width: parent.width; name: page.name }
                    // The Debian apps box and the Fedora box: their apps use the
                    // microphone and cameras without asking (the top bar's light
                    // shows it); this turns that off for the whole box
                    Rectangle {
                        visible: (page.row.appsBox || "") !== ""
                        width: parent.width; height: micCol.implicitHeight + 18
                        radius: Look.ir
                        color: Look.cardSolid
                        border.width: 1; border.color: Look.cardBorder
                        Column {
                            id: micCol
                            x: 11; y: 9; width: parent.width - 22 - micToggle.width - 10
                            spacing: 3
                            Row {
                                spacing: 7
                                PathIcon { path: "M12 3a3 3 0 0 0-3 3v6a3 3 0 0 0 6 0V6a3 3 0 0 0-3-3z M5 11a7 7 0 0 0 14 0 M12 18v3"; size: 15; lineWidth: 2.2; color: Theme.c.text; anchors.verticalCenter: parent.verticalCenter }
                                Text { text: qsTr("Microphone and cameras"); color: Theme.c.text; font.family: Theme.t.font; font.pixelSize: Theme.fs(12.5); font.weight: Font.DemiBold }
                            }
                            Text {
                                width: parent.width; wrapMode: Text.Wrap
                                text: Boxes.changingWalls.running && Boxes.changingWalls.box === page.name ? qsTr("Changing the box… its apps restart.")
                                    : (page.row.uses || []).indexOf("mic") >= 0 ? qsTr("Its apps use them without asking each time; the top bar’s light shows when.")
                                    : qsTr("Off: its apps can play sound but can’t listen or see.")
                                color: Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5)
                            }
                        }
                        Toggle {
                            id: micToggle
                            anchors.right: parent.right; anchors.rightMargin: 11; anchors.verticalCenter: parent.verticalCenter
                            enabled: !Boxes.changingWalls.running
                            checked: (page.row.uses || []).indexOf("mic") >= 0
                            onToggled: (on) => Boxes.setMicAndCamera(page.name, on)
                        }
                    }
                    Text { text: qsTr("ON YOUR DOCK AND IN SEARCH"); color: page.hero.ink; font.family: Theme.t.font; font.pixelSize: Theme.fs(11); font.weight: Font.Bold; font.letterSpacing: 0.8; topPadding: 4 }
                    // The box's apps as the dock shows them: their own icon, the box's badge
                    Rectangle {
                        width: Math.max(220, dockRow.implicitWidth + 24); height: 66
                        radius: Look.square ? 0 : Theme.t.dockRadius
                        color: Look.mono ? Look.paper : (Look.dark ? "#26262A" : Theme.t.dockSolid)
                        border.width: 1; border.color: Look.mono ? Look.ink : Theme.t.dockBorder
                        Row {
                            id: dockRow
                            anchors.centerIn: parent
                            spacing: 10
                            Repeater {
                                model: Boxes.apps
                                delegate: AppIcon {
                                    required property string key
                                    required property string icon
                                    required property string iconPath
                                    required property bool dock
                                    visible: dock
                                    width: visible ? 46 : 0
                                    size: 46
                                    appId: "ferrix-box-" + page.name + "-" + key
                                    icon: iconPath !== "" ? iconPath : icon
                                    badge: page.row.letter || ""
                                    badgeColor: page.row.hue || "#64748B"
                                }
                            }
                        }
                        Text {
                            anchors.centerIn: parent
                            visible: dockRow.implicitWidth < 10
                            text: qsTr("Nothing on the dock yet")
                            color: Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5)
                        }
                    }
                    Text {
                        width: parent.width; wrapMode: Text.Wrap
                        text: {
                            if (Boxes.scanning || Boxes.apps.count < 0) return qsTr("Looking…")
                            let docked = 0, found = 0
                            for (let i = 0; i < Boxes.apps.count; ++i) { const a = Boxes.apps.get(i); if (a.dock) ++docked; if (a.search) ++found }
                            return qsTr("%1 on the dock, %2 in search (press the Super key and type its name).").arg(docked).arg(found)
                        }
                        color: Theme.c.text; font.family: Theme.t.font; font.pixelSize: Theme.fs(12)
                    }
                    Text {
                        width: parent.width; wrapMode: Text.Wrap
                        text: qsTr("Apps from the box start through ferrix-box, which starts the box first when needed. Their windows and icons carry the box’s badge.")
                        color: Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5)
                    }
                }
            }
        }
    }

    Loader {
        id: term
        visible: page.terminal
        active: visible
        anchors.left: parent.left; anchors.leftMargin: 18
        anchors.right: parent.right; anchors.rightMargin: 18
        anchors.bottom: parent.bottom; anchors.bottomMargin: 16
        height: visible ? Math.min(260, parent.height * 0.45) : 0
        sourceComponent: Component {
            TermPane {
                command: Boxes.terminalCommand(page.name)
                title: qsTr("Inside %1").arg(page.name)
                note: qsTr("sudo here works inside the box only")
                onCloseAsked: page.terminal = false
            }
        }
    }
}
