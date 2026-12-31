import QtQuick
import QtQuick.Templates as T
import Meridian

T.CheckBox {
    id: control
    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    implicitHeight: Math.max(implicitContentHeight, implicitIndicatorHeight) + topPadding + bottomPadding
    padding: 4
    spacing: 8
    font.pixelSize: Theme.textS
    Accessible.name: text

    indicator: Rectangle {
        implicitWidth: 18
        implicitHeight: 18
        x: control.leftPadding
        y: (control.height - height) / 2
        radius: 4
        opacity: control.enabled ? 1 : 0.5
        color: control.checked ? Theme.accent : Theme.surfaceHigh
        border.width: control.visualFocus ? Theme.focusWidth : 1
        border.color: control.visualFocus ? Theme.focus : control.checked ? Theme.accent : Theme.lineStrong
        Text { anchors.centerIn: parent; visible: control.checked; text: "✓"; color: Theme.accentInk; font.pixelSize: 13; font.bold: true }
    }
    contentItem: Text {
        textFormat: Text.PlainText
        leftPadding: control.indicator.width + control.spacing
        text: control.text
        font: control.font
        color: control.enabled ? Theme.text : Theme.lineStrong
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
