import QtQuick
import QtQuick.Controls
import Meridian

AppDialog {
    id: root
    objectName: "updateDialog"

    property bool othersWorking: false
    readonly property string stage: updateService.state

    function megabytes(bytes) { return Math.round(bytes / 1e6).toLocaleString(Qt.locale(), "f", 0) }
    function lookNow() {
        if (!updateService.busy && stage !== "ready") updateService.look()
        root.open()
    }

    title: stage === "available"   ? qsTr("Meridian %1 is available").arg(updateService.version)
         : stage === "downloading" ? qsTr("Getting Meridian %1…").arg(updateService.version)
         : stage === "testing"     ? qsTr("Checking the new version…")
         : stage === "waiting"     ? qsTr("The update waits until everything is finished")
         : stage === "ready"       ? qsTr("Meridian %1 is ready").arg(updateService.version)
         : stage === "replaced"    ? qsTr("The update is already in place")
         : stage === "failed"      ? qsTr("The update did not work")
         : stage === "none"        ? qsTr("Meridian is up to date")
         :                           qsTr("Looking for a new version…")
    closePolicy: Popup.CloseOnEscape
    onClosed: if (stage === "looking") updateService.stop()

    contentItem: Column {
        spacing: Theme.spaceM

        AppText {
            width: parent.width
            visible: text !== ""
            text: root.stage === "available"
                    ? (updateService.installs ? qsTr("You have %1. The new version is %2 MB. Your settings and photos stay as they are.")
                                                .arg(updateService.current).arg(root.megabytes(updateService.bytes))
                                              : qsTr("You have %1. This copy of Meridian cannot replace itself, so get the new version from the download page.").arg(updateService.current))
                : root.stage === "downloading"
                    ? qsTr("%1 of %2 MB. You can carry on working.").arg(root.megabytes(updateService.received)).arg(root.megabytes(updateService.bytes))
                : root.stage === "waiting" ? qsTr("Meridian is never updated while it is busy with your photos. The update starts by itself afterwards.")
                : root.stage === "testing" ? qsTr("Meridian makes sure it starts on this computer before replacing anything.")
                : root.stage === "ready"
                    ? (updateService.byInstaller
                         ? (root.othersWorking ? qsTr("Meridian is still working on something. The new version can be installed when it has finished.")
                                               : qsTr("Restart now, or carry on and do it later. Meridian closes, installs the new version and opens again."))
                         : root.othersWorking ? qsTr("Meridian is still working on something. The new version opens the next time you start Meridian.")
                                          : qsTr("Restart now, or carry on. The new version opens the next time you start Meridian."))
                : root.stage === "replaced" ? qsTr("The new version opens the next time you start Meridian.")
                : root.stage === "failed" ? updateService.error
                : root.stage === "none"   ? qsTr("You have %1, the newest version.").arg(updateService.current)
                : ""
        }
        ProgressBar {
            objectName: "updateProgress"
            property string tip: qsTr("How much of the new version has arrived.")
            Accessible.description: tip
            width: parent.width
            visible: root.stage === "downloading" || root.stage === "testing" || root.stage === "looking"
            indeterminate: root.stage !== "downloading"
            value: updateService.bytes > 0 ? updateService.received / updateService.bytes : 0
        }
        AppButton {
            leftPadding: 0
            visible: root.stage === "available" && updateService.installs
            quiet: true
            text: qsTr("See what is new")
            tip: qsTr("Opens the page about this version in your web browser.")
            onClicked: updateService.openPage()
        }

        Flow {
            width: parent.width
            layoutDirection: Qt.RightToLeft
            spacing: Theme.spaceS

            AppButton {
                objectName: "updateInstall"
                visible: root.stage === "available" && updateService.installs
                primary: true
                text: qsTr("Update now")
                tip: qsTr("Downloads the new version and puts it in place of this one. You can carry on working meanwhile.")
                onClicked: updateService.install()
            }
            AppButton {
                objectName: "updateRestart"
                visible: root.stage === "ready" && !root.othersWorking
                primary: true
                text: qsTr("Restart now")
                tip: qsTr("Closes Meridian and opens the new version, with your photos as they are now.")
                onClicked: updateService.restart()
            }
            AppButton {
                objectName: "updatePage"
                visible: root.stage === "failed" || (root.stage === "available" && !updateService.installs)
                primary: true
                text: qsTr("Open the download page")
                tip: qsTr("Opens the page in your web browser, where you can get the new version yourself.")
                onClicked: { updateService.openPage(); root.close() }
            }
            AppButton {
                objectName: "updateAgain"
                visible: root.stage === "failed"
                text: qsTr("Try again")
                tip: qsTr("Starts the update again from the beginning.")
                onClicked: updateService.installs ? updateService.install() : updateService.look()
            }
            AppButton {
                objectName: "updateLater"
                visible: root.stage !== "testing"
                text: root.stage === "available" ? qsTr("Later")
                    : root.stage === "downloading" || root.stage === "waiting" ? qsTr("Hide")
                    : root.stage === "ready" && !root.othersWorking ? qsTr("Next time")
                    : root.stage === "looking" ? qsTr("Stop") : qsTr("Close")
                    tip: root.stage === "available" ? qsTr("Closes this window. Meridian offers the update again another time.")
                   : root.stage === "downloading" || root.stage === "waiting" ? qsTr("Hides this window. The update carries on.")
                   : root.stage === "ready" && !root.othersWorking && updateService.byInstaller ? qsTr("Carry on working. Meridian offers the new version again the next time it starts.")
                   : root.stage === "ready" && !root.othersWorking ? qsTr("Carry on working. The new version opens the next time you start Meridian.")
                   : root.stage === "looking" ? qsTr("Stops looking for a new version.") : qsTr("Closes this window. Keyboard: Escape.")
                onClicked: root.close()
            }
            AppButton {
                objectName: "updateStop"
                visible: updateService.busy
                text: qsTr("Stop")
                tip: qsTr("Stops the update. The version you have keeps working.")
                onClicked: updateService.stop()
            }
            AppButton {
                objectName: "updateSkip"
                visible: root.stage === "available"
                quiet: true
                text: qsTr("Skip this version")
                tip: qsTr("Meridian does not offer this version again, only a newer one.")
                onClicked: { updateService.skip(); root.close() }
            }
        }
    }
}
