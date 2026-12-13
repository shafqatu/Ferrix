import QtQuick
import QtQuick.Window
import Ferrix.Ui
import Ferrix.App
import Ferrix.ControlPanel
import "Items.js" as Items

// Control Panel: a home grid of everything, grouped and searchable; a page
// opens with the groups in a sidebar. Task Manager, Console and Disk Usage
// open in their own windows. Wayfire adds the theme's outline, shadow and
// resize margin around the window.
Window {
    id: win
    width: 1100; height: 740
    minimumWidth: 760; minimumHeight: 480
    visible: true
    color: "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint
    title: current ? qsTr("Control Panel › %1").arg(current.label) : qsTr("Control Panel")

    Binding { target: Theme; property: "name"; value: Appearance.theme }
    Binding { target: Theme; property: "night"; value: Appearance.dark }
    Binding { target: Theme; property: "level"; value: Appearance.level }
    // The wallpaper: on the Basic level the window's backdrop shows a softened copy (WindowBackdrop)
    Binding {
        target: Theme; property: "wallpaper"
        value: {
            const v = (Appearance.wallpapers || {})[Appearance.theme] ?? Theme.defaultWallpaper(Appearance.theme)
            return v === "pattern" ? "" : v         // the theme's own drawing: no picture
        }
    }
    Binding { target: Theme; property: "accentOverride"; value: Appearance.accent }
    Binding { target: Theme; property: "reduceMotion"; value: Appearance.reduceMotion }
    Binding { target: Theme; property: "uiFont"; value: Appearance.uiFont }
    Binding { target: Theme; property: "monoFont"; value: Appearance.monoFont }
    Binding { target: Theme; property: "textScale"; value: Theme.scaleFor(Appearance.textSize) }

    readonly property var t: Theme.t
    readonly property var c: Theme.c
    readonly property bool maximized: visibility === Window.Maximized || visibility === Window.FullScreen
    readonly property real radius: maximized ? 0 : t.appRadius

    // ---- where we are ----------------------------------------------------------
    property string page: ""                     // "" is the home grid
    // What F1 is about here (src/common/helpmark.h)
    readonly property string helpFor: page !== "" ? "page:" + page : "app:org.ferrix.ControlPanel"
    property string query: ""
    readonly property var current: page ? Items.byId(page) : null

    property string subPage: ""                  // a tab inside the page ("env/path")
    // Scroll the page so a part of it (a card) is at the top, for links like "appearance/topbar"
    function scrollToItem(item) {
        const p = item.mapToItem(pageColumn, 0, 0)
        scroller.contentY = Math.max(0, Math.min(scroller.contentHeight - scroller.height, pageColumn.y + p.y - 12))
    }
    function open(id) {
        const slash = id.indexOf("/")
        subPage = slash > 0 ? id.slice(slash + 1) : ""
        if (slash > 0) id = id.slice(0, slash)
        if (id === "path") { id = "env"; subPage = "path" }
        const it = Items.byId(id)
        if (!it) { page = ""; return }
        if (it.app) {
            const why = ControlPanel.openApp(it.app)
            if (why) toast(why)
            return
        }
        page = id
    }
    function goHome() { page = "" }

    Connections {
        target: ControlPanel
        function onPageRequested(p) {
            if (p) win.open(p)
            win.raise()
            win.requestActivate()
        }
    }
    Component.onCompleted: if (ControlPanel.startPage) open(ControlPanel.startPage)

    property string message: ""
    function toast(text) { message = text; toastTimer.restart() }
    Timer { id: toastTimer; interval: 6000; onTriggered: win.message = "" }

    Shortcut { sequence: "Ctrl+F"; onActivated: { win.goHome(); home.focusSearch() } }
    Shortcut { sequence: "Ctrl+W"; onActivated: win.close() }
    Shortcut { sequence: "Alt+Home"; onActivated: win.goHome() }
    Shortcut { sequence: "Esc"; enabled: win.page !== "" && !menuPopup.visible && !confirmDialog.visible && !pickerPopup.visible; onActivated: win.goHome() }

    // ---- window ----------------------------------------------------------------
    Item {
        id: frame
        anchors.fill: parent

        // The window as USB Maker draws it: the theme's backdrop (frosted or
        // charcoal glass the compositor blurs, Gel's gradient, the classic
        // patterns), with the sidebar and the page floating on it as panels
        WindowBackdrop { anchors.fill: parent; radius: win.radius }
        readonly property real gap: win.t.panelGap

        TitleBar {
            id: titleBar
            width: parent.width
            title: win.title
            clear: true
            active: win.active
            maximized: win.maximized
            radius: win.radius
            onCloseClicked: win.close()
            onMinimizeClicked: WindowControl.minimize(win)
            onMaximizeClicked: WindowControl.toggleMaximize(win)
            onDragStarted: WindowControl.startMove(win)
        }

        Panel {
            id: homePanel
            visible: win.page === ""
            x: frame.gap; y: titleBar.height
            width: parent.width - 2 * frame.gap; height: parent.height - titleBar.height - frame.gap
        Home {
            id: home
            anchors.fill: parent
            query: win.query
            onQueryEdited: (q) => win.query = q
            onOpened: (id) => win.open(id)
        }
        }

        Item {
            id: pageArea
            visible: win.page !== ""
            x: frame.gap; y: titleBar.height
            width: parent.width - 2 * frame.gap; height: parent.height - titleBar.height - frame.gap

            Panel {
                id: navPanel
                readonly property bool helpLast: true      // (a page's own words first: src/common/helpmark.h)
                kind: "side"
                width: 236; height: parent.height
                Nav {
                    id: nav
                    floating: true
                    anchors.fill: parent
                    current: win.page
                    onHomeClicked: win.goHome()
                    onOpened: (id) => win.open(id)
                }
            }

            Panel {
                id: pagePanel
                anchors.left: navPanel.right; anchors.leftMargin: frame.gap; anchors.right: parent.right
                height: parent.height
            Flickable {
                id: scroller
                anchors.fill: parent
                clip: true
                contentWidth: width
                contentHeight: pageColumn.height + 52
                boundsBehavior: Flickable.StopAtBounds
                interactive: false
                WheelHandler {
                    // Qt on Wayland reports every wheel as a touchpad's
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    onWheel: (e) => {
                        const dy = e.pixelDelta.y !== 0 ? e.pixelDelta.y : e.angleDelta.y / 120 * 60
                        scroller.contentY = Math.max(0, Math.min(scroller.contentHeight - scroller.height, scroller.contentY - dy))
                    }
                }

                Column {
                    id: pageColumn
                    x: 30; y: 22
                    width: scroller.width - 60
                    spacing: 16

                    PageHeader { width: parent.width; item: win.current; tools: pageLoader.item && pageLoader.item.headerTools ? pageLoader.item.headerTools : null }

                    Loader {
                        id: pageLoader
                        width: parent.width
                        active: win.page !== ""
                        source: {
                            if (!win.current) return ""
                            const files = { appearance: "AppearancePage.qml", fonts: "FontsPage.qml", env: "EnvPage.qml",
                                            hardware: "HardwarePage.qml", drivers: "DriversPage.qml", security: "SecurityPage.qml",
                                            software: "SoftwarePage.qml", displays: "DisplaysPage.qml", about: "AboutPage.qml",
                                            wallpaper: "WallpaperPage.qml", certificates: "CertificatesPage.qml", sharing: "SharingPage.qml",
                                            network: "NetworkPage.qml", bluetooth: "BluetoothPage.qml", sound: "SoundPage.qml",
                                            users: "UsersPage.qml", power: "PowerPage.qml", input: "KeyboardPage.qml",
                                            screenshot: "ScreenshotPage.qml",
                                            desktop: "DesktopPage.qml", notifications: "NotificationsPage.qml", language: "LanguagePage.qml",
                                            accessibility: "AccessibilityPage.qml", updates: "UpdatesPage.qml", privacy: "PrivacyPage.qml",
                                            printers: "PrintersPage.qml", backup: "BackupPage.qml",
                                            webapps: "WebAppsPage.qml", ai: "AiPage.qml", accounts: "AccountsPage.qml",
                                            search: "SearchPage.qml", phones: "PhonesPage.qml" }
                            // Keyboard & Mouse › Typing: clipboard history and emoji (KeyTypingPage.qml)
                            if (win.page === "input" && win.subPage === "typing") return "KeyTypingPage.qml"
                            if (files[win.page]) return files[win.page]
                            return "PlannedPage.qml"
                        }
                        onLoaded: { item.host = win; scroller.contentY = 0 }
                    }
                }
            }
            ScrollBar {
                flickable: scroller
                anchors.right: parent.right; anchors.rightMargin: 2
                y: 2; height: parent.height - 4
            }
            }
        }

        // Messages: what happened, or why not
        Glass {
            kind: "menu"
            visible: win.message !== ""
            z: 50
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom; anchors.bottomMargin: 18
            width: Math.min(messageText.implicitWidth + 32, frame.width - 40)
            height: messageText.implicitHeight + 18
            Text {
                id: messageText
                anchors.centerIn: parent
                width: Math.min(implicitWidth, frame.width - 72)
                wrapMode: Text.Wrap
                text: win.message
                color: win.t.text; font.family: win.t.font; font.pixelSize: Theme.fs(13)
            }
            Accessible.role: Accessible.AlertMessage
            Accessible.name: win.message
        }

        // Outline for the rounded themes (the compositor draws the classic ones)
        Rectangle {
            anchors.fill: parent
            visible: win.t.appDrawsOutline && !win.maximized
            radius: win.radius
            color: "transparent"
            border.width: 1
            border.color: win.t.winOutline
        }

        PickerPopup { id: pickerPopup }
        ContextMenu { id: menuPopup }
        ConfirmDialog { id: confirmDialog }
    }

    // For the pages
    property alias menu: menuPopup
    property alias confirm: confirmDialog
    property alias picker: pickerPopup
}
