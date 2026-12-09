import QtQuick
import Ferrix.Ui

// One question and its answer, as the board's Ask window shows them: what
// was handed (chips), the question in a bubble on the right, the answer
// beside the assistant's sparkle, its suggestions, and a line saying who
// answered, how fast and whether it's kept.
Column {
    id: turn
    property string question: ""
    property var handed: []
    property string answer: ""
    // "" (answered or answering), "waking", "thinking", "failed"
    property string status: ""
    property string why: ""
    property var suggestions: []
    property string meta: ""
    property bool stopped: false
    property bool live: false
    signal pickedSuggestion(int index)
    spacing: 12

    // What it was handed with this question
    Flow {
        visible: turn.handed.length > 0
        width: parent.width
        spacing: 6
        Text {
            height: 24; verticalAlignment: Text.AlignVCenter
            text: qsTr("Handed to it:")
            color: Look.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5)
        }
        Repeater {
            model: turn.handed
            delegate: HandedChip { required property var modelData; item: modelData; removable: false }
        }
    }

    // The question
    Item {
        visible: turn.question !== ""
        width: parent.width
        height: bubble.height
        Rectangle {
            id: bubble
            anchors.right: parent.right
            width: Math.min(Math.max(120, parent.width * 0.78), qText.implicitWidth + 26)
            height: qText.height + 18
            radius: Look.square ? 0 : 14
            bottomRightRadius: Look.square ? 0 : 4
            color: Look.qBg
            border.width: Look.mono ? 1 : 0
            border.color: Look.ink
            Text {
                id: qText
                x: 13; y: 9
                width: parent.width - 26
                text: turn.question
                wrapMode: Text.Wrap
                color: Look.qInk
                lineHeight: 1.12
                font.family: Theme.t.font; font.pixelSize: Theme.fs(13)
            }
        }
    }

    // The answer, beside the sparkle
    Row {
        width: parent.width
        spacing: 10
        Rectangle {
            width: 28; height: 28
            radius: Look.ir
            color: Look.aiSoft
            border.width: 1
            border.color: Look.aiLine
            Sparkle {
                anchors.centerIn: parent
                size: 15; color: Look.aiInk
                // A slow pulse while it wakes or thinks (none with Reduce motion).
                // Only while shown: the live turn stays in the page, hidden, with
                // nothing asked, and a running animation redraws the window 60
                // times a second even out of sight
                SequentialAnimation on opacity {
                    running: turn.visible && (turn.status === "waking" || turn.status === "thinking") && !Theme.reduceMotion
                    loops: Animation.Infinite
                    alwaysRunToEnd: true
                    NumberAnimation { from: 1; to: 0.35; duration: 700; easing.type: Easing.InOutSine }
                    NumberAnimation { from: 0.35; to: 1; duration: 700; easing.type: Easing.InOutSine }
                }
            }
        }
        Column {
            width: parent.width - 38
            spacing: 6
            anchors.verticalCenter: turn.status === "waking" || turn.status === "thinking" ? parent.verticalCenter : undefined
            // Waiting for the first words
            Text {
                visible: turn.status === "waking" || turn.status === "thinking"
                width: parent.width
                text: turn.status === "waking" ? qsTr("Waking up…") : qsTr("Thinking…")
                color: Look.ink; font.family: Theme.t.font; font.pixelSize: Theme.fs(13); font.weight: Font.Medium
            }
            Text {
                visible: turn.status === "waking"
                width: parent.width
                wrapMode: Text.Wrap
                text: qsTr("The model is loading into memory, so the first answer takes a few seconds.")
                color: Look.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11.5)
            }
            AnswerText {
                visible: turn.answer !== ""
                width: parent.width
                text: turn.answer
            }
            // It couldn't answer: why, in plain words
            Rectangle {
                visible: turn.status === "failed"
                width: parent.width
                height: failRow.implicitHeight + 16
                radius: Look.ir
                color: Look.tone("bad").soft
                border.width: 1
                border.color: Look.tone("bad").line
                Row {
                    id: failRow
                    x: 10; y: 8
                    width: parent.width - 20
                    spacing: 8
                    PathIcon { size: 14; lineWidth: 2.2; color: Look.tone("bad").ink; path: Look.icons.warn }
                    Text {
                        width: parent.width - 22
                        text: turn.why
                        wrapMode: Text.Wrap
                        color: Look.ink; font.family: Theme.t.font; font.pixelSize: Theme.fs(12)
                    }
                }
            }
        }
    }

    Suggestions {
        visible: turn.suggestions.length > 0
        x: 38
        width: parent.width - 38
        items: turn.suggestions
        onPicked: (i) => turn.pickedSuggestion(i)
    }

    Row {
        visible: turn.meta !== ""
        x: 38
        width: parent.width - 38
        spacing: 6
        PathIcon { y: 1; size: 12; lineWidth: 2.2; color: Look.muted; path: turn.stopped ? Look.icons.stop : Look.icons.lock }
        Text {
            width: parent.width - 18
            text: turn.meta
            wrapMode: Text.Wrap
            color: Look.muted; font.family: Theme.t.font; font.pixelSize: Theme.fs(11)
        }
    }
}
