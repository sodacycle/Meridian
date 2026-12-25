import QtQuick
import Meridian

Rectangle {
    property bool selected: false
    property bool hovered: false
    property bool focused: false

    radius: Theme.radiusM
    color: selected ? Theme.accentTint : hovered ? Theme.surfaceHigh : Theme.surface
    border.width: selected ? 2 : 1
    border.color: selected ? Theme.accent : hovered ? Theme.lineStrong : Theme.line

    FocusRing {
        shown: parent.focused
        radius: Theme.radiusM + 3
        z: 2
    }
}
