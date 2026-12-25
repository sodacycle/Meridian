import QtQuick
import QtQuick.Controls.Basic as Basic
import Meridian

Basic.MenuItem {
    id: item

    implicitWidth: label.implicitWidth + keys.implicitWidth + 80
    implicitHeight: 34
    leftPadding: 32
    rightPadding: 14
    font.pixelSize: Theme.textS
    Basic.ToolTip.visible: hovered && Basic.ToolTip.text.length > 0
    Basic.ToolTip.delay: 500
    Basic.ToolTip.text: (action && action.tip !== undefined) ? action.tip : ""

    contentItem: Item {
        Text {
            id: label
            anchors.verticalCenter: parent.verticalCenter
            text: item.text.replace(/&(.)/g, "$1")
            font: item.font
            color: item.enabled ? Theme.text : Theme.lineStrong
        }
        Text {
            id: keys
            anchors.right: parent.right
            anchors.rightMargin: item.subMenu ? 16 : 0
            anchors.verticalCenter: parent.verticalCenter
            text: item.action && item.action.shortcut ? item.action.shortcut : ""
            font: item.font
            color: item.enabled ? Theme.textSoft : Theme.lineStrong
        }
    }

    indicator: Text {
        x: 11
        anchors.verticalCenter: parent.verticalCenter
        visible: item.checked
        text: "✓"
        color: Theme.accent
        font.pixelSize: Theme.textS
    }

    arrow: Text {
        x: item.width - width - 12
        anchors.verticalCenter: parent.verticalCenter
        visible: item.subMenu
        text: "›"
        color: Theme.textSoft
        font.pixelSize: Theme.textL
    }

    background: Rectangle {
        color: item.highlighted && item.enabled ? Theme.surfaceTop : "transparent"
        radius: 4
    }
}
