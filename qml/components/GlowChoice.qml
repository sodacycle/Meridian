import QtQuick
import QtQuick.Controls
import Meridian

Flow {
    id: set

    property string name: ""
    objectName: name
    property var choices: []
    property string value: ""
    property bool usable: true
    property bool stacked: false
    property string whyNot: ""

    signal chosen(string value)

    spacing: 4

    Repeater {
        model: set.choices
        Button {
            required property var modelData
            required property int index
            property string tip: enabled ? modelData.tip : set.whyNot !== "" ? set.whyNot : modelData.tip
            objectName: set.name + "-" + modelData.value
            width: set.stacked || index === set.choices.length - 1 && index % 2 === 0 ? set.width : Math.floor((set.width - set.spacing) / 2)
            implicitHeight: 28
            enabled: set.usable
            text: modelData.label
            checkable: true
            checked: set.value === modelData.value
            Accessible.role: Accessible.RadioButton
            Accessible.description: tip
            Keys.onReturnPressed: click()
            Keys.onEnterPressed: click()
            contentItem: Text {
                textFormat: Text.PlainText
                text: parent.text
                font: parent.font
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 11
                color: !parent.enabled ? Theme.lineStrong : parent.checked ? Theme.accent : Theme.text
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            onClicked: {
                checked = Qt.binding(function() { return set.value === modelData.value })
                set.chosen(modelData.value)
            }
        }
    }
}
