import QtQuick
import QtQuick.Templates as T
import Meridian

T.AbstractButton {
    id: control

    property string glyph: ""
    property string label: ""
    property string tip: ""
    property bool showLabel: true
    property bool strong: false
    property bool opened: false
    property bool current: false
    property bool pointedAt: false

    implicitWidth: 200
    implicitHeight: 40
    hoverEnabled: true
    Accessible.name: label
    Accessible.description: tip
    Accessible.selected: opened || current
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    contentItem: Item {
        GlyphIcon {
            id: icon
            visible: control.glyph !== ""
            x: control.showLabel ? 16 : (parent.width - width) / 2
            anchors.verticalCenter: parent.verticalCenter
            width: control.strong ? 24 : 20
            height: width
            name: control.glyph
            tint: !control.enabled ? Theme.line : control.opened ? Theme.accent : control.hovered ? Theme.text : Theme.textSoft
        }
        Text {
            textFormat: Text.PlainText
            visible: control.showLabel
            anchors { left: parent.left; leftMargin: 52; right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
            text: control.label
            elide: Text.ElideRight
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 11
            color: control.current ? Theme.accentInk : control.opened || control.hovered ? Theme.text : Theme.textSoft
            font.pixelSize: control.strong ? Theme.textM : Theme.textS
            font.weight: control.current || (control.strong && control.opened) ? Font.DemiBold : Font.Normal
        }
    }

    background: Rectangle {
        color: control.current ? Theme.accent
             : control.opened ? Theme.surfaceHigh
             : control.enabled && control.hovered ? Theme.surface : "transparent"
        radius: control.showLabel ? 0 : Theme.radiusS
        Rectangle {
            anchors.fill: parent
            anchors.margins: 2
            visible: control.pointedAt
            color: Theme.accentTint
            radius: Theme.radiusS
            border.width: 1
            border.color: Theme.accent
        }
        FocusRing { shown: control.visualFocus; anchors.margins: 1 }
    }
}
