import QtQuick
import QtQuick.Templates as T
import Meridian

T.Button {
    id: control

    property bool primary: false
    property bool quiet: false
    property string tip: ""

    implicitWidth: Math.max(quiet ? 0 : 88, contentItem.implicitWidth + leftPadding + rightPadding)
    implicitHeight: Theme.controlHeight
    leftPadding: quiet ? 12 : 18
    rightPadding: leftPadding
    font.pixelSize: Theme.textM
    font.weight: primary ? Font.DemiBold : Font.Medium
    hoverEnabled: true
    Accessible.name: text
    Accessible.description: tip
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    contentItem: Text {
        textFormat: Text.PlainText
        text: control.text
        font: control.font
        color: !control.enabled ? Theme.lineStrong
             : control.primary  ? Theme.accentInk
             : control.quiet    ? Theme.accentHigh
             :                    Theme.text
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    background: Rectangle {
        radius: Theme.radiusS
        color: !control.enabled ? (control.quiet ? "transparent" : Theme.surface)
             : control.primary  ? (control.down ? Theme.accentLow : control.hovered ? Theme.accentHigh : Theme.accent)
             : control.quiet    ? (control.down || control.hovered ? Theme.surfaceHigh : "transparent")
             :                    (control.down || control.hovered ? Theme.surfaceTop : Theme.surfaceHigh)
        border.width: control.primary || control.quiet ? 0 : 1
        border.color: Theme.line
        FocusRing { shown: control.visualFocus }
    }
}
