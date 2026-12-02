import QtQuick

// Thin, medium and thick, as the design's width picker (pen sizes in screen pixels).
ChoiceGroup {
    kind: "width"
    options: [
        { value: 2, name: qsTr("Thin") },
        { value: 4, name: qsTr("Medium") },
        { value: 7, name: qsTr("Thick") }
    ]
    Accessible.name: qsTr("Width")
}
