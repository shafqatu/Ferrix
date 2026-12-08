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

    // Fingerprint login (pam_ferrix_finger and the finger broker): the ring,
    // the badge and the line under Sign in
    readonly property bool fingerOn: Greeter.finger !== "" && Greeter.finger !== "password"
    readonly property color fingerInk: Greeter.finger === "missed" || Greeter.finger === "retry" ? "#FBBF24"
                                     : (Greeter.finger === "matched" ? "#4ADE80" : gold)
    readonly property string fingerPath: "M12 10.8v4.2 M9.2 9.6a2.9 2.9 0 0 1 5.6 0v6.2 M14.8 18.6a6.6 6.6 0 0 1-.7 1.7 M6.6 15.2V9.8a5.4 5.4 0 0 1 10.8 0v2.4 M9.2 13.4v2.8a5 5 0 0 0 1.4 3.4 M4 12.4V9.8a8 8 0 0 1 16 0v3 M5.8 4.6a10.2 10.2 0 0 1 12.4 0"
    readonly property string fingerLine: {
        const f = Greeter.finger
        if (f === "waiting") return qsTr("Touch the reader, or type your password")
        if (f === "retry") return qsTr("Lift your finger, then touch the reader again")
        if (f === "missed") return qsTr("Not a match. Try again, or type your password.")
        if (f === "matched") return qsTr("That’s you")
        return ({ "restart": qsTr("After a restart, your password first. Then your finger works again."),
                  "hours": qsTr("It’s been 48 hours: your password this time."),
                  "misses": qsTr("Fingers rest after 5 misses in a row: type your password."),
                  "tries": qsTr("Three tries: now your password."),
                  "reader": qsTr("A different fingerprint reader: your password first."),
                  "fingers-changed": qsTr("Your fingers changed: your password first, then a finger works again."),
                  "password-changed": qsTr("Your password changed: type it once, then a finger works again."),
                  "level": qsTr("The security level changed: your password first."),
                  "lid": qsTr("The lid is closed, so the reader is too: type your password."),
                  "strict": qsTr("At Strict, a finger works only on the lock screen.") })[Greeter.fingerNote] || ""
    }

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
        id: clockColumn
        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 56 }
        spacing: 4
        scale: win.textScale; transformOrigin: Item.Top
        Text { anchors.horizontalCenter: parent.horizontalCenter; text: Greeter.timeText; color: win.silver; font.family: win.displayFont; font.pixelSize: Theme.fs(72); font.weight: Font.Medium; font.letterSpacing: -1 }
        Text { anchors.horizontalCenter: parent.horizontalCenter; text: Greeter.dateText; color: win.silverMuted; font.family: win.t.font; font.pixelSize: Theme.fs(18) }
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

    // ---- an alarm ringing for someone who isn't logged in: the time only (Ferrix Clocks)
    Rectangle {
        id: alarmCard
        readonly property var due: GreeterAlarm.due
        visible: due.key !== undefined
        anchors.horizontalCenter: parent.horizontalCenter
        // Under the clock and the date; the sign-in card moves down while it rings
        anchors.top: clockColumn.bottom; anchors.topMargin: 18
        width: 360 * win.textScale; height: alarmCol.implicitHeight + 30
        radius: 16
        color: Qt.rgba(0.95, 0.96, 0.97, 0.97)
        Accessible.role: Accessible.AlertMessage
        Accessible.name: qsTr("Alarm %1").arg(Qt.formatTime(new Date((due.at || 0) * 1000), "HH:mm"))
        Column {
            id: alarmCol
            x: 16; y: 15; width: parent.width - 32
            spacing: 10
            Row {
                spacing: 10
                Text { text: Qt.formatTime(new Date((alarmCard.due.at || 0) * 1000), "HH:mm"); color: "#111827"; font.family: win.t.font; font.pixelSize: Theme.fs(30); font.weight: Font.Bold }
                Text { anchors.verticalCenter: parent.verticalCenter; text: alarmCard.due.timer ? qsTr("A timer is ringing") : qsTr("An alarm is ringing"); color: "#4B5563"; font.family: win.t.font; font.pixelSize: Theme.fs(13) }
            }
            Row {
                width: parent.width; spacing: 10
                Rectangle {
                    width: parent.width - 110 - 10; height: 38; radius: 9; color: "#2563EB"
                    Text { anchors.centerIn: parent; text: qsTr("Snooze 9 min"); color: "#FFFFFF"; font.family: win.t.font; font.pixelSize: Theme.fs(14); font.weight: Font.DemiBold }
                    MouseArea { anchors.fill: parent; onClicked: GreeterAlarm.snooze() }
                    Accessible.role: Accessible.Button; Accessible.name: qsTr("Snooze")
                }
                Rectangle {
                    width: 110; height: 38; radius: 9; color: "#FFFFFF"; border.width: 1; border.color: "#D1D5DB"
                    Text { anchors.centerIn: parent; text: qsTr("Stop"); color: "#111827"; font.family: win.t.font; font.pixelSize: Theme.fs(14); font.weight: Font.DemiBold }
                    MouseArea { anchors.fill: parent; onClicked: GreeterAlarm.stop() }
                    Accessible.role: Accessible.Button; Accessible.name: qsTr("Stop")
                }
            }
        }
    }

    // ---- centre: the sign-in card --------------------------------------------------
    Rectangle {
        id: card
        anchors.centerIn: parent
        // Below a ringing alarm's card
        anchors.verticalCenterOffset: 20 + (alarmCard.visible ? Math.max(0, alarmCard.y + alarmCard.height + 20 - (win.height - height) / 2 - 20) : 0)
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
                        MouseArea { anchors.fill: parent; onClicked: { win.userIndex = index; Greeter.cancel(); password.text = ""; Greeter.prepare(win.user.name); password.forceActiveFocus() } }
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: modelData.fullName
                    }
                }
            }

            // The picture in a gold ring; with fingers set up, a second ring
            // goes round it and a badge says a finger works here
            Item {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 104; height: 104
                Rectangle {
                    id: fingerRing
                    anchors.centerIn: parent
                    width: 104; height: 104; radius: 52
                    color: "transparent"
                    visible: win.fingerOn
                    border.width: 2
                    border.color: win.fingerInk
                    opacity: Greeter.finger === "waiting" ? 0.9 : 1
                    SequentialAnimation on opacity {
                        running: Greeter.finger === "waiting"
                        loops: Animation.Infinite
                        NumberAnimation { to: 0.35; duration: 900; easing.type: Easing.InOutSine }
                        NumberAnimation { to: 0.9; duration: 900; easing.type: Easing.InOutSine }
                    }
                }
            Rectangle {
                anchors.centerIn: parent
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
                // The badge: a finger works (gold), not now (a lock)
                Rectangle {
                    visible: win.fingerOn || Greeter.fingerNote !== ""
                    x: 72; y: 72
                    width: 28; height: 28; radius: 14
                    color: win.fingerOn ? win.fingerInk : "#3A3D44"
                    border.width: 2; border.color: "#17181C"
                    PathIcon {
                        anchors.centerIn: parent; size: 16; lineWidth: 2
                        path: win.fingerOn ? win.fingerPath : "M7 11h10v8H7z M9 11V8a3 3 0 0 1 6 0v3"
                        color: win.fingerOn ? win.goldInk : win.silverMuted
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
                    Keys.onEscapePressed: { text = ""; Greeter.cancel(); Greeter.prepare(win.user.name) }
                    Accessible.name: "Password"
                    Text {
                        visible: password.text === ""
                        anchors.verticalCenter: parent.verticalCenter
                        text: Greeter.state === "prompt" && Greeter.prompt !== "" ? Greeter.prompt
                            : (win.fingerOn && Greeter.finger !== "password" ? qsTr("Password, or touch the reader") : qsTr("Password"))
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

            // What's happening: the finger, or why the password this time
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 8
                width: Math.min(implicitWidth, parent.width)
                PathIcon {
                    id: statusIcon
                    anchors.verticalCenter: parent.verticalCenter
                    visible: win.fingerLine !== ""
                    size: 16; lineWidth: 2
                    path: Greeter.finger === "missed" || Greeter.finger === "retry" ? "M12 4l9 16H3z M12 10v4 M12 17h.01"
                        : win.fingerOn ? win.fingerPath : "M12 3a9 9 0 1 0 0 18a9 9 0 1 0 0-18z M12 8h.01 M11 12h1v5h1"
                    color: Greeter.finger === "missed" || Greeter.finger === "retry" ? "#FBBF24" : (win.fingerOn ? win.silver : win.goldLight)
                }
                Text {
                    width: Math.min(implicitWidth, cardColumn.width - (statusIcon.visible ? 24 : 0))
                    anchors.verticalCenter: parent.verticalCenter
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: Greeter.state === "error" ? Greeter.message
                        : (Greeter.state === "starting" ? "Starting your desktop…"
                        : (Greeter.users.length === 0 ? "No one can log in yet: this image has no user accounts."
                        : (win.fingerLine !== "" ? win.fingerLine : "Keyboard: " + Greeter.keyboardLayout)))
                    color: Greeter.state === "error" || Greeter.finger === "missed" ? (Greeter.finger === "missed" ? "#FBBF24" : win.goldLight)
                         : (win.fingerOn ? win.silver : (Greeter.fingerNote !== "" ? win.goldLight : win.silverMuted))
                    font.family: win.t.font; font.pixelSize: Theme.fs(12)
                }
            }
            // Three tries on this screen
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: Greeter.fingerTries > 0 && win.fingerOn
                spacing: 5
                Repeater {
                    model: 3
                    delegate: Rectangle {
                        required property int index
                        anchors.verticalCenter: parent.verticalCenter
                        width: 10; height: 10; radius: 5
                        color: index < Greeter.fingerTries ? "#FBBF24" : "transparent"
                        border.width: index < Greeter.fingerTries ? 0 : 1.5
                        border.color: Qt.rgba(1, 1, 1, 0.4)
                    }
                }
                Text { text: qsTr("tries on this screen"); color: win.silverMuted; font.family: win.t.font; font.pixelSize: Theme.fs(11) }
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

    // Open the first person's sign-in at once, so a finger works before anything is typed
    Component.onCompleted: if (Greeter.users.length > 0) Greeter.prepare(win.user.name)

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
