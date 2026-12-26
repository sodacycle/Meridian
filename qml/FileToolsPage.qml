import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Meridian

AppPage {
    id: tools

    required property var shell
    readonly property bool can: scanner.directories.length > 0 && !shell.busy
    readonly property string cannot: scanner.directories.length === 0 ? qsTr("Add a folder first.") : shell.waitTip

    title: qsTr("File tools")
    subtitle: qsTr("One job at a time, on every folder in your list")
    scrolls: true
    maximumWidth: 900
    spacing: Theme.spaceS
    actions: AppButton { text: qsTr("Folders…"); tip: qsTr("Shows which folders these jobs work on. You can add or remove some."); onClicked: tools.shell.go("folders") }

    StatusBanner {
        width: parent.width
        objectName: "toolsNoFolders"
        visible: scanner.directories.length === 0
        glyph: "folder"
        title: qsTr("No folders yet")
        body: qsTr("Add the folder your photos are in, then come back here.")
        AppButton { text: qsTr("Add a folder"); tip: qsTr("Choose the folder your photos are in. It is added to your list."); primary: true; onClicked: tools.shell.addFolder() }
    }
    ToolRow {
        width: parent.width
        objectName: "toolProgress"
        visible: organizer.running
        glyph: "tools"
        title: qsTr("Working…")
        body: organizer.statusText
        AppButton { text: qsTr("Stop"); tip: qsTr("Stops this job. Files already moved stay in their new place."); onClicked: organizer.cancel() }
        below: ProgressBar { property string tip: qsTr("How far this job is."); Accessible.description: tip; Layout.fillWidth: true; from: 0; to: Math.max(1, organizer.progressTotal); value: organizer.progressCurrent; indeterminate: organizer.progressTotal === 0 }
    }
    ToolRow {
        width: parent.width
        glyph: "create"
        objectName: "toolSiril"
        title: qsTr("Siril Prep")
        body: qsTr("Moves photos into lights, darks, flats and biases folders, which Siril's scripts look for. A log is saved beside them.")
        AppButton { text: qsTr("Start"); enabled: tools.can; onClicked: tools.shell.runTool("siril"); tip: tools.can ? qsTr("Starts at once and moves the files, in every folder in your list. You can stop it, but not undo it.") : tools.cannot }
    }
    ToolRow {
        width: parent.width
        glyph: "photos"
        objectName: "toolStacked"
        title: qsTr("Organize stacked files")
        body: qsTr("Moves finished stacks into a Stacked folder, so they are not mixed in with single photos.")
        AppButton { text: qsTr("Start"); enabled: tools.can; onClicked: tools.shell.runTool("stacked"); tip: tools.can ? qsTr("Starts at once and moves finished stacks into a folder called Stacked, next to where they are now. You can stop it, but not undo it.") : tools.cannot }
    }
    ToolRow {
        width: parent.width
        glyph: "folder"
        objectName: "toolJpegs"
        title: qsTr("Find JPEGs")
        body: tools.shell.jpgCount > 0 ? (tools.shell.jpgCount === 1 ? qsTr("%1 JPEG found") : qsTr("%1 JPEGs found")).arg(tools.shell.jpgCount)
                                      : qsTr("Lists every JPEG in your folders. Nothing is changed until you choose.")
        AppButton { text: tools.shell.jpgCount > 0 ? qsTr("Look again") : qsTr("Start"); tip: tools.can ? qsTr("Only looks and makes a list. No file is moved.") : tools.cannot; enabled: tools.can; onClicked: tools.shell.runTool("jpg") }
        below: RowLayout {
            visible: tools.shell.jpgCount > 0
            spacing: Theme.spaceS
            AppButton { text: qsTr("Show the list"); tip: qsTr("Shows the JPEGs in All files, in place of your photos."); onClicked: tools.shell.go("files") }
            AppButton { text: qsTr("Clear the list"); tip: qsTr("Forgets the list and shows your photos in All files again. The JPEGs stay where they are."); onClicked: tools.shell.clearJpgs() }
            AppButton { text: qsTr("Move all to the Trash…"); tip: tools.can ? qsTr("Asks first, then moves every JPEG in your folders to the Trash.") : tools.cannot; enabled: tools.can; onClicked: tools.shell.askDeleteJpgs() }
        }
    }
    ToolRow {
        width: parent.width
        glyph: "tools"
        objectName: "toolEmpty"
        title: qsTr("Remove empty folders")
        body: qsTr("Tidies up folders with nothing in them after files have been moved.")
        AppButton { text: qsTr("Start"); enabled: tools.can; onClicked: tools.shell.runTool("empty"); tip: tools.can ? qsTr("Removes every folder with nothing in it, in all the folders in your list. Folders with files stay.") : tools.cannot }
    }
    ToolRow {
        width: parent.width
        visible: tools.shell.log.lastLine !== ""
        glyph: "check"
        objectName: "toolLast"
        title: qsTr("Last result")
        body: tools.shell.log.lastLine
        AppButton { text: qsTr("Full log"); tip: qsTr("Shows everything Meridian has done to your files since you opened it."); onClicked: tools.shell.go("activity") }
    }
}
