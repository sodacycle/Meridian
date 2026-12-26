import QtQuick
import Meridian

Rectangle {
    id: thumb

    property string name: ""
    property string asked: ""
    readonly property var picture: libraryPictures.pictures[name] || null

    function ask() {
        var now = visible ? name : ""
        if (now === asked) return
        if (asked !== "") libraryPictures.leave(asked)
        asked = now
        if (asked !== "") libraryPictures.want(asked)
    }
    onNameChanged: ask()
    onVisibleChanged: ask()
    Component.onCompleted: ask()
    Component.onDestruction: if (asked !== "") libraryPictures.leave(asked)

    color: Theme.background
    clip: true

    GlyphIcon {
        anchors.centerIn: parent
        name: "photos"
        tint: Theme.lineStrong
        visible: picture.status !== Image.Ready
    }

    FocusImage {
        id: picture
        anchors.fill: parent
        picture: thumb.picture
        sourceWidth: 480
        opacity: status === Image.Ready ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 2 * Theme.quick } }
    }
}
