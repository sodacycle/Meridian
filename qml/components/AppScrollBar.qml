import QtQuick
import QtQuick.Templates as T
import Meridian

T.ScrollBar {
    id: control

    implicitWidth: vertical ? 12 : 100
    implicitHeight: vertical ? 100 : 12
    padding: 2
    minimumSize: 0.08
    visible: policy !== T.ScrollBar.AlwaysOff && size < 1.0

    contentItem: Rectangle {
        radius: 4
        color: control.pressed ? Theme.textSoft : control.hovered ? Theme.lineStrong : Theme.surfaceTop
    }
}
