import QtQuick
import QtQuick.Templates as T
import Meridian

T.SpinBox {
    id: control
    implicitWidth: 110
    implicitHeight: 32
    leftPadding: 32
    rightPadding: 32
    font.pixelSize: Theme.textS
    validator: IntValidator { bottom: Math.min(control.from, control.to); top: Math.max(control.from, control.to) }

    contentItem: TextInput {
        text: control.displayText
        font: control.font
        color: control.enabled ? Theme.text : Theme.lineStrong
        selectionColor: Theme.accent
        selectedTextColor: Theme.accentInk
        horizontalAlignment: Qt.AlignHCenter
        verticalAlignment: Qt.AlignVCenter
        readOnly: !control.editable
        validator: control.validator
        inputMethodHints: control.inputMethodHints
    }
    up.indicator: Item {
        x: control.width - width
        width: 30
        height: control.height
        Text { anchors.centerIn: parent; text: "+"; font.pixelSize: 16; color: enabled ? (control.up.hovered ? Theme.accent : Theme.text) : Theme.lineStrong }
    }
    down.indicator: Item {
        width: 30
        height: control.height
        Text { anchors.centerIn: parent; text: "−"; font.pixelSize: 16; color: enabled ? (control.down.hovered ? Theme.accent : Theme.text) : Theme.lineStrong }
    }
    background: Rectangle {
        radius: Theme.radiusS
        color: Theme.surfaceHigh
        border.width: control.visualFocus ? Theme.focusWidth : 1
        border.color: control.visualFocus ? Theme.focus : Theme.line
    }
}
