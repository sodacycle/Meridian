import QtQuick
import QtQuick.Controls
import Meridian

Column {
    id: share

    property string key: ""
    property string label: ""
    property string tip: ""
    property real value: 0
    property bool usable: true
    property string whyNot: ""

    signal moved(string key, real value)

    Item {
        property string tip: share.usable ? share.tip : share.whyNot
        Accessible.description: tip
        width: parent.width
        height: words.height
        Text {
            textFormat: Text.PlainText
            id: words
            anchors { left: parent.left; right: number.left; rightMargin: 4 }
            text: share.label
            color: Theme.textSoft
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }
        Text { textFormat: Text.PlainText; id: number; anchors.right: parent.right; text: Math.round(share.value * 100) + "%"; color: Theme.text; font.pixelSize: 12; font.family: Theme.fixedFont }
    }
    Slider {
        objectName: "glow-" + share.key
        property string tip: enabled ? share.tip : share.whyNot
        Accessible.name: share.label
        Accessible.description: tip
        width: parent.width
        enabled: share.usable
        from: 0
        to: 1
        stepSize: 0.01
        value: share.value
        onMoved: share.moved(share.key, value)
    }
}
