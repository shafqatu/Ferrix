import QtQuick

// How boxes and ellipses are filled: not at all, tinted, or solid (hachure
// lines in the hand-drawn style).
ChoiceGroup {
    kind: "fill"
    options: [
        { value: "none", name: qsTr("No fill") },
        { value: "semi", name: qsTr("Tinted fill") },
        { value: "solid", name: qsTr("Solid fill") }
    ]
    Accessible.name: qsTr("Fill")
}
