import QtQuick
import QtQuick.Controls
import Meridian

AppPage {
    id: page
    required property var shell

    title: qsTr("Activity log")
    subtitle: qsTr("What Meridian has done to your files since you opened it")
    actions: AppButton { objectName: "logClear"; text: qsTr("Clear", "verb, on a button"); tip: enabled ? qsTr("Empties this list. It does not undo anything.") : qsTr("The list is already empty."); enabled: page.shell.log.text !== ""; onClicked: page.shell.log.clear() }

    area: Rectangle {
        objectName: "logText"
        anchors.fill: parent
        radius: Theme.radiusM
        color: Theme.surface
        border.color: Theme.line
        ScrollView {
            anchors.fill: parent
            anchors.margins: Theme.spaceS
            TextArea {
                property string tip: qsTr("The newest line is at the bottom. You can select text and copy it. The list is gone when you close Meridian.")
                Accessible.description: tip
                readOnly: true
                selectByMouse: true
                text: page.shell.log.text !== "" ? page.shell.log.text : qsTr("Nothing yet.")
                textFormat: TextEdit.PlainText
                color: page.shell.log.text !== "" ? Theme.text : Theme.textSoft
                font.pixelSize: Theme.textS
                font.family: Theme.fixedFont
                wrapMode: TextEdit.Wrap
                background: null
                onTextChanged: cursorPosition = length
            }
        }
    }
}
