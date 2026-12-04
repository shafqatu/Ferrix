import QtQuick
import Ferrix.Ui
import Ferrix.Passwords

// Import: a Ferrix export (and its passphrase) from the old install, or a CSV
// another browser or password manager saved. A CSV holds passwords in plain
// text, so afterwards Passwords offers to move it to the Trash.
Sheet {
    id: sheet
    required property var host
    required property var files
    property string from: "ferrix"          // ferrix, csv
    property string ferrixPath: ""
    property string csvPath: ""
    readonly property string path: from === "ferrix" ? ferrixPath : csvPath
    signal csvImported(string path)

    function open(file) {
        from = "ferrix"
        ferrixPath = file || ""; csvPath = ""
        passphrase.setValue("")
        passphrase.problem = ""
        show()
        if (ferrixPath !== "") Qt.callLater(() => passphrase.focusField())
        if (Passwords.start.fill) {
            ferrixPath = Passwords.exportFolder() + "/" + Passwords.exportName()
            passphrase.setValue("correct-meadow-lantern-orbit")
        }
    }
    function choose() {
        const csv = from === "csv"
        files.openIn("open", Passwords.lastFolder(), "", (p) => {
            if (csv) sheet.csvPath = p
            else { sheet.ferrixPath = p; Qt.callLater(() => passphrase.focusField()) }
        }, csv ? ["csv"] : ["ferrixpasswords"])
    }
    function go() {
        problem = ""
        passphrase.problem = ""
        busy = true
        if (from === "csv") Passwords.importCsv(csvPath)
        else Passwords.importFrom(ferrixPath, passphrase.value)
    }

    title: qsTr("Import passwords")
    intro: qsTr("Bring passwords onto this computer.")
    action: qsTr("Import")
    actionEnabled: path !== "" && (from === "csv" || passphrase.value !== "")
    onAccepted: go()
    onClosed: passphrase.setValue("")

    Connections {
        target: Passwords
        enabled: sheet.visible
        function onFinished(op, ok, message, result) {
            if (op !== "import" && op !== "csv") return
            sheet.busy = false
            if (!ok) {
                if (op === "import" && message.indexOf("passphrase") >= 0) passphrase.problem = message
                else if (message) sheet.problem = message
                return
            }
            sheet.close()
            sheet.host.toast(message)
            if (op === "csv") sheet.csvImported(result.path)
        }
    }

    component FileRow: Column {
        id: fileRow
        property string path: ""
        width: parent ? parent.width : 0
        spacing: 4
        Text { text: qsTr("File"); color: sheet.t.muted; font.family: sheet.t.font; font.pixelSize: Theme.fs(12) }
        Row {
            width: parent.width
            spacing: 8
            Rectangle {
                width: parent.width - chooseButton.width - 8; height: 34
                radius: sheet.c.fieldRadius
                color: sheet.c.fieldBg
                border.width: 1; border.color: sheet.c.fieldBorder
                Text {
                    anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideMiddle
                    text: fileRow.path !== "" ? Passwords.fileName(fileRow.path) : qsTr("No file chosen")
                    color: fileRow.path !== "" ? sheet.c.fieldText : sheet.c.muted
                    font.family: sheet.t.font; font.pixelSize: Theme.fs(13)
                }
                MouseArea { anchors.fill: parent; onClicked: sheet.choose() }
            }
            PushButton { id: chooseButton; anchors.verticalCenter: parent.verticalCenter; implicitHeight: 30; padding: 12; fontSize: 12; text: qsTr("Choose…"); onClicked: sheet.choose() }
        }
    }

    SheetBlock {
        radio: true
        checked: sheet.from === "ferrix"
        onPicked: sheet.from = "ferrix"
        head: qsTr("From a Ferrix export")
        text: qsTr("The locked .ferrixpasswords file from your old install: passwords, passkeys, codes and notes. Everything comes back; nothing is listed twice.")
        FileRow { visible: sheet.from === "ferrix"; path: sheet.ferrixPath }
        SheetField {
            id: passphrase
            visible: sheet.from === "ferrix"
            label: qsTr("Passphrase")
            secret: true
            placeholder: qsTr("The passphrase you chose when exporting")
            onEdited: problem = ""
            onAccepted: sheet.accept()
        }
    }
    SheetBlock {
        radio: true
        checked: sheet.from === "csv"
        onPicked: sheet.from = "csv"
        head: qsTr("From another browser or password manager")
        text: qsTr("A .csv file from Chrome, Firefox, Safari or Bitwarden: passwords only, CSV files carry no passkeys (sites with a passkey there need a new one here). They hold passwords in plain text, so after importing, Passwords offers to move the file to the Trash.")
        FileRow { visible: sheet.from === "csv"; path: sheet.csvPath }
    }
}
