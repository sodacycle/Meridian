import QtQuick
import QtQuick.Templates as T
import Meridian

T.Button {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth, implicitContentWidth + 24)
    implicitHeight: Math.max(implicitBackgroundHeight, implicitContentHeight + topPadding + bottomPadding)
    leftPadding: 4
    rightPadding: 4
    topPadding: 4
    bottomPadding: 4
    font.pixelSize: Theme.textS
    Accessible.name: text

    contentItem: Text {
        textFormat: Text.PlainText
        text: control.text
        font: control.font
        color: !control.enabled ? Theme.lineStrong
             : control.highlighted ? Theme.accentInk
             : control.checked ? Theme.accent : Theme.text
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        implicitWidth: 32
        implicitHeight: 32
        radius: Theme.radiusS
        color: control.highlighted && control.enabled ? (control.hovered ? Theme.accentHigh : Theme.accent)
             : control.checked ? Theme.accentTint
             : control.down ? Theme.line
             : control.hovered && control.enabled ? Theme.surfaceTop
             : control.flat ? "transparent" : Theme.surfaceHigh
        border.width: control.visualFocus ? Theme.focusWidth : control.flat && !control.checked ? 0 : 1
        border.color: control.visualFocus ? Theme.focus : control.checked ? Theme.accentLow : Theme.line
    }
}
