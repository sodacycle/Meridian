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
        AppButton { objectName: "lookForNew"; text: qsTr("Look for new"); tip: scanner.directories.length === 0 ? qsTr("Add a folder first.") : enabled ? qsTr("Looks through these folders for photos that were added or removed. Nothing in them is changed.") : page.shell.waitTip; enabled: scanner.directories.length > 0 && !scanner.running && !organizer.running; onClicked: scanner.scanDirectories() },
        AppButton { objectName: "addFolder"; text: qsTr("Add a folder"); tip: enabled ? qsTr("Choose a folder with photos. Meridian reads them, and changes nothing.") : qsTr("Meridian is reading your photos. You can add a folder when it is finished."); primary: true; enabled: !scanner.running; onClicked: page.shell.addFolder() }
    ]

    ToolRow {
        width: parent.width
        objectName: "readingFolders"
        visible: scanner.running
        glyph: "photos"
        title: qsTr("%1 files read").arg(scanner.filesProcessed)
        body: scanner.currentFile
        AppButton { text: qsTr("Stop"); tip: qsTr("Stops reading. Photos read so far are kept, and the rest is read next time."); onClicked: scanner.cancel() }
    }
    ToolRow {
        width: parent.width
        objectName: "folderTelescope"
        glyph: "telescope"
        title: "Seestar"
        body: !seestarService.connected ? qsTr("Not connected")
            : (seestarService.hasMyWorks ? qsTr("Connected, %1 GB free") : qsTr("Connected, but no MyWorks folder was found, %1 GB free"))
              .arg((seestarService.freeBytes / 1e9).toFixed(1))
        AppButton { text: qsTr("Copy and sort…"); tip: qsTr("Goes to the page that copies photos from the telescope to this computer."); onClicked: page.shell.go("ready") }
    }
    Repeater {
        model: scanner.directories
        ToolRow {
            required property string modelData
            required property int index
            objectName: "folder-" + index
            width: page.innerWidth
            glyph: "folder"
            title: modelData.split("/").pop() || modelData
            body: modelData
            AppButton { text: qsTr("Open", "verb, on a button"); tip: qsTr("Shows this folder in your file manager."); quiet: true; onClicked: Qt.openUrlExternally(page.shell.folderUrl(modelData)) }
            AppButton { objectName: "removeFolder-" + index; text: qsTr("Remove from list"); tip: enabled ? qsTr("Meridian no longer looks here, and its photos leave the lists. The folder and the photos stay on your computer.") : qsTr("Meridian is reading your photos. You can remove a folder when it is finished."); enabled: !scanner.running; onClicked: scanner.removeDirectory(index) }
        }
    }
    AppText {
        visible: scanner.directories.length === 0
        width: parent.width
        soft: true
        text: qsTr("No folders yet.")
    }
}
