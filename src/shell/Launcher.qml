import QtQuick
import QtQuick.Window
import Ferrix.Ui
import Ferrix.Shell

// The launcher: search, then a grid of apps. Super opens and closes it;
// typing filters; Enter starts the selected app; Esc closes. When what's
// typed reads like a question and the built-in assistant is on, "Ask Ferrix"
// comes first (canvas board AIDesktop "Ask Ferrix"): Tab or a click hands
// the words to Ask Ferrix; Enter still opens the top app. Searching apps
// never involves the assistant.
Window {
    id: win
    color: "transparent"
    flags: Qt.FramelessWindowHint
    width: 740
    // The surface only grows, and only while closed (see Popup.qml). The
    // visible card follows the content, so a short result list leaves a
    // transparent, click-through strip under the card.
    readonly property int contentH: content.implicitHeight + 36
    height: 400
    onContentHChanged: { if (!open && contentH > height) height = contentH; updateInput() }
    readonly property var t: Theme.t
    property string query: ""
    property int selected: 0
    property var overlay: null          // Overlay.qml (kept for symmetry with the dock)

    // Always mapped; opening only changes opacity, focus and input. See Popup.qml.
    visible: false
    readonly property bool open: Shell.openPanel === "launcher"
    readonly property bool sized: width > 1 && height > 1
    property double shownAt: 0
    Component.onCompleted: {
        Layer.setup(win, Layer.Overlay, Layer.AnchorTop, 0, Layer.KeyboardNone, "ferrix-launcher", 28)
        updateInput()
        visible = true
    }
    function updateInput() {
        // While the app menu is open it may hang below the card: take the whole surface
        if (open && appMenu.visible) Layer.setInputRect(win, 0, 0, width, height)
        else if (open) Layer.setInputRect(win, 0, 0, width, Math.min(height, contentH))
        else Layer.setInputRect(win, 0, 0, 1, 1)
        Layer.setKeyboard(win, open ? Layer.KeyboardOnDemand : Layer.KeyboardNone)
    }
    onOpenChanged: {
        if (!open && contentH > height) height = contentH
        updateInput()
        if (open) { query = ""; selected = 0; search.text = ""; flick.contentY = 0; Qt.callLater(() => search.forceActiveFocus()); shownAt = Date.now(); repaint.kick() }
    }
    onWidthChanged: updateInput()
    onHeightChanged: updateInput()
    onActiveChanged: if (!active && open && Date.now() - shownAt > 400) Shell.closePanels()

    readonly property var results: {
        const q = query.trim().toLowerCase()
        const all = Shell.apps
        // Web apps (Control Panel › Web Apps, Make App) come after the other apps
        if (q === "") return all.filter(a => !win.isSite(a)).concat(all.filter(a => win.isSite(a)))
        const starts = [], contains = []
        for (const a of all) {
            const name = a.name.toLowerCase()
            if (name.startsWith(q)) starts.push(a)
            else if (name.indexOf(q) >= 0 || (a.comment || "").toLowerCase().indexOf(q) >= 0 || a.id.toLowerCase().indexOf(q) >= 0) contains.push(a)
        }
        return starts.concat(contains)
    }
    onResultsChanged: selected = 0
    function isSite(a) { return a.id.startsWith("org.ferrix.Site.") }

    // Ask Ferrix: only while the assistant is on and has a model
    readonly property bool askShown: Ai.present && Ai.on && !["nomodel", "broken", "off"].includes(Ai.status.state || "off")
                                     && AiShell.looksLikeQuestion(query)
    readonly property string aiModel: {
        for (const m of (Ai.status.models || [])) if (m.id === Ai.status.model) return m.name
        return ""
    }
    // Pictures (ferrix-shell's FERRIX_SHELL_PICTURE_TYPE): words in the search field
    function typeText(text) { search.text = text }
    function askFerrix() {
        if (!askShown) return
        AiShell.ask(query)
    }

    // Rows of the grid; more than fit between the top bar and the dock scroll
    // (wheel, arrow keys). 28: the launcher's top margin; 150: the search field
    // and the card's edges; 90: the dock
    readonly property int rowH: 56 + 8 + 20 + 24 + 4
    readonly property int rows: Math.ceil(results.length / 6)
    readonly property int maxRows: Math.max(2, Math.floor(((screen ? screen.height : 900) - 28 - 150 - 90) / rowH))
    onSelectedChanged: {
        const top = Math.floor(selected / 6) * rowH
        if (top < flick.contentY) flick.contentY = top
        else if (top + rowH > flick.contentY + flick.height) flick.contentY = top + rowH - flick.height
    }

    property string menuApp: ""
    function openAppMenu(appId, x, y) {
        menuApp = appId
        const pinned = Shell.pinned.indexOf(appId) >= 0
        const running = Shell.windows.some(w => w.app === appId)
        const list = [{ id: "open", label: running ? qsTr("New window") : qsTr("Open") },
                      { id: "pin", label: pinned ? qsTr("Remove from dock") : qsTr("Keep in dock") }]
        if (!appId.startsWith("org.ferrix.") || appId.startsWith("org.ferrix.Site.")) list.push({ separator: true }, { id: "uninstall", label: appId.startsWith("org.ferrix.Site.") ? qsTr("Remove…") : qsTr("Uninstall…") })
        appMenu.openAt(x, y, list)
    }

    function start(index) {
        if (index < 0 || index >= results.length) return
        Shell.launch(results[index].id)
        Shell.closePanels()
    }

    Item {
    id: all
    anchors.fill: parent
    opacity: win.open && win.sized ? 1 : 0   // not "visible": see Popup.qml
    Glass { kind: "pop"; x: 0; y: 0; width: parent.width; height: Math.min(parent.height, win.contentH) }
    Repainter { id: repaint }
    Connections { target: Shell; function onRepaintRequested() { repaint.kick() } }

    Column {
        id: content
        x: 18; y: 18
        width: parent.width - 36
        spacing: 0

        // Search field
        Glass {
            kind: "field"
            width: parent.width; height: 46
            shadow: false
            radius: win.t.popRadius > 0 ? 7 : 0
            Row {
                anchors.fill: parent; anchors.leftMargin: 14; anchors.rightMargin: 14
                spacing: 10
                Item {
                    width: 18; height: parent.height
                    Rectangle { x: 1; y: 14; width: 11; height: 11; radius: 5.5; color: "transparent"; border.width: 2; border.color: win.t.fieldText }
                    Rectangle { x: 10.5; y: 23; width: 6; height: 2; radius: 1; rotation: 45; color: win.t.fieldText }
                }
                TextInput {
                    id: search
                    width: parent.width - 28; height: parent.height
                    verticalAlignment: TextInput.AlignVCenter
                    color: win.t.fieldText
                    font.family: win.t.font; font.pixelSize: Theme.fs(16)
                    clip: true
                    onTextChanged: win.query = text
                    Keys.onEscapePressed: Shell.closePanels()
                    // Enter opens the top app; with no app found, a question goes to Ask Ferrix
                    Keys.onReturnPressed: win.results.length === 0 && win.askShown ? win.askFerrix() : win.start(win.selected)
                    Keys.onEnterPressed: win.results.length === 0 && win.askShown ? win.askFerrix() : win.start(win.selected)
                    Keys.onTabPressed: (ev) => { if (win.askShown) { win.askFerrix(); ev.accepted = true } }
                    Keys.onRightPressed: win.selected = Math.min(win.results.length - 1, win.selected + 1)
                    Keys.onLeftPressed: win.selected = Math.max(0, win.selected - 1)
                    Keys.onDownPressed: win.selected = Math.min(win.results.length - 1, win.selected + 6)
                    Keys.onUpPressed: win.selected = Math.max(0, win.selected - 6)
                    Text {
                        visible: search.text === ""
                        anchors.verticalCenter: parent.verticalCenter
                        text: "Search apps and settings"
                        color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(16)
                    }
                }
            }
        }

        // Ask Ferrix, first when the words read like a question
        Item { visible: win.askShown; width: 1; height: 10 }
        Rectangle {
            id: askRow
            visible: win.askShown
            width: parent.width
            height: 54
            radius: win.t.popRadius > 0 ? 8 : 0
            color: askMouse.containsMouse ? Qt.tint(AiLook.soft, Qt.alpha(AiLook.hue, AiLook.mono ? 0 : 0.05)) : AiLook.soft
            border.width: AiLook.mono ? 2 : 1
            border.color: AiLook.line
            Rectangle {
                x: 12; anchors.verticalCenter: parent.verticalCenter
                width: 34; height: 34
                radius: win.t.popRadius > 0 ? 8 : 0
                color: AiLook.mid
                PathIcon { anchors.centerIn: parent; size: 19; lineWidth: 1.9; color: AiLook.mono ? win.t.popSolid : "#FFFFFF"; path: AiLook.sparkle }
            }
            Column {
                x: 58; anchors.verticalCenter: parent.verticalCenter
                width: parent.width - 58 - tabKey.width - 24
                spacing: 1
                Text {
                    width: parent.width; elide: Text.ElideRight
                    text: qsTr("Ask Ferrix: “%1”").arg(win.query.trim())
                    color: win.t.text; font.family: win.t.font; font.pixelSize: Theme.fs(13.5); font.weight: Font.DemiBold
                }
                Text {
                    width: parent.width; elide: Text.ElideRight
                    text: win.aiModel !== "" ? qsTr("Answered here on this computer, by %1 · nothing leaves it").arg(win.aiModel)
                                             : qsTr("Answered here on this computer · nothing leaves it")
                    color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(11.5)
                }
            }
            Rectangle {
                id: tabKey
                anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter
                width: tabText.implicitWidth + 14; height: 22
                radius: win.t.popRadius > 0 ? 5 : 0
                color: "transparent"
                border.width: 1; border.color: AiLook.divider
                Text { id: tabText; anchors.centerIn: parent; text: qsTr("Tab"); color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(11) }
            }
            MouseArea {
                id: askMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Ask Ferrix: %1").arg(win.query.trim())
                onClicked: win.askFerrix()
            }
        }

        // (nothing between Ask Ferrix and its hints when no app matches)
        readonly property bool askOnly: win.askShown && win.results.length === 0
        Item { visible: !content.askOnly; width: 1; height: 16 }
        Text {
            visible: !content.askOnly
            x: 4
            text: win.query.trim() === "" ? "All apps" : (win.results.length === 0 ? "" : "Results")
            color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(12); font.weight: Font.Medium
        }
        Item { visible: !content.askOnly; width: 1; height: 6 }

        Flickable {
            id: flick
            width: parent.width
            // (a row less when Ask Ferrix comes first, so the card doesn't outgrow its surface)
            height: Math.min(win.rows, win.maxRows - (win.askShown ? 1 : 0)) * win.rowH - (win.rows > 0 ? 4 : 0)
            contentHeight: grid.height
            clip: true
            interactive: false      // a press drags an app (onto the dock's Trash), not the list
            boundsBehavior: Flickable.StopAtBounds
            WheelHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: (ev) => {
                    const step = ev.pixelDelta.y !== 0 ? ev.pixelDelta.y : ev.angleDelta.y / 120 * win.rowH / 2
                    flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, flick.contentY - step))
                }
            }
            // Where the list is, when it doesn't all fit
            Rectangle {
                parent: flick
                visible: flick.contentHeight > flick.height + 1
                x: flick.width - 3; width: 3; radius: 1.5
                y: flick.height * flick.contentY / flick.contentHeight
                height: flick.height * flick.height / flick.contentHeight
                color: win.t.muted; opacity: 0.5
            }
        Grid {
            id: grid
            width: flick.width
            columns: 6
            columnSpacing: 4; rowSpacing: 4
            Repeater {
                model: win.results
                delegate: Item {
                    id: cell
                    required property var modelData
                    required property int index
                    width: (grid.width - 5 * 4) / 6
                    height: 56 + 8 + 20 + 24
                    Rectangle {
                        anchors.fill: parent
                        radius: win.t.popRadius > 0 ? 7 : 0
                        color: cell.index === win.selected ? win.t.press : (cellMouse.containsMouse ? win.t.hover : "transparent")
                    }
                    Column {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: 12
                        spacing: 8
                        AppTile { id: cellTile; appId: cell.modelData.id; icon: cell.modelData.icon; badge: cell.modelData.boxLetter || ""; badgeColor: cell.modelData.boxHue || "#64748B"; size: 56; anchors.horizontalCenter: parent.horizontalCenter }
                        Text {
                            width: cell.width - 8
                            horizontalAlignment: Text.AlignHCenter
                            text: cell.modelData.name
                            color: win.t.text; font.family: win.t.font; font.pixelSize: Theme.fs(12)
                            elide: Text.ElideRight
                        }
                    }
                    // Drag it onto the dock's Trash to uninstall it
                    AppDrag { id: cellDrag; appId: cell.modelData.id; source: cellTile; active: cellMouse.drag.active }
                    MouseArea {
                        id: cellMouse
                        anchors.fill: parent; hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        drag.target: cellDrag
                        drag.threshold: 14
                        onPressed: (ev) => { if (ev.button === Qt.LeftButton) cellDrag.prepare() }
                        onEntered: win.selected = cell.index
                        onClicked: (ev) => {
                            if (ev.button !== Qt.RightButton) { win.start(cell.index); return }
                            // The menu opens inside the launcher's own surface: another
                            // surface on the same layer could end up underneath it
                            const p = cellMouse.mapToItem(null, ev.x, ev.y)
                            win.openAppMenu(cell.modelData.id, p.x, p.y)
                        }
                    }
                }
            }
        }
        }
        Text {
            visible: win.results.length === 0 && !win.askShown
            width: parent.width; height: 70
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
            text: "No apps match “" + win.query + "”"
            color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(13)
        }
        // What Enter and Tab do, while Ask Ferrix shows
        Item { visible: win.askShown; width: 1; height: 8 }
        Rectangle { visible: win.askShown; width: parent.width; height: 1; color: AiLook.divider }
        Item {
            visible: win.askShown
            width: parent.width; height: 26
            Row {
                x: 4; anchors.verticalCenter: parent.verticalCenter
                spacing: 14
                Text {
                    textFormat: Text.StyledText
                    text: win.results.length > 0 ? qsTr("<b>Enter</b> opens %1").arg(win.results[win.selected] ? win.results[win.selected].name : "") : qsTr("<b>Enter</b> asks Ferrix")
                    color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(11)
                }
                Text { textFormat: Text.StyledText; text: qsTr("<b>Tab</b> asks Ferrix"); color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(11) }
            }
            Text {
                anchors.right: parent.right; anchors.rightMargin: 4; anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Ask Ferrix comes first only when the words read like a question")
                color: win.t.muted; font.family: win.t.font; font.pixelSize: Theme.fs(11)
                elide: Text.ElideLeft
                width: Math.min(implicitWidth, parent.width - 260)
            }
        }
    }
    ContextMenu {
        id: appMenu
        anchors.fill: parent
        onVisibleChanged: win.updateInput()
        onClosed: if (win.open) search.forceActiveFocus()
        onChosen: (id) => {
            if (id === "open") { Shell.launch(win.menuApp); Shell.closePanels() }
            else if (id === "pin") Shell.togglePinned(win.menuApp)
            else if (id === "uninstall") Uninstall.ask(win.menuApp, "launcher")
        }
    }
    }
}
