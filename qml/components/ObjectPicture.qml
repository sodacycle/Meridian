import QtQuick
import Meridian

Item {
    id: frame

    property var picture: null
    property bool crop: false
    readonly property bool ready: image.status === Image.Ready

    Rectangle {
        anchors.fill: parent
        color: "#000000"
        visible: frame.ready
    }
    Image {
        id: image
        anchors.fill: parent
        source: frame.picture ? frame.picture.source : ""
        fillMode: frame.crop ? Image.PreserveAspectCrop : Image.PreserveAspectFit
        clip: frame.crop
        asynchronous: true
    }
}
