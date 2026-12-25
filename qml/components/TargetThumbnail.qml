import QtQuick
import Meridian

Rectangle {
    id: thumb

    property string path: ""

    color: Theme.background
    clip: true

    GlyphIcon {
        anchors.centerIn: parent
        name: "photos"
        tint: Theme.lineStrong
        visible: picture.status !== Image.Ready
    }

    Image {
        id: picture
        anchors.fill: parent
        source: thumb.path !== "" ? "image://fitsprovider/" + encodeURIComponent(thumb.path) : ""
        sourceSize: Qt.size(480, 480)
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        opacity: status === Image.Ready ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 2 * Theme.quick } }
    }
}
