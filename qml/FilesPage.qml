import QtQuick
import Meridian

AppPage {
    id: page

    required property var shell
    property alias view: view
    readonly property bool hasFile: view.selectedFilePath !== ""

    function act(kind) {
        dialog.kind = kind
        if (appSettings.confirmRejectDelete) dialog.open()
        else dialog.accept()
    }

    title: qsTr("All files")
    subtitle: qsTr("Every photo with the details stored in it. Click a heading to sort.")
    actions: [
        AppButton { objectName: "fileOpen"; text: qsTr("Open", "verb, on a button"); tip: enabled ? qsTr("Opens this photo in the photo viewer.") : qsTr("Click a photo in the list first."); enabled: page.hasFile; onClicked: page.shell.viewerManager.openFile(view.selectedFilePath) },
        AppButton { text: qsTr("Open in Siril"); tip: !page.hasFile ? qsTr("Click a photo in the list first.") : enabled ? qsTr("Starts Siril with this photo open. The first time, Meridian may ask where Siril is.") : qsTr("Meridian is already getting photos ready for Siril."); enabled: page.hasFile && !sirilService.opening; onClicked: sirilService.openFiles([view.selectedFilePath], "") },
        AppButton { objectName: "fileReject"; text: qsTr("Reject"); tip: enabled ? qsTr("Moves this photo to a folder called rejected, next to where it is now, and takes it off the list.") : qsTr("Click a photo in the list first."); enabled: page.hasFile; onClicked: page.act("reject") },
        AppButton { text: qsTr("Delete"); tip: enabled ? qsTr("Moves this photo to the Trash and takes it off the list. You can still get it back from the Trash.") : qsTr("Click a photo in the list first."); enabled: page.hasFile; onClicked: page.act("delete") }
    ]

    area: FileDetailsView {
        id: view
        anchors.fill: parent
        onFileOpenRequested: function(path, name) {
            if (appSettings.launchViewerOnSelect) page.shell.viewerManager.openFile(path)
        }
    }

    AppDialog {
        id: dialog
        property string kind: "reject"
        title: kind === "reject" ? qsTr("Reject this photo?") : qsTr("Delete this photo?")
        onAccepted: {
            var path = view.selectedFilePath
            if (path === "") return
            var done = kind === "reject" ? organizer.rejectFile(path) !== "" : organizer.deleteFile(path)
            if (!done) {
                if (!organizer.onTelescope(path)) page.shell.say(qsTr("That file could not be moved."))
                return
            }
            view.removeRow(path)
            scanner.forgetPhotos([path])
            page.shell.viewerManager.leaveOut([path])
            view.selectedFilePath = ""
            view.selectedFileName = ""
        }
        contentItem: Column {
            spacing: Theme.spaceM
            AppText {
                width: parent.width
                text: (dialog.kind === "reject"
                      ? qsTr("%1 moves to a folder called rejected, next to where it is now.")
                      : qsTr("%1 goes to the Trash, where you can still get it back.")).arg(view.selectedFileName)
            }
            AppText { width: parent.width; soft: true; font.pixelSize: Theme.textS; text: view.selectedFilePath; wrapMode: Text.WrapAnywhere }
            Row {
                anchors.right: parent.right
                spacing: Theme.spaceS
                AppButton { text: qsTr("Cancel"); tip: qsTr("Closes this question. The photo stays where it is."); onClicked: dialog.reject() }
                AppButton { text: dialog.kind === "reject" ? qsTr("Reject") : qsTr("Move to the Trash"); tip: dialog.kind === "reject" ? qsTr("Moves the photo to the rejected folder. You can move it back yourself.") : qsTr("Moves the photo to the Trash. You can still get it back from there."); primary: true; onClicked: dialog.accept() }
            }
        }
    }
}
