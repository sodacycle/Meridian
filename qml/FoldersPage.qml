import QtQuick
import QtQuick.Layouts
import Meridian

AppPage {
    id: page
    required property var shell

    title: qsTr("Folders")
    subtitle: qsTr("Where Meridian looks for your photos. Folders inside them are included.")
    scrolls: true
    maximumWidth: 900
    spacing: Theme.spaceS
    actions: [
        AppButton { text: qsTr("Look for new"); enabled: scanner.directories.length > 0 && !scanner.running && !organizer.running; onClicked: scanner.scanDirectories() },
        AppButton { text: qsTr("Add a folder"); primary: true; enabled: !scanner.running; onClicked: page.shell.addFolder() }
    ]

    ToolRow {
        width: parent.width
        visible: scanner.running
        glyph: "photos"
        title: qsTr("%1 files read").arg(scanner.filesProcessed)
        body: scanner.currentFile
        AppButton { text: qsTr("Stop"); onClicked: scanner.cancel() }
    }
    ToolRow {
        width: parent.width
        glyph: "telescope"
        title: "Seestar"
        body: !seestarService.connected ? qsTr("Not connected")
            : (seestarService.hasMyWorks ? qsTr("Connected, %1 GB free") : qsTr("Connected, but no MyWorks folder was found, %1 GB free"))
              .arg((seestarService.freeBytes / 1e9).toFixed(1))
        AppButton { text: qsTr("Copy and sort…"); onClicked: page.shell.go("ready") }
    }
    Repeater {
        model: scanner.directories
        ToolRow {
            required property string modelData
            required property int index
            width: page.innerWidth
            glyph: "folder"
            title: modelData.split("/").pop() || modelData
            body: modelData
            AppButton { text: qsTr("Open", "verb, on a button"); quiet: true; onClicked: Qt.openUrlExternally(page.shell.folderUrl(modelData)) }
            AppButton { text: qsTr("Remove from list"); enabled: !scanner.running; onClicked: scanner.removeDirectory(index) }
        }
    }
    AppText {
        visible: scanner.directories.length === 0
        width: parent.width
        soft: true
        text: qsTr("No folders yet.")
    }
}
