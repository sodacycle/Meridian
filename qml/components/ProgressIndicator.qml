import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Meridian

Item {
    id: root
    implicitHeight: content.implicitHeight
    implicitWidth: 200

    property bool scannerRunning: false
    property bool organizerRunning: false

    ColumnLayout {
        id: content
        width: parent.width
        spacing: 2

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            ProgressBar {
                property string tip: qsTr("Moves for as long as Meridian is working on your files.")
                Accessible.description: tip
                Layout.fillWidth: true
                indeterminate: root.scannerRunning || root.organizerRunning
                value: 0
                from: 0
                to: 1
            }

            Text {
                textFormat: Text.PlainText
                text: root.scannerRunning
                      ? qsTr("Scanning… %1 files").arg(scanner.filesProcessed)
                      : root.organizerRunning
                        ? organizer.statusText
                        : ""
                color: Theme.textSoft
                font.pixelSize: 13
                visible: root.scannerRunning || root.organizerRunning
            }
        }

        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            text: scanner.currentFile
            color: Theme.textSoft
            font.pixelSize: 12
            elide: Text.ElideMiddle
            visible: root.scannerRunning && scanner.currentFile !== ""
        }
    }
}
