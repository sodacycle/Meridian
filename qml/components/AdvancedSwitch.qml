import QtQuick
import QtQuick.Templates as T
import Meridian

T.Switch {
    id: control

    property bool pointedAt: false

    text: qsTr("Advanced")
    implicitWidth: label.implicitWidth + track.width + spacing + leftPadding + rightPadding
    implicitHeight: Theme.controlHeight
    leftPadding: 8
    rightPadding: 8
    spacing: 10
    hoverEnabled: true
    font.pixelSize: Theme.textM
    Accessible.name: text
    Accessible.description: qsTr("Adds more pages to the menu and more numbers to each page")
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    indicator: Rectangle {
        id: track
        x: control.width - width - control.rightPadding
        anchors.verticalCenter: parent.verticalCenter
        width: 44
        height: 24
        radius: 12
        color: control.checked ? Theme.accent : Theme.surfaceTop
        border.width: 1
        border.color: control.checked ? Theme.accent : Theme.lineStrong

        Rectangle {
            x: control.checked ? parent.width - width - 4 : 4
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            radius: 8
            color: control.checked ? Theme.accentInk : Theme.text
            Behavior on x { NumberAnimation { duration: Theme.quick } }
        }
    }

    contentItem: Text {
        id: label
        text: control.text
        font: control.font
        color: control.checked || control.hovered ? Theme.text : Theme.textSoft
        verticalAlignment: Text.AlignVCenter
    }

    background: Item {
        Rectangle {
            anchors.fill: parent
            visible: control.pointedAt
            color: Theme.accentTint
            radius: Theme.radiusS
            border.width: 1
            border.color: Theme.accent
        }
        FocusRing { shown: control.visualFocus; anchors.margins: 0 }
    }
}
