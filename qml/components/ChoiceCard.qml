import QtQuick
import QtQuick.Templates as T
import Meridian

T.AbstractButton {
    id: control

    property string glyph: ""
    property string body: ""
    property string tip: ""

    implicitHeight: words.implicitHeight + topPadding + bottomPadding
    padding: 20
    hoverEnabled: true
    font.pixelSize: Theme.textL
    font.weight: Font.DemiBold
    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.description: body === "" || tip === "" ? body + tip : body + " " + tip
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    contentItem: Item {
        GlyphIcon {
            id: icon
            width: 36
            height: 36
            name: control.glyph
            tint: Theme.accent
        }
        Column {
            id: words
            anchors.left: icon.right
            anchors.leftMargin: Theme.spaceM
            anchors.right: parent.right
            spacing: 6
            Text {
                width: parent.width
                topPadding: 5
                text: control.text
                font: control.font
                color: Theme.text
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
            AppText {
                width: parent.width
                text: control.body
                soft: true
            }
        }
    }

    background: AppCard {
        hovered: control.hovered
        selected: control.down
        focused: control.visualFocus
    }
}
