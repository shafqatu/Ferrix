import QtQuick

// One of Ferrix's illustrated icons, drawn for the current theme
// (branding/icons, rendered to /usr/share/ferrix/icons/<theme>/<id>.png by
// the image build). `available` is false when the picture isn't installed,
// so callers can fall back to a line icon.
Item {
    id: icon
    property string iconId: ""
    property int size: 48
    readonly property string themeKey: ({ "Frosted": "frosted", "Glass": "glass", "Gel": "gel", "Unix Classic": "unix",
                                          "Gray Classic": "gray", "Mono": "mono" })[Theme.name] || "frosted"
    readonly property bool available: pic.status === Image.Ready
    width: size; height: size
    Image {
        id: pic
        anchors.fill: parent
        source: icon.iconId ? "file:///usr/share/ferrix/icons/" + icon.themeKey + "/" + icon.iconId + ".png" : ""
        sourceSize: Qt.size(128, 128)
        smooth: true
        mipmap: true
    }
}
