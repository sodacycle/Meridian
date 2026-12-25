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
        AppButton { text: qsTr("Open", "verb, on a button"); enabled: page.hasFile; onClicked: page.shell.viewerManager.openFile(view.selectedFilePath) },
        AppButton { text: qsTr("Open in Siril"); enabled: page.hasFile && !sirilService.opening; onClicked: sirilService.openFiles([view.selectedFilePath], "") },
        AppButton { text: qsTr("Reject"); enabled: page.hasFile; onClicked: page.act("reject") },
        AppButton { text: qsTr("Delete"); enabled: page.hasFile; onClicked: page.act("delete") }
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
                AppButton { text: qsTr("Cancel"); onClicked: dialog.reject() }
                AppButton { text: dialog.kind === "reject" ? qsTr("Reject") : qsTr("Move to the Trash"); primary: true; onClicked: dialog.accept() }
            }
        }
    }
}
