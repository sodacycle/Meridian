import QtQuick
import Meridian

Rectangle {
    id: bubble

    property string text: ""
    property real room: 360

    objectName: "tipBubble"
    width: Math.min(360, room, Math.ceil(words.implicitWidth + 2 * words.x))
    height: words.height + 2 * words.y
    z: 2000000
    visible: false
    radius: Theme.radiusS
    color: Theme.surfaceTop
    border.color: Theme.lineStrong
    Accessible.ignored: true

    Text {
        id: words
        x: 10
        y: 8
        width: bubble.width - 2 * x
        text: bubble.text
        textFormat: Text.PlainText
        font.pixelSize: 13
        lineHeight: 1.15
        color: Theme.text
        wrapMode: Text.Wrap
    }
}
