import QtQuick
import QtQuick.Templates as T
import Meridian

Row {
    id: chips

    property var choices: []
    property string value: ""
    signal chosen(string value)

    spacing: 6

    Repeater {
        model: chips.choices
        T.AbstractButton {
            id: chip
            required property var modelData
            readonly property bool on: chips.value === modelData.value
            readonly property string tip: modelData.tip || ""
            objectName: "chip-" + modelData.label
            width: label.implicitWidth + 28
            height: 34
            hoverEnabled: true
            Accessible.name: modelData.label
            Accessible.description: tip
            Accessible.checked: on
            onClicked: chips.chosen(modelData.value)
            Keys.onReturnPressed: click()
            contentItem: Text {
                textFormat: Text.PlainText
                id: label
                text: chip.modelData.label
                color: chip.on ? Theme.accentHigh : Theme.text
                font.pixelSize: Theme.textS
                font.weight: chip.on ? Font.DemiBold : Font.Normal
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                radius: 17
                color: chip.on ? Theme.accentTint : chip.hovered ? Theme.surfaceTop : Theme.surface
                border.width: 1
                border.color: chip.on ? Theme.accentLow : Theme.line
                FocusRing { shown: chip.visualFocus; anchors.margins: 0 }
            }
        }
    }
}
