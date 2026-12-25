import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Meridian

AppPage {
    id: ready

    required property var shell

    property string from: seestarService.hasMyWorks ? "telescope" : "computer"
    property string computerFolder: appSettings.astroFolder
    property string destination: appSettings.astroFolder
    property string jpegs: "separate"
    property bool   sortFiles: true
    property bool   sortingAsCopied: false

    readonly property bool   fromTelescope: from === "telescope"
    readonly property string source: fromTelescope && seestarService.hasMyWorks ? seestarService.mountPath + "/MyWorks" : ""
    readonly property string photosFolder: fromTelescope ? destination : computerFolder
    readonly property var    found:  photoIntake.found
    readonly property var    result: photoIntake.result
    readonly property bool   uncounted: found.cancelled === true
    readonly property bool   finished: result.photosFolder !== undefined
    readonly property string problem: result.problem ? result.problem : found.problem ? found.problem : ""
    readonly property bool   canStart: photosFolder !== "" && (!fromTelescope || source !== "") && !photoIntake.looking && !photoIntake.settling && !scanner.running && !organizer.running
                                       && (found.photos !== undefined || uncounted) && !found.problem

    function listed(first, second) { return qsTr("%1, %2", "two things in a list").arg(first).arg(second) }
    function followed(first, second) { return qsTr("%1. %2", "a count, then a full sentence").arg(first).arg(second) }
    function countOf(n, one, many) { return (n === 1 ? one : many).arg(n.toLocaleString(Qt.locale(), "f", 0)) }
    function sizeOf(bytes) {
        return bytes >= 1e9 ? (bytes / 1e9).toFixed(1) + " GB" : Math.max(1, Math.round(bytes / 1e6)) + " MB"
    }

    function refresh() {
        if (photoIntake.working || !visible) return
        if (photosFolder === "" || (fromTelescope && source === "")) photoIntake.forget()
        else photoIntake.look(source, photosFolder)
    }
    function chooseFolder() {
        var folder = scanner.selectDirectory()
        if (folder === "") return
        if (fromTelescope) destination = photoIntake.photosFolderIn(folder)
        else computerFolder = folder
    }
    function begin() {
        if (fromTelescope) appSettings.astroFolder = photosFolder
        photoIntake.start(source, photosFolder, jpegs, sortFiles, appSettings.sortWhileCopying, true)
        sortingAsCopied = fromTelescope && sortFiles && appSettings.sortWhileCopying
    }
    function start() {
        if (jpegs === "trash") trashDialog.open()
        else begin()
    }

    onSourceChanged: refresh()
    onPhotosFolderChanged: refresh()
    onVisibleChanged: if (visible && !finished) refresh()
    Component.onCompleted: refresh()

    Connections {
        target: seestarService
        function onConnectedChanged() {
            if (!photoIntake.working && seestarService.hasMyWorks && !ready.finished) ready.from = "telescope"
        }
    }

    title: qsTr("Copy and sort")
    subtitle: qsTr("Bring your photos in and get them ready for stacking")
    scrolls: true
    maximumWidth: 900

    StatusBanner {
        width: parent.width
        tone: ready.problem !== "" ? "problem" : photoIntake.working ? "plain"
            : ready.finished ? (ready.result.cancelled ? "caution" : "good")
            : seestarService.hasMyWorks ? "good" : "plain"
        glyph: ready.problem !== "" ? "warn" : photoIntake.working ? "ready"
             : ready.finished ? (ready.result.cancelled ? "warn" : "check") : "telescope"
        title: ready.problem !== "" ? qsTr("That did not work")
             : photoIntake.working ? (photoIntake.phase === "copy" ? (ready.sortingAsCopied ? qsTr("Copying and sorting your photos") : qsTr("Copying your photos"))
                                      : photoIntake.phase === "look" ? qsTr("Looking through the files…")
                                      : photoIntake.phase === "jpeg" ? qsTr("Putting the JPEGs away") : qsTr("Sorting your photos"))
             : ready.finished ? (ready.result.cancelled ? qsTr("Stopped") : qsTr("Ready for stacking"))
             : seestarService.hasMyWorks ? qsTr("Your Seestar is connected")
             : ready.fromTelescope ? qsTr("Connect your Seestar") : qsTr("Let's get your photos ready")
        body: ready.problem !== "" ? ready.problem
            : photoIntake.working ? qsTr("Your telescope's own files are not changed.")
            : ready.finished ? (ready.result.cancelled ? qsTr("Everything done so far is safe. Start again to carry on.")
                                : qsTr("Your photos are sorted by object, in the folders Siril looks for."))
            : seestarService.hasMyWorks ? qsTr("%1 GB free on the telescope").arg((seestarService.freeBytes / 1e9).toFixed(1))
            : ready.fromTelescope ? qsTr("Plug it into this computer with its USB cable and switch it on. Meridian will notice it.")
            : qsTr("Three quick choices, then one button.")
    }

    ToolRow {
        width: parent.width
        visible: photoIntake.working
        glyph: "ready"
        title: photoIntake.total > 0 ? qsTr("%1 of %2", "files done so far, and all files").arg(photoIntake.done).arg(photoIntake.total) : qsTr("Looking through the files…")
        body: photoIntake.current
        AppButton { text: qsTr("Stop"); onClicked: photoIntake.cancel() }
        below: ProgressBar {
            Layout.fillWidth: true
            from: 0
            to: Math.max(1, photoIntake.total)
            value: photoIntake.done
            indeterminate: photoIntake.total === 0
        }
    }

    ToolRow {
        width: parent.width
        visible: ready.finished && !photoIntake.working && ready.problem === ""
        glyph: "photos"
        title: {
            var r = ready.result, parts = []
            if (r.copied > 0) parts.push(ready.countOf(r.copied, qsTr("%1 file copied"), qsTr("%1 files copied")))
            if (r.sorted + r.stacks > 0) parts.push(ready.countOf(r.sorted + r.stacks, qsTr("%1 photo sorted"), qsTr("%1 photos sorted")))
            if (r.jpegsMoved > 0) parts.push(ready.countOf(r.jpegsMoved, qsTr("%1 JPEG moved"), qsTr("%1 JPEGs moved")))
            if (r.jpegsTrashed > 0) parts.push(ready.countOf(r.jpegsTrashed, qsTr("%1 JPEG in the Trash"), qsTr("%1 JPEGs in the Trash")))
            if (r.duplicates > 0) parts.push(ready.countOf(r.duplicates, qsTr("%1 exact copy set aside"), qsTr("%1 exact copies set aside")))
            return parts.length > 0 ? parts.reduce(ready.listed)
                 : r.cancelled ? qsTr("Nothing was moved yet")
                 : r.waiting > 0 ? qsTr("Nothing to copy yet") : qsTr("Everything was already in place")
        }
        body: {
            var r = ready.result, lines = [qsTr("Photos: %1").arg(r.photosFolder)]
            if (ready.jpegs === "separate") lines.push(qsTr("JPEGs: %1").arg(r.jpegFolder))
            if (r.unsure > 0) lines.push(ready.countOf(r.unsure, qsTr("%1 file was left alone because Meridian could not tell what kind of photo it is."),
                                                                 qsTr("%1 files were left alone because Meridian could not tell what kind of photo it is.")))
            if (r.waiting > 0) lines.push(ready.countOf(r.waiting, qsTr("%1 photo is still being saved by the telescope. Start again in a minute to copy it."),
                                                                   qsTr("%1 photos are still being saved by the telescope. Start again in a minute to copy them.")))
            if (r.failed > 0) lines.push(ready.countOf(r.failed, qsTr("%1 file could not be moved."), qsTr("%1 files could not be moved.")))
            return lines.join("\n")
        }
        AppButton { text: qsTr("Open folder"); onClicked: Qt.openUrlExternally(ready.shell.folderUrl(ready.result.photosFolder)) }
        AppButton { text: qsTr("See my photos"); primary: true; onClicked: ready.shell.go("photos") }
    }

    ToolRow {
        width: parent.width
        visible: ready.finished && !photoIntake.working && ready.problem === "" && !ready.result.cancelled
        glyph: "create"
        title: qsTr("Next: turn them into one picture")
        body: qsTr("Meridian can do it for you. Or in Siril: press the house button, choose an object's folder (the one that has \"lights\" inside it), then pick the Seestar script from the Scripts menu.")
        AppButton { text: qsTr("Do it in Meridian"); onClicked: ready.shell.go("create") }
    }

    AppButton {
        visible: ready.finished && !photoIntake.working
        text: qsTr("Sort more photos")
        quiet: true
        onClicked: { photoIntake.forget(); ready.refresh() }
    }

    Column {
        width: parent.width
        visible: !photoIntake.working && !ready.finished
        spacing: Theme.spaceM

        ToolRow {
            width: parent.width
            glyph: "telescope"
            title: qsTr("1. Where are your photos?")
            below: GridLayout {
                columns: ready.innerWidth >= 700 ? 2 : 1
                columnSpacing: Theme.spaceS
                rowSpacing: Theme.spaceS
                Choice {
                    objectName: "fromTelescope"
                    text: qsTr("On my Seestar")
                    note: seestarService.hasMyWorks ? qsTr("Copy them to this computer first") : qsTr("Not connected yet")
                    checked: ready.fromTelescope
                    onClicked: { ready.from = "telescope"; checked = Qt.binding(function() { return ready.fromTelescope }) }
                }
                Choice {
                    objectName: "fromComputer"
                    text: qsTr("Already on this computer")
                    note: qsTr("Sort them where they are")
                    checked: !ready.fromTelescope
                    onClicked: { ready.from = "computer"; checked = Qt.binding(function() { return !ready.fromTelescope }) }
                }
            }
        }

        ToolRow {
            width: parent.width
            glyph: "folder"
            title: ready.fromTelescope ? qsTr("2. Where should they go?") : qsTr("2. Which folder are they in?")
            body: ready.photosFolder !== "" ? ready.photosFolder
                : ready.fromTelescope ? qsTr("Meridian makes a folder called MyWorks there, with one folder for each object.")
                                      : qsTr("Choose the folder that has your objects in it.")
            AppButton {
                objectName: "chooseFolder"
                text: ready.photosFolder !== "" ? qsTr("Change…") : qsTr("Choose a folder…")
                primary: ready.photosFolder === ""
                onClicked: ready.chooseFolder()
            }
        }

        ToolRow {
            width: parent.width
            glyph: "photos"
            title: qsTr("3. What about the JPEGs?")
            body: qsTr("The small preview pictures a Seestar saves next to each photo. Stacking does not need them.")
            below: GridLayout {
                columns: ready.innerWidth >= 700 ? 2 : 1
                columnSpacing: Theme.spaceS
                rowSpacing: Theme.spaceS
                Choice {
                    objectName: "jpegsSeparate"
                    text: qsTr("Keep them in their own folder")
                    note: ready.photosFolder !== "" ? photoIntake.jpegFolderFor(ready.photosFolder)
                                                    : qsTr("MyWorks JPEGs, with the same object folders inside")
                    checked: ready.jpegs === "separate"
                    onClicked: { ready.jpegs = "separate"; checked = Qt.binding(function() { return ready.jpegs === "separate" }) }
                }
                Choice {
                    objectName: "jpegsTrash"
                    text: qsTr("I don't need them")
                    note: ready.fromTelescope ? qsTr("Not copied. Any already on this computer go to the Trash.") : qsTr("They go to the Trash.")
                    checked: ready.jpegs === "trash"
                    onClicked: { ready.jpegs = "trash"; checked = Qt.binding(function() { return ready.jpegs === "trash" }) }
                }
                Choice {
                    visible: appSettings.advanced
                    text: qsTr("Leave them next to the photos")
                    checked: ready.jpegs === "keep"
                    onClicked: { ready.jpegs = "keep"; checked = Qt.binding(function() { return ready.jpegs === "keep" }) }
                }
                CheckBox {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.columnSpan: parent.columns
                    visible: appSettings.advanced
                    text: qsTr("Sort into lights, darks, flats and biases folders for Siril")
                    checked: ready.sortFiles
                    onToggled: ready.sortFiles = checked
                }
            }
        }

        RowLayout {
            width: parent.width
            spacing: Theme.spaceM
            AppButton {
                objectName: "startIntake"
                primary: true
                implicitHeight: 48
                width: Math.max(180, implicitWidth)
                text: ready.fromTelescope ? qsTr("Copy and sort") : qsTr("Sort my photos")
                enabled: ready.canStart
                onClicked: ready.start()
            }
            AppText {
                Layout.fillWidth: true
                soft: true
                text: {
                    if (photoIntake.looking) return qsTr("Counting your photos…")
                    var f = ready.found
                    if (ready.uncounted) return qsTr("Counting stopped. You can start anyway.")
                    if (f.photos === undefined) return ""
                    if (f.photos === 0) return qsTr("No telescope photos were found there.")
                    var text = qsTr("%1 of %2", "photos of objects, as in: 12 photos of 3 objects")
                        .arg(ready.countOf(f.photos, qsTr("%1 photo"), qsTr("%1 photos")))
                        .arg(ready.countOf(f.objects, qsTr("%1 object", "as in: 12 photos of 3 objects"), qsTr("%1 objects", "as in: 12 photos of 3 objects")))
                    if (f.jpegs > 0) text = ready.listed(text, ready.countOf(f.jpegs, qsTr("%1 JPEG"), qsTr("%1 JPEGs")))
                    if (ready.fromTelescope)
                        text = ready.followed(text, f.newFiles > 0 ? ready.countOf(f.newFiles, qsTr("%1 is new (%2)."), qsTr("%1 are new (%2).")).arg(ready.sizeOf(f.newBytes))
                                                                   : qsTr("You already have them all."))
                    else if (f.otherJpegs > 0)
                        text = ready.followed(text, ready.countOf(f.otherJpegs, qsTr("%1 other picture stays where it is."), qsTr("%1 other pictures stay where they are.")))
                    return text
                }
            }
            AppButton {
                objectName: "stopCounting"
                visible: photoIntake.looking || ready.uncounted
                quiet: true
                text: photoIntake.looking ? qsTr("Stop") : qsTr("Count again")
                onClicked: photoIntake.looking ? photoIntake.cancel() : ready.refresh()
            }
        }
    }

    AppDialog {
        id: trashDialog
        title: qsTr("Do without the JPEGs?")
        contentItem: Column {
            spacing: Theme.spaceM
            AppText {
                width: parent.width
                text: (ready.fromTelescope ? qsTr("JPEGs on the telescope stay there and are not copied. JPEGs already next to your photos in %1 go to the Trash, where you can still get them back.")
                                           : qsTr("The JPEGs next to your photos in %1 go to the Trash, where you can still get them back.")).arg(ready.photosFolder)
            }
            Row {
                anchors.right: parent.right
                spacing: Theme.spaceS
                AppButton { text: qsTr("Cancel"); onClicked: trashDialog.close() }
                AppButton { text: qsTr("Yes, continue"); primary: true; onClicked: { trashDialog.close(); ready.begin() } }
            }
        }
    }
}
