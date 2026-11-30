import QtQuick
import QtQuick.Window
import QtQuick.Effects
import Ferrix.Ui
import Ferrix.Greeter

// The login screen from the design: the wallpaper blurred and dimmed, the
// date and time, the person, a password field, and the Ferrix mark below.
Window {
    id: win
    visible: true
    visibility: Window.FullScreen
    color: "#000000"
    title: "Log in"
    readonly property var t: Theme.t
    property bool largeText: false
    property bool highContrast: false
    property string menu: ""              // "", "power", "a11y"
    property int userIndex: 0
    readonly property var user: Greeter.users[userIndex] || { name: "", fullName: "No accounts yet" }
    readonly property real textScale: largeText ? 1.12 : 1
    readonly property color fg: "#FFFFFF"
    readonly property color fgMuted: Qt.rgba(1, 1, 1, 0.9)
    readonly property color chipBg: Qt.rgba(1, 1, 1, 0.18)
    readonly property color chipBorder: Qt.rgba(1, 1, 1, 0.3)

    // Wallpaper, blurred and dimmed. (Blur is a one-off here: cheap enough even in software.)
    Wallpaper {
        id: wallpaper
        anchors.fill: parent
        anchors.margins: -40
        visible: !Greeter.accelerated   // without a GPU the wallpaper shows as is (the Basic look)
    }
    MultiEffect {
        visible: Greeter.accelerated
        source: wallpaper
        anchors.fill: wallpaper
        blurEnabled: true
        blur: 1.0
        blurMax: 48
        saturation: 0.2
    }
    Rectangle { anchors.fill: parent; color: win.highContrast ? Qt.rgba(0, 0, 0, 0.62) : Qt.rgba(8 / 255, 12 / 255, 28 / 255, 0.42) }

    // Top right: network, battery, accessibility, keyboard layout, power.
    Rectangle {
        id: chips
        anchors { right: parent.right; rightMargin: 16; top: parent.top; topMargin: 14 }
        height: 34; width: chipRow.implicitWidth + 12
        radius: 17; color: win.chipBg; border.width: 1; border.color: win.chipBorder
        Row {
            id: chipRow
            anchors.centerIn: parent
            spacing: 4
            Item {   // network
                width: 24; height: 28
                opacity: Greeter.network.up ? 1 : 0.45
                Canvas {
                    anchors.fill: parent
                    onPaint: { const c = getContext("2d"); c.reset(); c.strokeStyle = win.fg; c.lineWidth = 1.8; c.lineCap = "round"
                        c.beginPath(); c.arc(12, 19, 9.5, Math.PI * 1.2, Math.PI * 1.8); c.stroke()
                        c.beginPath(); c.arc(12, 19, 5.5, Math.PI * 1.2, Math.PI * 1.8); c.stroke()
                        c.beginPath(); c.arc(12, 18.5, 1.2, 0, Math.PI * 2); c.fillStyle = win.fg; c.fill() }
                }
            }
            Row {
                visible: Greeter.battery.present === true
                spacing: 4
                Item { width: 22; height: 28
                    Rectangle { x: 1; y: 10; width: 16; height: 9; radius: 2.5; color: "transparent"; border.width: 1.5; border.color: win.fg }
                    Rectangle { x: 18; y: 13; width: 2; height: 3; radius: 1; color: win.fg }
                    Rectangle { x: 3; y: 12; width: 12 * Math.max(0.05, (Greeter.battery.percent || 0) / 100); height: 5; radius: 1; color: win.fg } }
                Text { anchors.verticalCenter: parent.verticalCenter; text: (Greeter.battery.percent || 0) + "%"; color: win.fg; font.family: win.t.font; font.pixelSize: 13; font.weight: Font.Medium }
            }
            Rectangle {   // accessibility
                width: 28; height: 28; radius: 14
                color: win.menu === "a11y" ? Qt.rgba(1, 1, 1, 0.25) : (a11yMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.12) : "transparent")
                Canvas { anchors.fill: parent
                    onPaint: { const c = getContext("2d"); c.reset(); c.strokeStyle = win.fg; c.lineWidth = 1.8; c.lineCap = "round"; c.lineJoin = "round"
                        c.beginPath(); c.arc(14, 14, 8.5, 0, Math.PI * 2); c.stroke()
                        c.fillStyle = win.fg; c.beginPath(); c.arc(14, 9.5, 1.3, 0, Math.PI * 2); c.fill()
                        c.beginPath(); c.moveTo(10, 12); c.lineTo(14, 13); c.lineTo(18, 12); c.moveTo(14, 13); c.lineTo(14, 16); c.moveTo(12, 20); c.lineTo(14, 16); c.lineTo(16, 20); c.stroke() } }
                MouseArea { id: a11yMouse; anchors.fill: parent; hoverEnabled: true; onClicked: win.menu = win.menu === "a11y" ? "" : "a11y" }
            }
            Text { anchors.verticalCenter: parent.verticalCenter; leftPadding: 4; rightPadding: 4; text: Greeter.keyboardLayout; color: win.fg; font.family: win.t.font; font.pixelSize: 12; font.weight: Font.DemiBold }
            Rectangle {   // power
                width: 28; height: 28; radius: 14
                color: win.menu === "power" ? Qt.rgba(1, 1, 1, 0.25) : (powerMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.12) : "transparent")
                Canvas { anchors.fill: parent
                    onPaint: { const c = getContext("2d"); c.reset(); c.strokeStyle = win.fg; c.lineWidth = 2; c.lineCap = "round"
                        c.beginPath(); c.moveTo(14, 7); c.lineTo(14, 13); c.stroke()
                        c.beginPath(); c.arc(14, 15, 6.5, Math.PI * 1.25, Math.PI * 1.75, true); c.stroke() } }
                MouseArea { id: powerMouse; anchors.fill: parent; hoverEnabled: true; onClicked: win.menu = win.menu === "power" ? "" : "power" }
            }
        }
    }

    // Power menu
    Glass {
        visible: win.menu === "power"
        kind: "pop"
        anchors { right: parent.right; rightMargin: 16; top: chips.bottom; topMargin: 6 }
        width: 200; height: 74
        Column {
            anchors.fill: parent; anchors.margins: 5
            Repeater {
                model: [{ label: "Restart", act: () => Greeter.restart() }, { label: "Shut down", act: () => Greeter.shutDown() }]
                delegate: Rectangle {
                    required property var modelData
                    width: parent.width; height: 32; radius: win.t.popRadius > 0 ? 5 : 0
                    color: pm.containsMouse ? win.t.hover : "transparent"
                    Text { x: 10; anchors.verticalCenter: parent.verticalCenter; text: modelData.label; color: win.t.text; font.family: win.t.font; font.pixelSize: 13 }
                    MouseArea { id: pm; anchors.fill: parent; hoverEnabled: true; onClicked: { win.menu = ""; modelData.act() } }
                }
            }
        }
    }
    // Accessibility menu
    Glass {
        visible: win.menu === "a11y"
        kind: "pop"
        anchors { right: parent.right; rightMargin: 64; top: chips.bottom; topMargin: 6 }
        width: 290; height: 108
        Column {
            anchors.fill: parent; anchors.margins: 12
            Repeater {
                model: [{ label: "Larger text", hint: "Makes this screen easier to read", key: "large" }, { label: "High contrast", hint: "Darkens the background behind text", key: "contrast" }]
                delegate: Row {
                    required property var modelData
                    width: parent.width; height: 42; spacing: 10
                    Column { width: parent.width - 50; anchors.verticalCenter: parent.verticalCenter
                        Text { text: modelData.label; color: win.t.text; font.family: win.t.font; font.pixelSize: 13; font.weight: Font.Medium }
                        Text { text: modelData.hint; color: win.t.muted; font.family: win.t.font; font.pixelSize: 11 } }
                    FSwitch { anchors.verticalCenter: parent.verticalCenter; checked: modelData.key === "large" ? win.largeText : win.highContrast
                        onToggled: (on) => { if (modelData.key === "large") win.largeText = on; else win.highContrast = on } }
                }
            }
        }
    }

    // Centre: date, time, person, password.
    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -20
        spacing: 6
        scale: win.textScale
        Text { anchors.horizontalCenter: parent.horizontalCenter; text: Greeter.dateText; color: win.fg; font.family: win.t.font; font.pixelSize: 20; font.weight: Font.Medium; style: Text.Raised; styleColor: Qt.rgba(0, 0, 0, 0.3) }
        Text { anchors.horizontalCenter: parent.horizontalCenter; text: Greeter.timeText; color: win.fg; font.family: win.t.font; font.pixelSize: 104; font.weight: Font.DemiBold; font.letterSpacing: -2; lineHeight: 0.95; style: Text.Raised; styleColor: Qt.rgba(0, 0, 0, 0.3) }
        Item { width: 1; height: 110 }

        // Other people, when there are several.
        Row {
            visible: Greeter.users.length > 1
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 8
            Repeater {
                model: Greeter.users
                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    height: 28; width: userText.implicitWidth + 20; radius: 14
                    color: index === win.userIndex ? Qt.rgba(1, 1, 1, 0.3) : Qt.rgba(1, 1, 1, 0.12)
                    border.width: 1; border.color: win.chipBorder
                    Text { id: userText; anchors.centerIn: parent; text: modelData.fullName; color: win.fg; font.family: win.t.font; font.pixelSize: 12; font.weight: Font.Medium }
                    MouseArea { anchors.fill: parent; onClicked: { win.userIndex = index; Greeter.cancel(); password.text = ""; password.forceActiveFocus() } }
                }
            }
        }
        Item { width: 1; height: Greeter.users.length > 1 ? 10 : 0 }

        Avatar { anchors.horizontalCenter: parent.horizontalCenter; name: win.user.fullName; size: 84; ring: Qt.rgba(1, 1, 1, 0.7) }
        Item { width: 1; height: 2 }
        Text { anchors.horizontalCenter: parent.horizontalCenter; text: win.user.fullName; color: win.fg; font.family: win.t.font; font.pixelSize: 18; font.weight: Font.DemiBold; style: Text.Raised; styleColor: Qt.rgba(0, 0, 0, 0.3) }
        Item { width: 1; height: 4 }

        Row {
            id: field
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 8
            // Shake on a wrong password.
            SequentialAnimation on x {
                id: shake
                running: false
                NumberAnimation { to: 6; duration: 50 } NumberAnimation { to: -6; duration: 50 } NumberAnimation { to: 4; duration: 50 } NumberAnimation { to: 0; duration: 50 }
            }
            Rectangle {
                width: 240; height: 38; radius: 19
                color: Qt.rgba(1, 1, 1, 0.22); border.width: 1; border.color: Qt.rgba(1, 1, 1, 0.45)
                TextInput {
                    id: password
                    anchors.fill: parent; anchors.leftMargin: 16; anchors.rightMargin: 16
                    verticalAlignment: TextInput.AlignVCenter
                    echoMode: Greeter.state === "prompt" && Greeter.prompt !== "" ? TextInput.Normal : TextInput.Password
                    passwordCharacter: "•"
                    color: win.fg; font.family: win.t.font; font.pixelSize: 14
                    focus: true
                    enabled: Greeter.state !== "busy" && Greeter.state !== "starting" && Greeter.users.length > 0
                    onAccepted: win.submit()
                    Keys.onEscapePressed: { text = ""; Greeter.cancel() }
                    Text {
                        visible: password.text === "" && !password.activeFocus
                        anchors.verticalCenter: parent.verticalCenter
                        text: Greeter.state === "prompt" && Greeter.prompt !== "" ? Greeter.prompt : "Password"
                        color: win.fgMuted; font.family: win.t.font; font.pixelSize: 14
                    }
                }
            }
            Rectangle {
                width: 38; height: 38; radius: 19
                color: goMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.4) : Qt.rgba(1, 1, 1, 0.28); border.width: 1; border.color: Qt.rgba(1, 1, 1, 0.45)
                Canvas { anchors.fill: parent
                    onPaint: { const c = getContext("2d"); c.reset(); c.strokeStyle = win.fg; c.lineWidth = 2.4; c.lineCap = "round"; c.lineJoin = "round"
                        c.beginPath(); c.moveTo(12, 19); c.lineTo(26, 19); c.moveTo(20, 13); c.lineTo(26, 19); c.lineTo(20, 25); c.stroke() } }
                MouseArea { id: goMouse; anchors.fill: parent; hoverEnabled: true; onClicked: win.submit() }
            }
        }
        Item { width: 1; height: 4 }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 360; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
            text: Greeter.state === "error" ? Greeter.message : (Greeter.state === "starting" ? "Starting your desktop…" : (Greeter.state === "busy" ? "Checking…" : (Greeter.users.length === 0 ? "No one can log in yet: this image has no user accounts." : "")))
            color: win.fg; font.family: win.t.font; font.pixelSize: 12; font.weight: Font.Medium
        }
    }

    function submit() {
        if (Greeter.state === "busy" || Greeter.state === "starting") return
        if (Greeter.state === "prompt") { Greeter.answer(password.text); password.text = ""; return }
        if (password.text === "") return
        Greeter.login(win.user.name, password.text)
        password.text = ""
    }
    Connections {
        target: Greeter
        function onStateChanged() { if (Greeter.state === "error") { shake.restart(); password.forceActiveFocus() } }
    }

    // Bottom: the mark and a line about the build.
    Mark { anchors { bottom: parent.bottom; bottomMargin: 74; horizontalCenter: parent.horizontalCenter } size: 88; metal: true }
    Rectangle {
        anchors { bottom: parent.bottom; bottomMargin: 28; horizontalCenter: parent.horizontalCenter }
        width: buildRow.implicitWidth + 28; height: 30; radius: 15
        color: win.chipBg; border.width: 1; border.color: win.chipBorder
        Row {
            id: buildRow
            anchors.centerIn: parent; spacing: 8
            Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 8; height: 8; radius: 4; color: Greeter.developmentBuild ? "#FBBF24" : "#4ADE80" }
            Text { text: Greeter.developmentBuild ? Greeter.version + " · not verified, test account enabled" : Greeter.version; color: win.fg; font.family: win.t.font; font.pixelSize: 12; font.weight: Font.Medium }
        }
    }

    // Click anywhere else closes the menus.
    MouseArea { anchors.fill: parent; z: -1; onClicked: win.menu = "" }
}
