import QtQuick
import QtQuick.Templates as T
import Meridian

T.ProgressBar {
    id: control
    implicitWidth: 160
    implicitHeight: 8

    contentItem: Item {
        clip: true
        Rectangle {
            id: fill
            readonly property real portion: control.indeterminate ? 0.3 : control.position
            property real sweep: 0
            width: parent.width * portion
            height: parent.height
            x: control.indeterminate ? (parent.width + width) * sweep - width : 0
            radius: height / 2
            color: Theme.accent
            NumberAnimation on sweep {
                running: control.indeterminate && control.visible
                loops: Animation.Infinite
                from: 0; to: 1; duration: 1400
            }
        }
    }
    background: Rectangle { radius: height / 2; color: Theme.surfaceTop }
}
