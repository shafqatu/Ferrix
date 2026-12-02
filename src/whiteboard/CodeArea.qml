import QtQuick
import Ferrix.Ui
import Ferrix.Whiteboard

// Mermaid text you can type in (canvas board WhiteboardMermaid's editor, and
// the template preview): a gutter with marks and line numbers, the text in
// colour with no ligatures, the line the caret is on, a wavy line under a
// mistake and, on that line, a message saying how to fix it.
Rectangle {
    id: area
    property MermaidEditor editor
    property var marks: []                 // [{line, error, column, length, message}]
    property bool readOnly: false
    readonly property alias edit: edit
    readonly property int caretLine: lc[0]
    readonly property int caretColumn: lc[1]
    readonly property var lc: editor ? editor.lineColumnOf(edit.textDocument, edit.cursorPosition) : [1, 0]
    readonly property real pitch: edit.lineCount > 0 ? edit.contentHeight / edit.lineCount : 20
    readonly property real topPad: 6
    property bool loading: false
    property int hoverMark: 0
    signal edited(string text)
    signal escaped()
    color: Tokens.codeBg
    clip: true

    // New text from the board (undo, a shape renamed): the caret stays near where it was
    function load(t) {
        if (t === edit.text) return
        const pos = edit.cursorPosition
        loading = true
        edit.text = t
        edit.cursorPosition = Math.min(pos, edit.length)
        loading = false
    }
    function goToLine(n, column) {
        if (!editor) return
        edit.cursorPosition = editor.positionOf(edit.textDocument, n, column || 0)
        edit.forceActiveFocus()
    }
    function markOn(line) {
        for (const m of marks) if (m.line === line) return m
        return null
    }
    readonly property var caretMark: markOn(caretLine)
    readonly property var shownMark: hoverMark > 0 ? markOn(hoverMark) : caretMark

    Component.onCompleted: if (editor) editor.attach(edit.textDocument)
    onEditorChanged: if (editor) editor.attach(edit.textDocument)

    // Backgrounds: lines with marks, and the caret's line
    Repeater {
        model: area.marks
        Rectangle {
            required property var modelData
            y: area.topPad + (modelData.line - 1) * area.pitch - flick.contentY
            width: area.width; height: area.pitch
            color: modelData.error ? Tokens.errBg : Tokens.warnBg
        }
    }
    Rectangle {
        visible: !area.caretMark && edit.activeFocus
        y: area.topPad + (area.caretLine - 1) * area.pitch - flick.contentY
        width: area.width; height: area.pitch
        color: Tokens.curLine
    }

    // The gutter: marks, then line numbers
    Item {
        id: gutter
        width: 58; height: parent.height
        readonly property int first: Math.max(1, Math.floor((flick.contentY - area.topPad) / area.pitch) + 1)
        Repeater {
            model: Math.max(0, Math.ceil(area.height / area.pitch) + 2)
            Text {
                required property int index
                readonly property int n: gutter.first + index
                readonly property var mark: area.markOn(n)
                visible: n <= edit.lineCount
                x: 20; width: 26
                y: area.topPad + (n - 1) * area.pitch - flick.contentY
                height: area.pitch
                verticalAlignment: Text.AlignVCenter
                horizontalAlignment: Text.AlignRight
                text: n
                color: mark ? (mark.error ? Tokens.err : Tokens.warn) : Tokens.numFg
                font.family: Theme.t.monoFont; font.pixelSize: Theme.fs(12); font.weight: mark ? Font.Bold : Font.Normal
                font.features: { "tnum": 1 }
            }
        }
        Repeater {
            model: area.marks
            Rectangle {
                id: markDot
                required property var modelData
                x: 4
                y: area.topPad + (modelData.line - 1) * area.pitch - flick.contentY + (area.pitch - 13) / 2
                width: 13; height: 13
                radius: modelData.error && !Tokens.square ? 6.5 : 2
                color: modelData.error ? Tokens.err : (Tokens.mono ? Tokens.codeBg : Tokens.warn)
                border.width: !modelData.error && Tokens.mono ? 1 : 0
                border.color: Tokens.ink
                Text {
                    anchors.centerIn: parent
                    text: "!"
                    color: !markDot.modelData.error && Tokens.mono ? Tokens.ink : (Tokens.mono ? Tokens.codeBg : "#FFFFFF")
                    font.family: Theme.t.font; font.pixelSize: 10; font.weight: Font.Bold
                }
                MouseArea {
                    anchors.fill: parent; anchors.margins: -3
                    hoverEnabled: true
                    onContainsMouseChanged: area.hoverMark = containsMouse ? markDot.modelData.line : 0
                    onClicked: area.goToLine(markDot.modelData.line, markDot.modelData.column)
                }
                Accessible.role: Accessible.Graphic
                Accessible.name: modelData.error ? qsTr("Mistake on line %1").arg(modelData.line) : qsTr("Line %1 skipped").arg(modelData.line)
            }
        }
    }

    Flickable {
        id: flick
        x: gutter.width
        width: parent.width - gutter.width; height: parent.height
        contentWidth: Math.max(width, edit.contentWidth + 24)
        contentHeight: Math.max(height, edit.contentHeight + area.topPad * 2)
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        function ensureVisible(r) {
            if (contentX >= r.x) contentX = Math.max(0, r.x - 8)
            else if (contentX + width <= r.x + r.width + 16) contentX = r.x + r.width + 16 - width
            if (contentY >= r.y) contentY = Math.max(0, r.y - 4)
            else if (contentY + height <= r.y + r.height + 8) contentY = r.y + r.height + 8 - height
        }
        // Wavy lines under the parts that are wrong (or skipped)
        Repeater {
            model: area.marks
            WaveLine {
                required property var modelData
                readonly property var from: edit.positionToRectangle(area.editor ? area.editor.positionOf(edit.textDocument, modelData.line, modelData.column) + 0 * edit.length : 0)
                readonly property var to: edit.positionToRectangle(area.editor ? area.editor.positionOf(edit.textDocument, modelData.line,
                                              modelData.length > 0 ? modelData.column + modelData.length : 100000) + 0 * edit.length : 0)
                x: from.x
                y: edit.y + from.y + from.height - 2
                width: Math.max(10, to.x - from.x)
                height: 5
                color: modelData.error ? Tokens.err : Tokens.warn
            }
        }
        TextEdit {
            id: edit
            y: area.topPad
            width: Math.max(flick.width, contentWidth + 24)
            height: Math.max(flick.height - area.topPad, contentHeight)
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.NoWrap
            selectByMouse: true
            persistentSelection: true
            readOnly: area.readOnly
            color: Tokens.codeColours.name
            selectionColor: Tokens.mono ? Tokens.ink : Qt.rgba(37 / 255, 99 / 255, 235 / 255, 0.28)
            selectedTextColor: Tokens.mono ? Tokens.codeBg : Tokens.codeColours.name
            font.family: Theme.t.monoFont
            font.pixelSize: Theme.fs(12.5)
            font.features: { "liga": 0, "calt": 0, "dlig": 0 }
            tabStopDistance: 2 * fm.advanceWidth(" ")
            onTextChanged: if (!area.loading) area.edited(text)
            onCursorRectangleChanged: flick.ensureVisible(cursorRectangle)
            Keys.onTabPressed: (e) => { edit.insert(edit.cursorPosition, "  "); e.accepted = true }
            Keys.onEscapePressed: area.escaped()
            Accessible.role: Accessible.EditableText
            Accessible.name: qsTr("Mermaid text")
        }
        FontMetrics { id: fm; font: edit.font }
    }

    // How to fix the line the caret is on (or the mark under the pointer)
    Rectangle {
        id: message
        visible: !!area.shownMark && area.shownMark.message !== ""
        readonly property real lineBottom: area.topPad + (area.shownMark ? area.shownMark.line : 0) * area.pitch - flick.contentY
        x: 58; width: area.width - 68
        y: lineBottom + height + 8 > area.height ? lineBottom - area.pitch - height - 3 : lineBottom + 3
        height: messageText.implicitHeight + 10
        radius: Tokens.btnRadius
        color: area.shownMark && area.shownMark.error ? Tokens.errBg : Tokens.warnBg
        border.width: 1
        border.color: area.shownMark && area.shownMark.error ? Tokens.errBorder : Tokens.warnBorder
        Text {
            id: messageText
            x: 10; y: 5
            width: parent.width - 20
            wrapMode: Text.Wrap
            text: area.shownMark ? area.shownMark.message : ""
            color: area.shownMark && area.shownMark.error ? Tokens.errText : Tokens.warnText
            font.family: Theme.t.font; font.pixelSize: Theme.fs(12)
            font.features: { "liga": 0, "calt": 0 }   // Mermaid's --> stays as typed
            lineHeight: 1.15
        }
        Accessible.role: Accessible.AlertMessage
        Accessible.name: messageText.text
    }
}
