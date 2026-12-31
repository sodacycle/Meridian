import QtQuick
import QtQuick.Templates as T
import Meridian

T.Slider {
    id: control
    implicitWidth: horizontal ? 160 : 24
    implicitHeight: horizontal ? 24 : 160
    padding: 4
    Keys.onShortcutOverride: function(event) { event.accepted = event.key === Qt.Key_Left || event.key === Qt.Key_Right }

    handle: Rectangle {
        x: control.leftPadding + (control.horizontal ? control.visualPosition * (control.availableWidth - width) : (control.availableWidth - width) / 2)
        y: control.topPadding + (control.horizontal ? (control.availableHeight - height) / 2 : control.visualPosition * (control.availableHeight - height))
        width: 16
        height: 16
        radius: 8
        color: !control.enabled ? Theme.lineStrong : control.pressed || control.hovered ? Theme.accentHigh : Theme.accent
        border.width: control.visualFocus ? Theme.focusWidth : 0
        border.color: Theme.focus
    }
    background: Rectangle {
        x: control.leftPadding + (control.horizontal ? 0 : (control.availableWidth - width) / 2)
        y: control.topPadding + (control.horizontal ? (control.availableHeight - height) / 2 : 0)
        width: control.horizontal ? control.availableWidth : 4
        height: control.horizontal ? 4 : control.availableHeight
        radius: 2
        color: Theme.surfaceTop
        Rectangle {
            y: control.horizontal ? 0 : control.visualPosition * parent.height
            width: control.horizontal ? control.position * parent.width : parent.width
            height: control.horizontal ? parent.height : control.position * parent.height
            radius: 2
            color: control.enabled ? Theme.accentLow : Theme.lineStrong
        }
    }
}
