import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Meridian

AppPage {
    id: tools

    required property var shell
    readonly property bool can: scanner.directories.length > 0 && !shell.busy

    title: qsTr("File tools")
    subtitle: qsTr("One job at a time, on every folder in your list")
    scrolls: true
    maximumWidth: 900
    spacing: Theme.spaceS
    actions: AppButton { text: qsTr("Folders…"); onClicked: tools.shell.go("folders") }

    StatusBanner {
        width: parent.width
        visible: scanner.directories.length === 0
        glyph: "folder"
        title: qsTr("No folders yet")
        body: qsTr("Add the folder your photos are in, then come back here.")
        AppButton { text: qsTr("Add a folder"); primary: true; onClicked: tools.shell.addFolder() }
    }
    ToolRow {
        width: parent.width
        visible: organizer.running
        glyph: "tools"
        title: qsTr("Working…")
        body: organizer.statusText
        AppButton { text: qsTr("Stop"); onClicked: organizer.cancel() }
        below: ProgressBar { Layout.fillWidth: true; from: 0; to: Math.max(1, organizer.progressTotal); value: organizer.progressCurrent; indeterminate: organizer.progressTotal === 0 }
    }
    ToolRow {
        width: parent.width
        glyph: "create"
        title: qsTr("Siril Prep")
        body: qsTr("Moves photos into lights, darks, flats and biases folders, which Siril's scripts look for. A log is saved beside them.")
        AppButton { text: qsTr("Start"); enabled: tools.can; onClicked: tools.shell.runTool("siril") }
    }
    ToolRow {
        width: parent.width
        glyph: "photos"
        title: qsTr("Organize stacked files")
        body: qsTr("Moves finished stacks into a Stacked folder, so they are not mixed in with single photos.")
        AppButton { text: qsTr("Start"); enabled: tools.can; onClicked: tools.shell.runTool("stacked") }
    }
    ToolRow {
        width: parent.width
        glyph: "folder"
        title: qsTr("Find JPEGs")
        body: tools.shell.jpgCount > 0 ? (tools.shell.jpgCount === 1 ? qsTr("%1 JPEG found") : qsTr("%1 JPEGs found")).arg(tools.shell.jpgCount)
                                      : qsTr("Lists every JPEG in your folders. Nothing is changed until you choose.")
        AppButton { text: tools.shell.jpgCount > 0 ? qsTr("Look again") : qsTr("Start"); enabled: tools.can; onClicked: tools.shell.runTool("jpg") }
        below: RowLayout {
            visible: tools.shell.jpgCount > 0
            spacing: Theme.spaceS
            AppButton { text: qsTr("Show the list"); onClicked: tools.shell.go("files") }
            AppButton { text: qsTr("Clear the list"); onClicked: tools.shell.clearJpgs() }
            AppButton { text: qsTr("Move all to the Trash…"); enabled: tools.can; onClicked: tools.shell.askDeleteJpgs() }
        }
    }
    ToolRow {
        width: parent.width
        glyph: "tools"
        title: qsTr("Remove empty folders")
        body: qsTr("Tidies up folders with nothing in them after files have been moved.")
        AppButton { text: qsTr("Start"); enabled: tools.can; onClicked: tools.shell.runTool("empty") }
    }
    ToolRow {
        width: parent.width
        visible: tools.shell.log.lastLine !== ""
        glyph: "check"
        title: qsTr("Last result")
        body: tools.shell.log.lastLine
        AppButton { text: qsTr("Full log"); onClicked: tools.shell.go("activity") }
    }
}
