import QtQuick
import Ferrix.Ui
import Ferrix.Lockers

// Making a Linux box: pick a Linux, what it sees of your files (its own
// home, and only the folders you tick), what it can use, and a name. While
// it is made: getting the image, adding your account inside, finding its apps.
Item {
    id: page
    property string system: "ubuntu"
    property string otherImage: ""
    property string name: Boxes.defaultName("ubuntu")
    property bool nameTouched: false
    property var shares: ({})               // folder name → "write" | "read"
    property var uses: ({ windows: true, sound: true, gpu: true, network: true, usb: false, admin: true })
    property var facts: ({})                // the chosen image, from its registry
    readonly property var chosen: Boxes.systems.find(s => s.key === system) || ({})
    readonly property string image: system === "other" ? otherImage.trim() : (chosen.image || "")
    readonly property var spec: ({
        system: system, image: image, name: name.trim(),
        shares: Object.keys(shares).map(f => ({ path: Lockers.homePath() + "/" + f, write: shares[f] === "write" })),
        windows: uses.windows, sound: uses.sound, gpu: uses.gpu, network: uses.network, usb: uses.usb, admin: uses.admin
    })
    readonly property string problem: Boxes.problemWith(spec)
    readonly property var making: Boxes.making
    readonly property var hero: Look.heroOf("#EA580C")

    function pick(key) {
        system = key
        if (!nameTouched) name = Boxes.defaultName(key)
        check()
    }
    function check() {
        facts = ({})
        if (image !== "") Lockers.check(image)
    }
    Component.onCompleted: {
        if (Lockers.homeFolders().includes("Projects")) shares = ({ Projects: "write" })
        check()
    }
    Connections { target: Lockers; function onChecked(ref, f) { if (ref === page.image) page.facts = f } }

    PageHeader {
        id: head
        x: 18; y: 14; width: parent.width - 36
        backButton: true
        onBack: win.go("boxes")
        title: qsTr("New Linux box")
        sub: qsTr("Apps made for another Linux, with their windows on Ferrix’s desktop.")
    }

    // ---- the systems ----
    Grid {
        id: systems
        anchors.top: head.bottom; anchors.topMargin: 12
        x: 18
        width: parent.width - 36
        columns: 4
        spacing: 8
        Repeater {
            model: Boxes.systems
            delegate: Rectangle {
                id: sys
                required property var modelData
                readonly property bool on: page.system === modelData.key
                width: (systems.width - 24) / 4; height: 54
                radius: Look.ir
                color: on ? Look.accentSoft : (sysMouse.containsMouse ? Theme.c.hover : Look.card)
                border.width: on ? 2 : 1
                border.color: on ? Look.accent : Look.cardBorder
                Tile { x: 10; anchors.verticalCenter: parent.verticalCenter; size: 34; letter: sys.modelData.letter; hue: sys.modelData.hue; box: true }
                Column {
                    x: 52; anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 52 - 22
                    Text { width: parent.width; elide: Text.ElideRight; text: sys.modelData.name + (sys.modelData.version ? " " + sys.modelData.version : ""); color: Theme.c.text; font.family: Theme.t.font; font.pixelSize: Theme.fs(12.5); font.weight: Font.DemiBold }
                    Text { width: parent.width; elide: Text.ElideRight; text: sys.modelData.note; color: Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11) }
                }
                Rectangle {
                    visible: sys.on
                    anchors.right: parent.right; anchors.rightMargin: 7; y: 7
                    width: 16; height: 16; radius: Look.square ? 0 : 8
                    color: Look.accentFill
                    PathIcon { anchors.centerIn: parent; path: Look.icons.ok; size: 11; lineWidth: 3.5; color: Look.mono ? Look.paper : "#FFFFFF" }
                }
                MouseArea { id: sysMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: page.pick(sys.modelData.key) }
                Accessible.role: Accessible.RadioButton; Accessible.name: sys.modelData.name; Accessible.checked: sys.on
            }
        }
    }

    // ---- files and uses ----
    Item {
        id: middle
        anchors.top: systems.bottom; anchors.topMargin: 12
        anchors.left: parent.left; anchors.leftMargin: 18
        anchors.right: parent.right; anchors.rightMargin: 18
        anchors.bottom: bottomRow.top; anchors.bottomMargin: 12

        Rectangle {
            id: filesCard
            width: parent.width - usesCard.width - 12; height: parent.height
            radius: Look.heroR
            border.width: 1; border.color: page.hero.border
            gradient: Gradient { GradientStop { position: 0; color: page.hero.a } GradientStop { position: 1; color: page.hero.b } }
            clip: true
            Flickable {
                anchors.fill: parent; anchors.margins: 14
                contentHeight: filesCol.implicitHeight
                clip: true
                Column {
                    id: filesCol
                    width: parent.width
                    spacing: 8
                    Text { text: qsTr("WHAT IT SEES OF YOUR FILES"); color: page.hero.ink; font.family: Theme.t.font; font.pixelSize: Theme.fs(11); font.weight: Font.Bold; font.letterSpacing: 0.8 }
                    Row {
                        spacing: 10
                        Rectangle {
                            width: 40; height: 32; radius: Look.square ? 0 : 5
                            color: Look.mono ? Look.paper : (Theme.t.folderC1 || "#60A5FA")
                            border.width: Look.mono || Look.classic ? 1 : 0; border.color: Look.ink
                            PathIcon { anchors.centerIn: parent; path: Look.icons.term; size: 16; lineWidth: 2.4; color: Look.mono || Look.classic ? Look.ink : "#FFFFFF" }
                        }
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            Text { text: qsTr("Its own home: Linux files › %1").arg(page.name.trim() || "…"); color: Theme.c.text; font.family: Theme.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.DemiBold }
                            Text { text: qsTr("Its apps keep their settings and files here, apart from yours."); color: Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5) }
                        }
                    }
                    Text { text: qsTr("Folders you share with it"); color: Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5); font.weight: Font.DemiBold }
                    Repeater {
                        model: Lockers.homeFolders().filter(f => f !== "Linux files" && f !== "Applications")
                        delegate: Rectangle {
                            id: share
                            required property string modelData
                            readonly property string how: page.shares[modelData] || ""
                            width: filesCol.width; height: 32
                            radius: Look.rowR
                            color: Look.mono ? Look.paper : (Look.dark ? Qt.rgba(1, 1, 1, 0.05) : (Look.unix ? "#D3D6DE" : Qt.rgba(1, 1, 1, 0.75)))
                            border.width: 1; border.color: Look.cardBorder
                            Rectangle {
                                x: 9; anchors.verticalCenter: parent.verticalCenter
                                width: 16; height: 16; radius: Look.square ? 0 : 4
                                color: share.how !== "" ? Look.accentFill : "transparent"
                                border.width: share.how !== "" && !Look.mono ? 0 : 1.5; border.color: Look.mono ? Look.ink : Look.cardBorder
                                PathIcon { anchors.centerIn: parent; visible: share.how !== ""; path: Look.icons.ok; size: 11; lineWidth: 3.5; color: Look.mono ? Look.paper : "#FFFFFF" }
                            }
                            Text { x: 34; anchors.verticalCenter: parent.verticalCenter; text: share.modelData; color: Theme.c.text; font.family: Theme.t.font; font.pixelSize: Theme.fs(12.5) }
                            Text {
                                anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
                                text: share.how === "write" ? qsTr("Read and write") : (share.how === "read" ? qsTr("Read only") : qsTr("Not shared"))
                                color: share.how !== "" ? Look.accent : Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5)
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                // Not shared → read and write → read only → not shared
                                onClicked: {
                                    const next = Object.assign({}, page.shares)
                                    if (share.how === "") next[share.modelData] = "write"
                                    else if (share.how === "write") next[share.modelData] = "read"
                                    else delete next[share.modelData]
                                    page.shares = next
                                }
                            }
                            Accessible.role: Accessible.CheckBox; Accessible.name: share.modelData; Accessible.checked: share.how !== ""
                        }
                    }
                    Rectangle {
                        width: filesCol.width; height: neverText.implicitHeight + 16
                        radius: Look.rowR
                        color: Look.tone("ok").soft
                        border.width: Look.mono ? 1 : 0; border.color: Look.ink
                        Row {
                            x: 10; y: 8; spacing: 8
                            PathIcon { path: Look.icons.lock; size: 15; lineWidth: 2.2; color: Look.tone("ok").ink }
                            Text { id: neverText; width: filesCol.width - 44; wrapMode: Text.Wrap; text: qsTr("Never: the rest of your home folder, Ferrix’s own files, other boxes, your passwords."); color: Look.tone("ok").ink; font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5) }
                        }
                    }
                    Item { width: 1; height: 6 }
                    Text { text: qsTr("When you press Make the box"); color: Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5); font.weight: Font.DemiBold }
                    Row {
                        spacing: 6
                        Repeater {
                            model: [qsTr("Gets the image, after showing its size"), qsTr("Adds your account inside, with sudo"), qsTr("Finds its apps for search and the dock")]
                            delegate: Rectangle {
                                required property string modelData
                                required property int index
                                width: (filesCol.width - 12) / 3; height: 52
                                radius: Look.rowR
                                color: Look.mono ? Look.paper : (Look.dark ? Qt.rgba(1, 1, 1, 0.05) : (Look.unix ? "#D3D6DE" : Qt.rgba(1, 1, 1, 0.75)))
                                border.width: 1; border.color: Look.cardBorder
                                Rectangle {
                                    x: 8; y: 8; width: 20; height: 20; radius: Look.square ? 0 : 10
                                    color: Look.mono ? Look.ink : page.hero.mid
                                    Text { anchors.centerIn: parent; text: String(index + 1); color: Look.mono ? Look.paper : "#FFFFFF"; font.family: Theme.t.font; font.pixelSize: Theme.fs(11); font.weight: Font.Bold }
                                }
                                Text { x: 34; y: 7; width: parent.width - 42; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight; text: modelData; color: Theme.c.text; font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5) }
                            }
                        }
                    }
                }
            }
        }

        Rectangle {
            id: usesCard
            anchors.right: parent.right
            width: 296; height: parent.height
            radius: Look.ir + 2
            color: Look.card
            border.width: 1; border.color: Look.cardBorder
            Column {
                x: 14; y: 12; width: parent.width - 28
                spacing: 4
                Text { text: qsTr("WHAT IT CAN USE"); color: Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11); font.weight: Font.Bold; font.letterSpacing: 0.8; bottomPadding: 4 }
                Repeater {
                    model: [
                        ["windows", "window", qsTr("Windows on your screen"), qsTr("Like any app’s")],
                        ["sound", "sound", qsTr("Sound"), qsTr("The top bar shows the microphone")],
                        ["gpu", "chip", qsTr("Graphics acceleration"), qsTr("For 3D, CAD and video apps")],
                        ["network", "globe", qsTr("Going online"), qsTr("Through the app firewall")],
                        ["usb", "usb", qsTr("USB devices"), qsTr("Off: it can’t see what you plug in")],
                        ["admin", "shield", qsTr("Admin inside the box"), qsTr("sudo works inside the box only")]
                    ]
                    delegate: Item {
                        required property var modelData
                        width: parent.width; height: 40
                        Rectangle {
                            width: 26; height: 26; radius: Look.square ? 0 : 6
                            anchors.verticalCenter: parent.verticalCenter
                            color: Look.iconBg; border.width: Look.mono ? 1 : 0; border.color: Look.ink
                            PathIcon { anchors.centerIn: parent; path: Look.icons[modelData[1]]; size: 15; lineWidth: 2.2; color: Theme.c.text }
                        }
                        Column {
                            x: 36; anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - 36 - 52
                            Text { width: parent.width; elide: Text.ElideRight; text: modelData[2]; color: Theme.c.text; font.family: Theme.t.font; font.pixelSize: Theme.fs(12.5); font.weight: Font.Medium }
                            Text { width: parent.width; elide: Text.ElideRight; text: modelData[0] === "usb" && page.uses.usb ? qsTr("On: it sees USB devices you can use") : modelData[3]; color: Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11) }
                        }
                        Toggle {
                            anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            checked: page.uses[modelData[0]]
                            onToggled: (on) => { const u = Object.assign({}, page.uses); u[modelData[0]] = on; page.uses = u }
                        }
                    }
                }
            }
        }

        // ---- while it is made ----
        Rectangle {
            anchors.fill: parent
            visible: page.making.active === true || (page.making.error || "") !== ""
            radius: Look.heroR
            color: Look.cardSolid
            border.width: 1; border.color: Look.cardBorder
            Column {
                anchors.centerIn: parent
                width: Math.min(460, parent.width - 60)
                spacing: 14
                Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: qsTr("Making %1").arg(page.making.name || ""); color: Theme.c.text; font.family: Theme.t.font; font.pixelSize: Theme.fs(17); font.weight: Font.DemiBold }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 8
                    Repeater {
                        model: [qsTr("Getting the image"), qsTr("Adding your account"), qsTr("Finding its apps")]
                        delegate: Rectangle {
                            id: stepBox
                            required property string modelData
                            required property int index
                            readonly property int step: page.making.step || 0
                            width: 140; height: 54
                            radius: Look.ir
                            color: step > index + 1 ? Look.tone("ok").soft : (step === index + 1 ? Look.accentSoft : "transparent")
                            border.width: 1; border.color: step === index + 1 ? Look.accent : Look.cardBorder
                            Row {
                                anchors.centerIn: parent
                                spacing: 7
                                Rectangle {
                                    width: 20; height: 20; radius: Look.square ? 0 : 10
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: stepBox.step > stepBox.index + 1 ? Look.tone("ok").fill : (stepBox.step === stepBox.index + 1 ? Look.accentFill : Look.track)
                                    Text { anchors.centerIn: parent; text: stepBox.step > stepBox.index + 1 ? "✓" : String(stepBox.index + 1); color: Look.mono ? Look.paper : "#FFFFFF"; font.family: Theme.t.font; font.pixelSize: Theme.fs(11); font.weight: Font.Bold }
                                }
                                Text { anchors.verticalCenter: parent.verticalCenter; width: 92; wrapMode: Text.Wrap; text: modelData; color: Theme.c.text; font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5) }
                            }
                        }
                    }
                }
                Rectangle {
                    visible: (page.making.step || 0) === 1 && (page.making.error || "") === ""
                    width: parent.width; height: 8; radius: 4
                    color: Look.track
                    Rectangle { height: parent.height; radius: 4; width: parent.width * Math.max(0.03, page.making.progress || 0); color: Look.accentFill; Behavior on width { NumberAnimation { duration: Theme.dur } } }
                }
                Text {
                    width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
                    text: (page.making.error || "") !== "" ? page.making.text + " " + page.making.error : (page.making.detail && (page.making.step || 0) === 1 ? page.making.detail : (page.making.text || ""))
                    color: (page.making.error || "") !== "" ? Look.tone("bad").ink : Theme.c.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(12.5)
                }
            }
        }
    }

    // ---- name, size, and Make ----
    Row {
        id: bottomRow
        anchors.bottom: parent.bottom; anchors.bottomMargin: 16
        x: 18; width: parent.width - 36
        spacing: 10
        Text { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Name"); color: Theme.c.text; font.family: Theme.t.font; font.pixelSize: Theme.fs(12.5); font.weight: Font.DemiBold }
        Field { id: nameField; width: 150; text: page.name; onEdited: { page.name = text; page.nameTouched = true } }
        Field {
            visible: page.system === "other"
            width: 250; mono: true
            placeholder: "quay.io/toolbx/ubuntu-toolbox:24.04"
            onEdited: { page.otherImage = text; checkTimer.restart() }
            Timer { id: checkTimer; interval: 600; onTriggered: page.check() }
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            width: bottomRow.width - 150 - (page.system === "other" ? 260 : 0) - makeButton.width - 80
            wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight
            text: page.problem !== "" && page.name.trim() !== "" ? page.problem
                  : page.image === "" ? ""
                  : page.facts.ok === undefined ? qsTr("Asking %1 about %2…").arg(page.image.split("/")[0]).arg(page.image.split("/").pop())
                  : !page.facts.ok ? qsTr("%1: %2").arg(page.image).arg(page.facts.error)
                  : !page.facts.fits ? qsTr("%1 isn’t made for this computer’s chip.").arg(page.image)
                  : qsTr("From %1 · %2 to download (once; boxes made from it later share it).").arg(page.image).arg(Lockers.niceSize(page.facts.size))
            color: page.problem !== "" && page.name.trim() !== "" || (page.facts.ok === false) || (page.facts.fits === false) ? Look.tone("warn").ink : Theme.c.muted
            font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5)
        }
        PushButton {
            id: makeButton
            text: qsTr("Make the box"); primary: true
            enabled: page.problem === "" && page.facts.ok === true && page.facts.fits !== false && page.making.active !== true
            onClicked: Lockers.hasImage(page.image) ? Boxes.make(page.spec)
                       : win.whenDownloading(page.image, page.facts.size ? Lockers.niceSize(page.facts.size) : "", () => Boxes.make(page.spec))
        }
    }
}
