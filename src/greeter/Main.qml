import QtQuick
import QtQuick.Window
import Ferrix.Ui
import Ferrix.Greeter

// The login screen in steel and gold, as designed: brushed dark steel lit
// from above in gold, a large clock, and a dark-glass card with a gold ring
// around the person's picture, a gold-edged password field and a polished
// gold Sign in button. The same in every theme: it shows before one loads.
Window {
    id: win
    visible: true
    visibility: Window.FullScreen
    color: "#0E0F12"
    title: "Log in"
    readonly property var t: Theme.t
    property bool largeText: false
    property bool highContrast: false
    property string menu: ""              // "", "power", "a11y"
    property int userIndex: 0
    readonly property var user: Greeter.users[userIndex] || { name: "", fullName: "No accounts yet" }
    readonly property real textScale: largeText ? 1.12 : 1

    // Steel and gold
    readonly property color silver: "#F3F4F6"
    readonly property color silverMuted: highContrast ? "#E6E9EE" : "#AEB4BE"
    readonly property color steelLine: Qt.rgba(1, 1, 1, 0.14)
    readonly property color steelFill: Qt.rgba(1, 1, 1, 0.06)
    readonly property color gold: "#DDAE48"
    readonly property color goldLight: "#FBE6A0"
    readonly property color goldDark: "#865A10"
    readonly property color goldInk: "#2A1C05"
    readonly property string displayFont: "Sora"

    Image {
        anchors.fill: parent
        source: "file:///usr/share/ferrix/login.png"
        fillMode: Image.PreserveAspectCrop
        // Decoded at the screen's own pixels, so it stays sharp at 200%
        sourceSize.width: Math.round(win.width * Screen.devicePixelRatio); sourceSize.height: Math.round(win.height * Screen.devicePixelRatio)
    }
    Rectangle { anchors.fill: parent; visible: win.highContrast; color: Qt.rgba(0, 0, 0, 0.45) }

    // Click anywhere else closes the menus.
    MouseArea { anchors.fill: parent; onClicked: win.menu = "" }

    // ---- top left: the clock ----------------------------------------------------
    Column {
        anchors { left: parent.left; leftMargin: 48; top: parent.top; topMargin: 40 }
        spacing: 4
        scale: win.textScale; transformOrigin: Item.TopLeft
        Text { text: Greeter.timeText; color: win.silver; font.family: win.displayFont; font.pixelSize: Theme.fs(72); font.weight: Font.Medium; font.letterSpacing: -1 }
        Text { text: Greeter.dateText; color: win.silverMuted; font.family: win.t.font; font.pixelSize: Theme.fs(18) }
    }

    // ---- top right: the mark, network and battery --------------------------------
    Row {
        anchors { right: parent.right; rightMargin: 40; top: parent.top; topMargin: 40 }
        spacing: 16
        Row {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 12
            Text {
                anchors.verticalCenter: parent.verticalCenter
                visible: Greeter.battery.present === true
                text: (Greeter.battery.percent || 0) + "%"
                color: win.silverMuted; font.family: win.t.font; font.pixelSize: Theme.fs(13)
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: Greeter.network.up ? "Online" : "Offline"
                color: win.silverMuted; font.family: win.t.font; font.pixelSize: Theme.fs(13)
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: Greeter.keyboardLayout
                color: win.silverMuted; font.family: win.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.DemiBold
            }
        }
        Mark { anchors.verticalCenter: parent.verticalCenter; size: 44; finish: "steelGold" }
    }

    // ---- centre: the sign-in card --------------------------------------------------
    Rectangle {
        id: card
        anchors.centerIn: parent
        anchors.verticalCenterOffset: 20
        width: 340 * win.textScale
        height: cardColumn.implicitHeight + 48
        radius: 16
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.rgba(1, 1, 1, 0.08) }
            GradientStop { position: 1; color: Qt.rgba(1, 1, 1, 0.03) }
        }
        border.width: 1; border.color: win.steelLine
        Rectangle { anchors.fill: parent; anchors.margins: 1; radius: 15; color: "transparent"; border.width: 1; border.color: Qt.rgba(1, 1, 1, 0.05) }
        MouseArea { anchors.fill: parent }   // clicks on the card stay on it

        Column {
            id: cardColumn
            x: 24; y: 24
            width: parent.width - 48
            spacing: 12

            // Other people, when there are several
            Flow {
                visible: Greeter.users.length > 1
                width: parent.width
                spacing: 6
                Repeater {
                    model: Greeter.users
                    delegate: Rectangle {
                        required property var modelData
                        required property int index
                        height: 26; width: personText.implicitWidth + 20; radius: 13
                        color: index === win.userIndex ? Qt.rgba(221 / 255, 174 / 255, 72 / 255, 0.22) : win.steelFill
                        border.width: 1; border.color: index === win.userIndex ? win.gold : win.steelLine
                        Text { id: personText; anchors.centerIn: parent; text: modelData.fullName; color: win.silver; font.family: win.t.font; font.pixelSize: Theme.fs(12) }
                        MouseArea { anchors.fill: parent; onClicked: { win.userIndex = index; Greeter.cancel(); password.text = ""; password.forceActiveFocus() } }
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: modelData.fullName
                    }
                }
            }

            // The picture in a gold ring
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 84; height: 84; radius: 42
                gradient: Gradient {
                    orientation: Gradient.Vertical
                    GradientStop { position: 0; color: win.goldLight }
                    GradientStop { position: 0.55; color: "#C7932A" }
                    GradientStop { position: 1; color: win.goldDark }
                }
                Rectangle {
                    anchors.centerIn: parent
                    width: 76; height: 76; radius: 38
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#4B5260" }
                        GradientStop { position: 1; color: "#23272E" }
                    }
                    Text {
                        anchors.centerIn: parent
                        visible: !win.user.picture
                        text: (win.user.fullName || "?").split(" ").filter(w => w).slice(0, 2).map(w => w[0].toUpperCase()).join("")
                        color: win.silver
                        font.family: win.t.font; font.pixelSize: Theme.fs(28); font.weight: Font.DemiBold
                    }
                    // Their own picture (Control Panel › Users), round already
                    Image {
                        anchors.fill: parent
                        visible: !!win.user.picture
                        source: win.user.picture || ""
                        sourceSize: Qt.size(152, 152)
                        smooth: true
                        asynchronous: false
                    }
                }
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: win.user.fullName
                color: win.silver; font.family: win.t.font; font.pixelSize: Theme.fs(18); font.weight: Font.DemiBold
            }

            // Password, with a gold edge
            Rectangle {
                id: field
                width: parent.width; height: 42
                radius: 9
                color: Qt.rgba(0, 0, 0, 0.32)
                border.width: 1; border.color: win.gold
                Rectangle { anchors.fill: parent; anchors.margins: -4; radius: 13; color: "transparent"; border.width: 3; border.color: Qt.rgba(221 / 255, 174 / 255, 72 / 255, password.activeFocus ? 0.22 : 0) }
                // Shake on a wrong password
                SequentialAnimation on x {
                    id: shake
                    running: false
                    NumberAnimation { to: 6; duration: 50 } NumberAnimation { to: -6; duration: 50 } NumberAnimation { to: 4; duration: 50 } NumberAnimation { to: 0; duration: 50 }
                }
                TextInput {
                    id: password
                    anchors.fill: parent; anchors.leftMargin: 14; anchors.rightMargin: 14
                    verticalAlignment: TextInput.AlignVCenter
                    echoMode: Greeter.state === "prompt" && Greeter.prompt !== "" ? TextInput.Normal : TextInput.Password
                    passwordCharacter: "•"
                    color: win.silver; selectionColor: win.gold; selectedTextColor: win.goldInk
                    font.family: win.t.font; font.pixelSize: Theme.fs(15)
                    focus: true
                    enabled: Greeter.state !== "busy" && Greeter.state !== "starting" && Greeter.users.length > 0
                    onAccepted: win.submit()
                    Keys.onEscapePressed: { text = ""; Greeter.cancel() }
                    Accessible.name: "Password"
                    Text {
                        visible: password.text === ""
                        anchors.verticalCenter: parent.verticalCenter
                        text: Greeter.state === "prompt" && Greeter.prompt !== "" ? Greeter.prompt : "Password"
                        color: win.silverMuted; font.family: win.t.font; font.pixelSize: Theme.fs(15)
                    }
                }
            }

            // Sign in: polished gold
            Rectangle {
                width: parent.width; height: 42
                radius: 9
                border.width: 1; border.color: win.goldDark
                opacity: password.enabled ? 1 : 0.6
                gradient: Gradient {
                    GradientStop { position: 0; color: signMouse.pressed ? "#E3B64D" : win.goldLight }
                    GradientStop { position: 0.48; color: "#E3B64D" }
                    GradientStop { position: 0.52; color: "#C7932A" }
                    GradientStop { position: 1; color: signMouse.containsMouse ? "#E8BC55" : win.gold }
                }
                Rectangle { x: 1; y: 1; width: parent.width - 2; height: 1; color: Qt.rgba(1, 1, 1, 0.6) }
                Text {
                    anchors.centerIn: parent
                    text: Greeter.state === "busy" ? "Checking…" : (Greeter.state === "starting" ? "Starting…" : "Sign in")
                    color: win.goldInk; font.family: win.t.font; font.pixelSize: Theme.fs(15); font.weight: Font.DemiBold
                }
                MouseArea { id: signMouse; anchors.fill: parent; hoverEnabled: true; onClicked: win.submit() }
                Accessible.role: Accessible.Button
                Accessible.name: "Sign in"
            }

            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: Greeter.state === "error" ? Greeter.message
                    : (Greeter.state === "starting" ? "Starting your desktop…"
                    : (Greeter.users.length === 0 ? "No one can log in yet: this image has no user accounts." : "Keyboard: " + Greeter.keyboardLayout))
                color: Greeter.state === "error" ? win.goldLight : win.silverMuted
                font.family: win.t.font; font.pixelSize: Theme.fs(12)
            }
        }
    }

    // ---- bottom left: the build -----------------------------------------------------
    Rectangle {
        anchors { left: parent.left; leftMargin: 40; bottom: parent.bottom; bottomMargin: 32 }
        width: buildRow.implicitWidth + 28; height: 30; radius: 15
        color: win.steelFill; border.width: 1; border.color: win.steelLine
        Row {
            id: buildRow
            anchors.centerIn: parent; spacing: 8
            Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 8; height: 8; radius: 4; color: Greeter.developmentBuild ? "#FBBF24" : "#4ADE80" }
            Text { text: Greeter.developmentBuild ? Greeter.version + " · " + qsTr("test account enabled") : Greeter.version; color: win.silverMuted; font.family: win.t.font; font.pixelSize: Theme.fs(12) }
        }
    }

    // ---- bottom right: accessibility and power ---------------------------------------
    component RoundButton: Rectangle {
        id: rb
        property string icon: ""
        property string label: ""
        property bool on: false
        signal clicked()
        width: 40; height: 40; radius: 20
        color: on ? Qt.rgba(221 / 255, 174 / 255, 72 / 255, 0.22) : (rbMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.12) : win.steelFill)
        border.width: 1; border.color: on ? win.gold : win.steelLine
        PathIcon { anchors.centerIn: parent; size: 18; lineWidth: 2; path: rb.icon; color: win.silver }
        MouseArea { id: rbMouse; anchors.fill: parent; hoverEnabled: true; onClicked: rb.clicked() }
        Accessible.role: Accessible.Button
        Accessible.name: label
    }
    Row {
        id: corner
        anchors { right: parent.right; rightMargin: 40; bottom: parent.bottom; bottomMargin: 28 }
        spacing: 10
        RoundButton {
            label: "Accessibility"; on: win.menu === "a11y"
            icon: "M12 4a1.5 1.5 0 1 0 0 3a1.5 1.5 0 1 0 0-3z M5 9l7 1 7-1 M12 10v4 M9 21l3-7 3 7"
            onClicked: win.menu = win.menu === "a11y" ? "" : "a11y"
        }
        RoundButton {
            label: "Power"; on: win.menu === "power"
            icon: "M12 3v9 M6.3 7.3a8 8 0 1 0 11.4 0"
            onClicked: win.menu = win.menu === "power" ? "" : "power"
        }
    }

    // Menus in dark steel
    component SteelPanel: Rectangle {
        radius: 12
        color: "#1C1E23"
        border.width: 1; border.color: win.steelLine
        MouseArea { anchors.fill: parent }
    }
    SteelPanel {
        visible: win.menu === "power"
        anchors { right: corner.right; bottom: corner.top; bottomMargin: 10 }
        width: 200; height: 84
        Column {
            anchors.fill: parent; anchors.margins: 6
            Repeater {
                model: [{ label: "Restart", act: () => Greeter.restart() }, { label: "Shut down", act: () => Greeter.shutDown() }]
                delegate: Rectangle {
                    required property var modelData
                    width: parent.width; height: 36; radius: 7
                    color: pm.containsMouse ? Qt.rgba(1, 1, 1, 0.08) : "transparent"
                    Text { x: 12; anchors.verticalCenter: parent.verticalCenter; text: modelData.label; color: win.silver; font.family: win.t.font; font.pixelSize: Theme.fs(14) }
                    MouseArea { id: pm; anchors.fill: parent; hoverEnabled: true; onClicked: { win.menu = ""; modelData.act() } }
                }
            }
        }
    }
    SteelPanel {
        visible: win.menu === "a11y"
        anchors { right: corner.right; rightMargin: 50; bottom: corner.top; bottomMargin: 10 }
        width: 300; height: 116
        Column {
            anchors.fill: parent; anchors.margins: 14
            Repeater {
                model: [{ label: "Larger text", hint: "Makes this screen easier to read", key: "large" }, { label: "High contrast", hint: "Darkens the background behind text", key: "contrast" }]
                delegate: Item {
                    id: a11yRow
                    required property var modelData
                    readonly property bool on: modelData.key === "large" ? win.largeText : win.highContrast
                    width: parent.width; height: 44
                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 52
                        Text { text: a11yRow.modelData.label; color: win.silver; font.family: win.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.Medium }
                        Text { text: a11yRow.modelData.hint; color: win.silverMuted; font.family: win.t.font; font.pixelSize: Theme.fs(11) }
                    }
                    // A gold switch
                    Rectangle {
                        anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        width: 40; height: 22; radius: 11
                        color: a11yRow.on ? win.gold : Qt.rgba(1, 1, 1, 0.14)
                        Rectangle { width: 16; height: 16; radius: 8; y: 3; x: a11yRow.on ? 21 : 3; color: a11yRow.on ? win.goldInk : win.silver }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: { if (a11yRow.modelData.key === "large") win.largeText = !win.largeText; else win.highContrast = !win.highContrast }
                        }
                        Accessible.role: Accessible.CheckBox
                        Accessible.name: a11yRow.modelData.label
                        Accessible.checked: a11yRow.on
                    }
                }
            }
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
}
