import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Meridian

T.RadioButton {
    id: control

    property string note: ""
    property string tip: ""

    Layout.fillWidth: true
    Layout.fillHeight: true
    Layout.preferredWidth: 1
    implicitWidth: 200
    implicitHeight: words.implicitHeight + 16
    hoverEnabled: true
    autoExclusive: false
    font.pixelSize: Theme.textM
    Accessible.name: text
    Accessible.description: note === "" || tip === "" ? note + tip : note + " " + tip
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    indicator: Rectangle {
        x: 12
        y: 10
        width: 20
        height: 20
        radius: 10
        color: "transparent"
        border.width: 2
        border.color: control.checked ? Theme.accent : Theme.lineStrong
        Rectangle {
            anchors.centerIn: parent
            width: 10
            height: 10
            radius: 5
            visible: control.checked
            color: Theme.accent
        }
    }
    contentItem: Item {
        Column {
            id: words
            anchors { left: parent.left; leftMargin: 44; right: parent.right; rightMargin: 12; top: parent.top; topMargin: 8 }
            spacing: 1
            AppText { width: parent.width; text: control.text; opacity: control.enabled ? 1 : 0.5 }
            AppText { width: parent.width; visible: text !== ""; text: control.note; soft: true; font.pixelSize: Theme.textS; opacity: control.enabled ? 1 : 0.5 }
        }
    }
    background: Rectangle {
        radius: Theme.radiusS
        color: control.checked ? Theme.accentTint : control.hovered && control.enabled ? Theme.surfaceHigh : "transparent"
        border.width: 1
        border.color: control.checked ? Theme.accentLow : Theme.line
        FocusRing { shown: control.visualFocus; anchors.margins: 0 }
    }
}
