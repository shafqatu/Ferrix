import QtQuick

// One of the 256 pictures of the code, in this look's colours. (Never turned
// round in a window read from the right: src/language keeps pictures upright.)
Image {
    property string picture: ""
    property int size: 168
    width: size; height: size
    source: FriendLook.picture(picture)
    sourceSize: Qt.size(Math.ceil(size * Math.max(1, Screen.devicePixelRatio)), Math.ceil(size * Math.max(1, Screen.devicePixelRatio)))
    fillMode: Image.PreserveAspectFit
    Accessible.ignored: true            // its name stands under it
}
