import QtQuick
import QtQuick.Window
import Ferrix.Ui
import Ferrix.App
import Ferrix.Welcome

// Welcome, the first start: the steps down the side (as Install Ferrix draws
// them) and the step beside them, in the frame every Ferrix app has (the
// theme's backdrop with the panels floating on it). At the first start greetd
// runs it full screen: the theme's wallpaper, and the window on it, as the
// design board's Welcome sits over the desktop. Nothing is kept until Done,
// but the recovery key, which is made on its own step.
Window {
    id: win
    property string startLevel: ""          // --level, for pictures
    readonly property bool fullScreen: Welcome.session || Welcome.size.width > 0
    width: Welcome.size.width > 0 ? Welcome.size.width : 1068
    height: Welcome.size.height > 0 ? Welcome.size.height : 742
    minimumWidth: 960; minimumHeight: 680
    visibility: Welcome.session ? Window.FullScreen : Window.AutomaticVisibility
    visible: true
    color: "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint
    title: qsTr("Welcome")

    // The look being chosen, at once (Look): the whole screen follows it
    Binding { target: Theme; property: "name"; value: win.theme }
    Binding { target: Theme; property: "night"; value: win.dark }
    Binding { target: Theme; property: "level"; value: Appearance.level }
    Binding {
        target: Theme; property: "wallpaper"
        value: { const v = Theme.defaultWallpaper(win.theme); return v === "pattern" ? "" : v }
    }
    Binding { target: Theme; property: "accentOverride"; value: win.accent }
    Binding { target: Theme; property: "reduceMotion"; value: Appearance.reduceMotion }
    Binding { target: Theme; property: "textScale"; value: Theme.scaleFor(Appearance.textSize) }

    readonly property var t: Theme.t

    // ---- where we are --------------------------------------------------------------
    readonly property var steps: ["welcome", "region", "account", "security", "key", "look", "privacy", "ai", "done"]
    property string step: "welcome"
    readonly property int stepNumber: steps.indexOf(step) + 1
    property int reached: 1                 // the furthest step so far: the sidebar opens those
    property bool attempted: false          // Continue was pressed with something missing: say what
    onStepChanged: { attempted = false; Welcome.clearError(); makeKeyIfDue() }

    // ---- the choices -----------------------------------------------------------------
    // Language & region (Control Panel's Language & Region and Keyboard lists)
    readonly property var languageList: Region.languageChoices()
    readonly property var regionList: Region.regionChoices()
    readonly property var layoutList: Input.allLayouts
    property string language: "en_US"
    property string formats: "en_US"
    property bool formatsFollow: true       // the formats follow the language until chosen apart
    property string keyboard: Welcome.keyboardNow.layout || "us"
    property string variant: Welcome.keyboardNow.variant || ""
    property var zone: Region.clock         // {zone, city, country, abbreviation, time, x, y}
    onLanguageChanged: if (formatsFollow) formats = language
    // Your account
    property string fullName: ""
    property string userName: ""
    property bool userNameTyped: false      // typed by the person: no longer follows the name
    property string password: ""
    property string password2: ""
    property int pictureColor: 0
    readonly property var pictureColors: ["#2563EB", "#7C3AED", "#DB2777", "#EA580C", "#16A34A", "#0D9488"]
    onFullNameChanged: if (!userNameTyped) userName = Welcome.userNameFor(fullName)
    // Security level, with Strict's PIN on a disk the security chip unlocks;
    // on an encrypted disk without the chip, the start-up password (in pin)
    property string level: startLevel === "strict" ? "strict" : "standard"
    property string pin: ""
    property string pin2: ""
    // Recovery key
    property bool keyKept: false
    // Look
    property string theme: Appearance.theme
    property bool dark: Appearance.dark
    property string accent: Appearance.accent
    // Privacy
    property bool camera: true   // off: no app can use it (Control Panel › Privacy's switch)
    property bool mic: true      // off: apps hear silence
    // Firmware updates: whether Ferrix looks at the LVFS's list (daily, manual or never; "Once a day" picked)
    property string firmware: "daily"
    // The AI assistant: off unless turned on; the model Ferrix picked for this
    // computer (the AI service's), or the one chosen instead. Step 8 fills
    // them in from Ai (read there, not here: in this window's own bindings the
    // compiled lookup of the Ai singleton crashed Welcome at start)
    property bool aiOn: false
    property string aiModel: ""
    property string aiModelName: ""

    // ---- what the choices say --------------------------------------------------------
    function labelOf(list, value, fallback) {
        for (const o of list) if (o.value === value) return o.label
        return fallback !== undefined ? fallback : value
    }
    readonly property string languageName: labelOf(languageList, language)
    readonly property string formatsName: labelOf(regionList, formats)
    readonly property string keyboardName: labelOf(layoutList, keyboard, keyboard.toUpperCase())
    readonly property string zoneName: zone && zone.city ? zone.city : qsTr("UTC")
    function initials(n) {
        let out = ""
        for (const part of n.trim().split(/\s+/).filter(p => p.length)) { out += part[0].toUpperCase(); if (out.length === 2) break }
        return out
    }
    readonly property bool encrypted: Welcome.disk.encrypted === true
    // Encrypted, but no security chip unlocks it: a start-up password at every start, whatever the level
    readonly property bool needsPassword: encrypted && Welcome.disk.chip !== true
    readonly property string nameProblem: fullName.trim() === "" ? qsTr("Your name is needed.")
                                        : /[:,\\]/.test(fullName) ? qsTr("A name can’t have a colon, a comma or a backslash in it.")
                                        : fullName.length > 64 ? qsTr("That’s too long for a name.") : ""
    readonly property string userProblem: Welcome.checkUserName(userName)
    readonly property string passwordProblem: password.length < 8 ? qsTr("At least 8 characters.")
                                            : password !== password2 ? qsTr("The two passwords aren’t the same.") : ""
    readonly property string pinProblem: needsPassword ? (pin.length < 8 ? qsTr("At least 8 characters.")
                                                        : pin !== pin2 ? qsTr("The two passwords aren’t the same.") : "")
                                       : level !== "strict" || !encrypted ? ""
                                       : !/^[0-9]{6,32}$/.test(pin) ? qsTr("6 or more digits, only digits.")
                                       : pin !== pin2 ? qsTr("The two PINs aren’t the same.") : ""
    // The key kept (or it couldn't be made: then Continue says so, and goes on)
    readonly property bool keyDone: !encrypted || keyKept || (Welcome.keyError !== "" && !Welcome.keyBusy)
    function problemOf(s) {
        if (s === "account") return nameProblem || userProblem || passwordProblem
        if (s === "security") return pinProblem
        if (s === "key") return keyDone ? "" : qsTr("Keep your key, then tick the box.")
        return ""
    }

    // For Welcome to start again with a new keyboard, and to say what was chosen at Done
    function choices() {
        return { fullName: fullName.trim(), userName: userName, initials: initials(fullName), userNameTyped: userNameTyped,
                 pictureColor: pictureColors[pictureColor], pictureIndex: pictureColor, pictureInk: "#FFFFFF",
                 language: language, formats: formats, formatsFollow: formatsFollow, keyboard: keyboard, variant: variant,
                 timeZone: zone && zone.zone ? zone.zone : "", zoneMap: zone,
                 level: level, theme: theme, dark: dark, accent: accent, camera: camera, mic: mic, firmware: firmware,
                 ai: aiOn && aiModel !== "", aiModel: aiModel, aiModelName: aiModelName, reached: reached }
    }
    function restore(c) {
        if (!c) return
        formatsFollow = c.formatsFollow !== false
        language = c.language || language; formats = c.formats || formats
        keyboard = c.keyboard || keyboard; variant = c.variant || ""
        if (c.zoneMap && c.zoneMap.zone) zone = c.zoneMap
        userNameTyped = c.userNameTyped === true
        fullName = c.fullName || ""; userName = c.userName || userName
        pictureColor = c.pictureIndex || 0
        level = c.level || level; theme = c.theme || theme; dark = c.dark === true; accent = c.accent || ""
        camera = c.camera !== false; mic = c.mic !== false
        firmware = ["daily", "manual", "never"].indexOf(c.firmware) >= 0 ? c.firmware : "daily"
        aiOn = c.ai === true; aiModel = c.aiModel || ""; aiModelName = c.aiModelName || ""
        reached = Math.max(reached, c.reached || 1)
    }

    // ---- moving on -------------------------------------------------------------------------
    function canGoTo(s) {
        if (Welcome.state !== "") return s === step
        return steps.indexOf(s) + 1 <= reached
    }
    function go(s) { if (canGoTo(s)) step = s }
    function back() { if (stepNumber > 1 && Welcome.state === "") step = steps[stepNumber - 2] }
    function next() {
        if (problemOf(step) !== "") { attempted = true; return }
        const i = steps.indexOf(step)
        reached = Math.max(reached, i + 2)
        // A new keyboard: Welcome starts again with it, so the password is
        // typed on the keyboard it will be typed on at the login screen
        const now = Welcome.keyboardNow
        if (step === "region" && Welcome.session && (keyboard !== now.layout || variant !== (now.variant || ""))) {
            Welcome.restartWithKeyboard(keyboard, variant, steps[i + 1], choices())
            return
        }
        step = steps[i + 1]
    }
    function makeKeyIfDue() {
        if (step === "key" && encrypted && Welcome.recoveryKey === "" && !Welcome.keyBusy && Welcome.keyError === "") Welcome.makeRecoveryKey()
    }
    function start() {
        if (Welcome.state === "ready") { logIn(); return }
        Welcome.finish(choices(), password, pin)
    }
    function logIn() {
        if (Welcome.session) Greeter.login(userName, password)
    }
    property string greetdState: ""
    // Ferrix for Mac: start from the Mac's language, keyboard, time zone and
    // light or dark (host.json, src/mac/macd.h). Once, and not over what the
    // person chose: not after the first steps, nor when Welcome started again
    property bool macTaken: false
    function fromMac() {
        const m = Welcome.mac
        if (macTaken || !m || !m.connected || Welcome.demo || (Welcome.resumed && Welcome.resumed.choices) || reached > 2) return
        macTaken = true
        if (m.language && languageList.some(o => o.value === m.language)) language = m.language
        const kb = m.keyboard || {}
        if (kb.layout && layoutList.some(o => o.value === kb.layout)) { keyboard = kb.layout; variant = kb.variant || "" }
        if (m.timeZone) {
            const hits = Region.findZones(m.timeZone.split("/").pop().replace(/_/g, " ")).filter(z => z.zone === m.timeZone)
            if (hits.length) zone = hits[0]
        }
        if (typeof m.dark === "boolean") dark = m.dark
    }
    Connections {
        target: Welcome
        function onMacChanged() { win.fromMac() }
        function onDiskChanged() { win.makeKeyIfDue() }
        function onStateChanged() { if (Welcome.state === "ready") win.logIn() }
    }

    Component.onCompleted: {
        // greetd's client (src/greeter), connected now so it's ready at Done
        if (Welcome.session) greetdState = Greeter.state
        fromMac()
        const r = Welcome.resumed
        if (r && r.choices) restore(r.choices)
        let s = r && r.step ? r.step : Welcome.startStep
        if (s && steps.indexOf(s) >= 0) {
            // Pictures of a later step: as if the steps before were done (Alex, in London)
            const at = steps.indexOf(s)
            if (Welcome.demo && !(r && r.choices) && at >= steps.indexOf("region")) {
                language = "en_GB"; keyboard = "gb"
                const london = Region.findZones("London")
                if (london.length) zone = london[0]
                if (at >= steps.indexOf("account")) { fullName = "Alex Lee"; password = "correct-horse-battery"; password2 = password }
                if (at >= steps.indexOf("security") && level === "strict") { pin = "204816"; pin2 = pin }
                if (at >= steps.indexOf("security") && needsPassword) { pin = "lantern-meadow"; pin2 = pin }
                keyKept = at > steps.indexOf("key")
            }
            reached = Math.max(reached, steps.indexOf(s) + 1)
            step = s
        }
    }

    Shortcut { sequence: "Ctrl+W"; enabled: !Welcome.session; onActivated: win.close() }

    // ---- the screen: the wallpaper, and the window on it ---------------------------------
    Wallpaper { anchors.fill: parent; visible: win.fullScreen }

    Item {
        id: frame
        // Full screen: the window floats in the middle when there's room, else fills it
        readonly property bool floating: win.fullScreen && win.width >= 1068 + 48 && win.height >= 742 + 48
        width: floating ? 1068 : parent.width
        height: floating ? 742 : parent.height
        anchors.centerIn: parent
        readonly property real radius: win.fullScreen && !floating ? 0 : win.t.appRadius
        readonly property real gap: win.t.panelGap

        // Its shadow on the wallpaper (nothing else draws one in cage)
        Repeater {
            model: frame.floating && !win.t.hardShadow ? [[28, 0.035], [18, 0.05], [10, 0.07], [4, 0.09]] : []
            delegate: Rectangle {
                required property var modelData
                x: -modelData[0]; y: -modelData[0] + 10
                width: frame.width + 2 * modelData[0]; height: frame.height + 2 * modelData[0]
                radius: frame.radius + modelData[0]
                color: Qt.rgba(0, 0, 0, modelData[1] * (win.t.dark ? 2 : 1))
            }
        }
        Rectangle {
            visible: frame.floating && win.t.hardShadow === true
            x: 6; y: 6; width: frame.width; height: frame.height
            color: win.t.style === "mono" ? "#000000" : Qt.rgba(0, 0, 0, 0.45)
        }

        WindowBackdrop { anchors.fill: parent; radius: frame.radius }

        // The title: "Welcome" (between pinstripes in the classic themes), and
        // the power menu: there are no window buttons, Welcome is the screen
        Item {
            id: titleBar
            width: parent.width; height: 40
            readonly property bool clear: win.t.titleClear
            Item {
                anchors.fill: parent
                clip: true
                visible: !titleBar.clear
                Rectangle {
                    width: parent.width; height: parent.height + frame.radius
                    radius: frame.radius
                    gradient: Gradient {
                        GradientStop { position: 0; color: win.t.toolGrad.length === 2 ? win.t.toolGrad[0] : win.t.toolBg }
                        GradientStop { position: 1; color: win.t.toolGrad.length === 2 ? win.t.toolGrad[1] : win.t.toolBg }
                    }
                }
            }
            Rectangle { visible: !titleBar.clear; anchors.bottom: parent.bottom; width: parent.width; height: 1; color: win.t.toolBorder }
            Stripes {
                anchors.left: parent.left; anchors.leftMargin: 16
                anchors.right: titleText.left; anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                height: 11
            }
            Stripes {
                anchors.left: titleText.right; anchors.leftMargin: 10
                anchors.right: powerButton.left; anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                height: 11
            }
            Text {
                id: titleText
                anchors.centerIn: parent
                text: win.title
                color: titleBar.clear ? win.t.winText : win.t.toolText
                font.family: win.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.DemiBold
            }
            Rectangle {
                id: powerButton
                anchors.right: parent.right; anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                width: 28; height: 26
                radius: win.t.appRadius === 0 ? 0 : 6
                color: powerMouse.containsMouse || powerMenu.visible ? win.t.hover : "transparent"
                PathIcon {
                    anchors.centerIn: parent
                    size: 15; lineWidth: 2.2
                    path: "M12 3v8 M6.4 6.6a8 8 0 1 0 11.2 0"
                    color: titleBar.clear ? win.t.winText : win.t.toolText
                }
                MouseArea { id: powerMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: powerMenu.visible = !powerMenu.visible }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Turn off or restart")
            }
        }
        readonly property real topY: titleBar.height + (win.t.titleClear ? 0 : gap)

        Panel {
            id: sidePanel
            kind: "side"
            x: frame.gap; y: frame.topY
            width: 236; height: parent.height - frame.topY - frame.gap
            Sidebar { anchors.fill: parent; host: win }
        }

        Panel {
            id: pagePanel
            x: sidePanel.x + sidePanel.width + frame.gap; y: frame.topY
            width: parent.width - x - frame.gap; height: parent.height - frame.topY - frame.gap
            Loader {
                id: page
                x: 24; y: 20
                width: parent.width - 48; height: parent.height - 36
                source: ({ welcome: "WelcomePage.qml", region: "RegionPage.qml", account: "AccountPage.qml", security: "SecurityPage.qml",
                           key: "KeyPage.qml", look: "LookPage.qml", privacy: "PrivacyPage.qml", ai: "AssistantPage.qml",
                           done: "DonePage.qml" })[win.step] ?? "WelcomePage.qml"
                onLoaded: item.host = win
            }
            // Long lists (languages, keyboards) over the page
            PickerPopup { id: pickerPopup }
        }

        // Outline: the rounded themes draw their own; nothing else draws one in cage
        Rectangle {
            anchors.fill: parent
            visible: !(win.fullScreen && !frame.floating) && (win.t.appDrawsOutline || frame.floating)
            radius: frame.radius
            color: "transparent"
            border.width: 1
            border.color: win.t.winOutline
        }

        // The power menu
        MouseArea { anchors.fill: parent; visible: powerMenu.visible; onClicked: powerMenu.visible = false }
        Rectangle {
            id: powerMenu
            visible: false
            anchors.right: parent.right; anchors.rightMargin: 10
            y: titleBar.height - 2
            width: 168; height: powerColumn.height + 10
            radius: win.t.appRadius === 0 ? 0 : 8
            color: win.t.popSolid
            border.width: 1; border.color: win.t.popBorder
            Column {
                id: powerColumn
                x: 5; y: 5; width: parent.width - 10
                Repeater {
                    model: [{ label: qsTr("Restart"), d: "M20 12a8 8 0 1 1-2.3-5.6 M20 4v5h-5", act: () => Welcome.restart() },
                            { label: qsTr("Turn off"), d: "M12 3v8 M6.4 6.6a8 8 0 1 0 11.2 0", act: () => Welcome.powerOff() }]
                    delegate: Rectangle {
                        required property var modelData
                        width: parent.width; height: 32
                        radius: win.t.appRadius === 0 ? 0 : 5
                        color: rowMouse.containsMouse ? win.t.hover : "transparent"
                        Row {
                            x: 10; anchors.verticalCenter: parent.verticalCenter
                            spacing: 10
                            PathIcon { anchors.verticalCenter: parent.verticalCenter; size: 15; lineWidth: 2; path: modelData.d; color: win.t.text }
                            Text { anchors.verticalCenter: parent.verticalCenter; text: modelData.label; color: win.t.text; font.family: win.t.font; font.pixelSize: Theme.fs(13) }
                        }
                        MouseArea { id: rowMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                    onClicked: { powerMenu.visible = false; modelData.act() } }
                    }
                }
            }
        }
    }
    property alias picker: pickerPopup
}
