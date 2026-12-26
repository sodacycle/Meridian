import QtQuick

Item {
    id: frame

    property var picture: null
    property bool whole: false
    property int sourceWidth: 0
    readonly property alias status: image.status
    readonly property real focusX: picture && picture.focusX !== undefined ? picture.focusX : 0.5
    readonly property real focusY: picture && picture.focusY !== undefined ? picture.focusY : 0.5

    function place(room, size, focus) {
        return whole ? (room - size) / 2 : Math.max(room - size, Math.min(0, room / 2 - focus * size))
    }

    clip: true

    Image {
        id: image
        readonly property real across: implicitWidth > 0 ? frame.width / implicitWidth : 1
        readonly property real down: implicitHeight > 0 ? frame.height / implicitHeight : 1
        readonly property real grow: frame.whole ? Math.min(across, down) : Math.max(across, down)
        source: frame.picture ? frame.picture.source : ""
        sourceSize: frame.sourceWidth > 0 ? Qt.size(frame.sourceWidth, 0) : Qt.size(-1, -1)
        width: implicitWidth * grow
        height: implicitHeight * grow
        x: frame.place(frame.width, width, frame.focusX)
        y: frame.place(frame.height, height, frame.focusY)
        asynchronous: true
    }
}
