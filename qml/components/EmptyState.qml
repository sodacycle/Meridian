import QtQuick
import Meridian

Flickable {
    id: empty

    property string glyph: ""
    property string title: ""
    property string body: ""
    property string note: ""
    default property alias actions: actionFlow.data

    contentWidth: width
    contentHeight: Math.max(height, column.height + 2 * Theme.spaceL)
    clip: true
    boundsBehavior: Flickable.StopAtBounds

    Column {
        id: column
        anchors.centerIn: parent
        width: Math.min(520, empty.width - 2 * Theme.spaceL)
        spacing: Theme.spaceM

        GlyphIcon {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 56
            height: 56
            name: empty.glyph
            tint: Theme.accent
        }
        Text {
            textFormat: Text.PlainText
            width: parent.width
            text: empty.title
            color: Theme.text
            font.pixelSize: 22
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
        }
        AppText {
            width: parent.width
            visible: text !== ""
            text: empty.body
            soft: true
            horizontalAlignment: Text.AlignHCenter
        }
        Row {
            id: actionFlow
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Theme.spaceS
        }
        AppText {
            width: parent.width
            visible: text !== ""
            text: empty.note
            soft: true
            font.pixelSize: Theme.textS
            horizontalAlignment: Text.AlignHCenter
        }
    }
}
