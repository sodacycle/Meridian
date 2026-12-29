import QtQuick
import QtQuick.Templates as T
import Meridian

T.ToolTip {
    id: control
    x: parent ? (parent.width - implicitWidth) / 2 : 0
    y: -implicitHeight - 4
    implicitWidth: Math.min(360, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: implicitContentHeight + topPadding + bottomPadding
    margins: 6
    padding: 8
    delay: 500
    closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutsideParent | T.Popup.CloseOnReleaseOutsideParent

    contentItem: Text { textFormat: Text.PlainText; text: control.text; font.pixelSize: 13; color: Theme.text; wrapMode: Text.WordWrap }
    background: Rectangle { radius: Theme.radiusS; color: Theme.surfaceTop; border.color: Theme.lineStrong }
}
