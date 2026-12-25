import QtQuick
import QtQuick.Templates as T
import Meridian

T.Dialog {
    id: control

    parent: T.Overlay.overlay
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    width: Math.min(480, parent ? parent.width - 2 * Theme.spaceL : 480)
    implicitHeight: header.implicitHeight + contentItem.implicitHeight + topPadding + bottomPadding
    leftPadding: Theme.spaceL
    rightPadding: Theme.spaceL
    topPadding: Theme.spaceM
    bottomPadding: Theme.spaceL
    modal: true
    focus: true

    header: SectionHeading {
        text: control.title
        leftPadding: Theme.spaceL
        rightPadding: Theme.spaceL
        topPadding: Theme.spaceL
    }

    background: Rectangle {
        radius: Theme.radiusM
        color: Theme.surface
        border.color: Theme.lineStrong
        border.width: 1
    }

    T.Overlay.modal: Rectangle { color: "#b3060a0d" }
}
