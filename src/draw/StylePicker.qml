import QtQuick

// Clean lines or hand-drawn ones.
ChoiceGroup {
    kind: "style"
    options: [
        { value: "normal", name: qsTr("Clean lines") },
        { value: "sketchy", name: qsTr("Hand-drawn") }
    ]
    Accessible.name: qsTr("Style")
}
