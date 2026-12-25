import QtQuick
import QtQuick.Controls
import QtCore
import Meridian

Rectangle {
    id: viewer
    color: Theme.background

    property bool standalone: false
    readonly property bool advanced: appSettings.advanced

    signal sectionRequested(int section)
    signal closeRequested()

    property string filePath: ""
    property int    fileIndex: -1
    property int    fileCount: 0
    property bool   isRejected: false
    property int    rejectedCount: 0

    property var viewedPaths: []
    property var rejectedSet: ({})

    property real stretchA:    0.1
    property real stretchP:    99.0
    property int  denoiseRadius: 0
    property real brightness:  0.0
    property real contrast:    1.0
    property real gamma:       1.0
    property real saturation:  1.0

    property bool finish:   false
    property real glow:     1.0
    property real green:    1.0
    property real skyLevel: 0.12
    property bool trim:     false
    property real trimMore: 0.0

    readonly property string look:
        "a=" + stretchA.toFixed(3) + "&p=" + stretchP.toFixed(2) + "&d=" + denoiseRadius
        + "&b=" + brightness.toFixed(3) + "&c=" + contrast.toFixed(3) + "&g=" + gamma.toFixed(3) + "&s=" + saturation.toFixed(3)
        + (finish ? "&f=1&fg=" + glow.toFixed(2) + "&fn=" + green.toFixed(2) + "&fs=" + skyLevel.toFixed(3) : "")
        + (trim ? "&t=1&tm=" + trimMore.toFixed(3) : "")

    onVisibleChanged: if (!visible) pictureService.forget()

    property real stretchMin: appSettings.stretchMin
    property real stretchMax: appSettings.stretchMax
    property real clipMin:    appSettings.clipMin
    property real clipMax:    appSettings.clipMax
    property int  denoiseMax: appSettings.denoiseMax

    onStretchMinChanged: if (stretchA < stretchMin) stretchA = stretchMin
    onStretchMaxChanged: if (stretchA > stretchMax) stretchA = stretchMax
    onClipMinChanged:    if (stretchP < clipMin) stretchP = clipMin
    onClipMaxChanged:    if (stretchP > clipMax) stretchP = clipMax
    onDenoiseMaxChanged: if (denoiseRadius > denoiseMax) denoiseRadius = denoiseMax

    property int activeSection: 0
    property var fitsFilePaths: []
    readonly property bool onScreen: visible
    property int revision: 0
    onOnScreenChanged: if (onScreen) relist()
    onFilePathChanged: relist()
    function relist() {
        var known = metadataModel.hasPhoto(filePath)
        if (known && revision === metadataModel.revision && compatiblePaths.indexOf(filePath) >= 0) return
        revision = metadataModel.revision
        compatiblePaths = filePath === "" ? [] : known ? metadataModel.pathsLike(filePath) : sameFolderPaths(filePath)
        compatibleCoords = known ? metadataModel.placesLike(filePath) : ({})
    }
    property var compatiblePaths: []
    property var compatibleCoords: ({})
    property string currentTarget: revision < 0 ? "" : metadataModel.targetOf(filePath)

    // The Files tab mirrors the File-Level Details list (the metadata model's
    // current view), but it is not disturbed while a cull or stack is running —
    // the refresh is deferred and applied once the operation finishes.
    property bool fileListPending: false

    function busyOp() {
        return stackingService.stacking
            || cullingService.analyzing || cullingService.batchAnalyzing || cullingService.recommending
    }

    function refreshFileList() {
        if (busyOp()) { fileListPending = true; return }
        fileListPending = false
        fitsFilePaths = metadataModel.viewPaths()
    }

    Connections {
        target: metadataModel
        function onViewChanged() { viewer.refreshFileList() }
        function onPhotosChanged() { if (viewer.onScreen) viewer.relist() }
    }
    Connections {
        target: stackingService
        function onStackingChanged() { if (!viewer.busyOp() && viewer.fileListPending) viewer.refreshFileList() }
    }
    Connections {
        target: cullingService
        function onBatchAnalyzingChanged() { if (!viewer.busyOp() && viewer.fileListPending) viewer.refreshFileList() }
        function onAnalyzingChanged()      { if (!viewer.busyOp() && viewer.fileListPending) viewer.refreshFileList() }
        function onRecommendingChanged()   { if (!viewer.busyOp() && viewer.fileListPending) viewer.refreshFileList() }
    }

    function sameFolderPaths(path) {
        if (path === "") return []
        var dir = path.substring(0, path.lastIndexOf("/") + 1)
        var out = scanner.listFitsInDir(dir)
        return (out && out.length > 0) ? out : [path]
    }

    signal fileDeleted(string path)
    signal requestToggleReject()
    signal finalizeAccepted()
    signal requestPrevious()
    signal requestNext()
    signal requestOpenPath(string path)
    signal requestOpenInList(string path, var paths)
    signal rejectionsApplied(var paths)
    signal unrejectionsApplied(var paths)

    function loadFile(path) {
        if (path !== viewer.filePath) {
            viewer.finish = false
            viewer.trim = false
            pictureService.clear()
            pictureService.forget()
        }
        filePath  = path
        zoomLevel = 1.0
    }

    function openFile(path) {
        loadFile(path)
        sectionRequested(0)
    }

    function showSection(section) {
        refreshFileList()
        sectionRequested(section)
    }

    property real zoomLevel: 1.0

    readonly property bool isJpg: {
        var p = filePath.toLowerCase()
        return p.endsWith(".jpg") || p.endsWith(".jpeg")
    }

    Shortcut { sequence: "Left";  onActivated: { if (viewer.visible && viewer.activeSection === 0 && viewer.fileIndex > 0) viewer.requestPrevious() } }
    Shortcut { sequence: "Right"; onActivated: { if (viewer.visible && viewer.activeSection === 0 && viewer.fileIndex < viewer.fileCount - 1) viewer.requestNext() } }

    function fitImage() {
        if (imageItem.sourceSize.width <= 0 || imageItem.sourceSize.height <= 0) return
        var sw = (imageArea.width  - 4) / imageItem.sourceSize.width
        var sh = (imageArea.height - 4) / imageItem.sourceSize.height
        zoomLevel = Math.min(sw, sh)
    }

    Item {
        id: contentArea
        anchors.top: parent.top; anchors.bottom: parent.bottom
        anchors.left: parent.left; anchors.right: parent.right

        Item {
            id: viewerSection
            anchors.fill: parent
            visible: viewer.activeSection === 0

            Rectangle {
                id: toolbar
                anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
                height: 44
                color: Theme.surfaceHigh

                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left; anchors.leftMargin: 10
                    spacing: 6

                    Button {
                        text: "−"; implicitWidth: 32; implicitHeight: 28
                        enabled: viewer.zoomLevel > 0.05
                        ToolTip.visible: hovered; ToolTip.delay: 500; ToolTip.text: qsTr("Zoom out")
                        onClicked: viewer.zoomLevel = Math.max(0.05, viewer.zoomLevel - 0.25)
                    }
                    Text {
                        text: Math.round(viewer.zoomLevel * 100) + "%"
                        color: Theme.text; font.pixelSize: 13; width: 48
                        horizontalAlignment: Text.AlignHCenter
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Button {
                        text: "+"; implicitWidth: 32; implicitHeight: 28
                        enabled: viewer.zoomLevel < 16.0
                        ToolTip.visible: hovered; ToolTip.delay: 500; ToolTip.text: qsTr("Zoom in")
                        onClicked: viewer.zoomLevel = Math.min(16.0, viewer.zoomLevel + 0.25)
                    }
                    Button {
                        text: qsTr("Fit", "zoom to fit the window"); implicitWidth: 44; implicitHeight: 28
                        ToolTip.visible: hovered; ToolTip.delay: 500; ToolTip.text: qsTr("Fit image to window")
                        onClicked: viewer.fitImage()
                    }
                    Button {
                        text: "1:1"; implicitWidth: 44; implicitHeight: 28
                        ToolTip.visible: hovered; ToolTip.delay: 500; ToolTip.text: qsTr("Show at 100% (actual pixels)")
                        onClicked: viewer.zoomLevel = 1.0
                    }
                }

                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: parent.right; anchors.rightMargin: 10
                    spacing: 6

                    Button {
                        text: qsTr("‹ Prev"); implicitWidth: 64; implicitHeight: 28
                        enabled: viewer.fileIndex > 0
                        ToolTip.visible: hovered; ToolTip.delay: 500; ToolTip.text: qsTr("Previous image  (←)")
                        onClicked: viewer.requestPrevious()
                    }
                    Text {
                        text: viewer.fileCount > 0 ? (viewer.fileIndex + 1) + " / " + viewer.fileCount : ""
                        color: Theme.textSoft; font.pixelSize: 13; width: 52
                        horizontalAlignment: Text.AlignHCenter
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Button {
                        text: qsTr("Next ›"); implicitWidth: 64; implicitHeight: 28
                        enabled: viewer.fileIndex >= 0 && viewer.fileIndex < viewer.fileCount - 1
                        ToolTip.visible: hovered; ToolTip.delay: 500; ToolTip.text: qsTr("Next image  (→)")
                        onClicked: viewer.requestNext()
                    }
                    Button {
                        visible: viewer.standalone
                        text: qsTr("Close"); implicitWidth: 58; implicitHeight: 28
                        ToolTip.visible: hovered; ToolTip.delay: 500; ToolTip.text: qsTr("Close this photo")
                        onClicked: viewer.closeRequested()
                    }
                }
            }

            Rectangle {
                id: sidePanel
                anchors.top: toolbar.bottom; anchors.bottom: footer.top
                anchors.left: parent.left
                width: 210
                color: Theme.surface

                ScrollView {
                    id: controlsScroll
                    anchors.top: parent.top; anchors.topMargin: 14
                    anchors.left: parent.left; anchors.leftMargin: 10
                    anchors.right: parent.right; anchors.rightMargin: 10
                    anchors.bottom: actionCol.top; anchors.bottomMargin: 10
                    clip: true
                    visible: !viewer.isJpg
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                    Column {
                    id: controlsCol
                    width: controlsScroll.availableWidth
                    spacing: 4

                    Button {
                        objectName: "finishPicture"
                        width: parent.width; implicitHeight: 32
                        enabled: viewer.filePath !== ""
                        text: viewer.finish ? qsTr("Undo the finish") : qsTr("Finish the picture")
                        highlighted: !viewer.finish
                        ToolTip.visible: hovered; ToolTip.delay: 400
                        ToolTip.text: qsTr("Removes leftover sky glow and green tint,\nthen brightens the picture so faint detail shows.")
                        onClicked: viewer.finish = !viewer.finish
                    }
                    CheckBox {
                        objectName: "trimEdges"
                        width: parent.width
                        enabled: viewer.filePath !== ""
                        text: qsTr("Trim the edges")
                        checked: viewer.trim
                        ToolTip.visible: hovered; ToolTip.delay: 400
                        ToolTip.text: qsTr("Cuts off the black, ragged border.")
                        onToggled: viewer.trim = checked
                    }
                    Repeater {
                        model: [
                            { key: "glow",     on: viewer.finish, label: qsTr("Remove sky glow"),   from: 0,    to: 1 },
                            { key: "green",    on: viewer.finish, label: qsTr("Remove green tint"), from: 0,    to: 1 },
                            { key: "skyLevel", on: viewer.finish, label: qsTr("Sky brightness"),    from: 0.04, to: 0.3 },
                            { key: "trimMore", on: viewer.trim,   label: qsTr("Trim more"),         from: 0,    to: 0.25 }
                        ]
                        Column {
                            required property var modelData
                            visible: viewer.advanced && modelData.on
                            width: controlsCol.width
                            Item {
                                width: parent.width; height: 16
                                Text { anchors.left: parent.left; text: modelData.label; color: Theme.textSoft; font.pixelSize: 12 }
                                Text { anchors.right: parent.right; text: Math.round(viewer[modelData.key] * 100) + "%"; color: Theme.text; font.pixelSize: 12; font.family: Theme.fixedFont }
                            }
                            Slider {
                                objectName: modelData.key
                                width: parent.width
                                from: modelData.from; to: modelData.to; stepSize: 0.01
                                value: viewer[modelData.key]
                                live: false
                                onMoved: viewer[modelData.key] = value
                            }
                        }
                    }
                    Item { width: 1; height: 6 }

                    Item {
                        visible: viewer.advanced && !viewer.finish
                        width: parent.width; height: 16
                        Text {
                            anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Stretch (a)"); color: Theme.textSoft; font.pixelSize: 12
                            ToolTip.visible: saLbl.containsMouse; ToolTip.delay: 400
                            ToolTip.text: qsTr("AsinhStretch knee.\nSmaller → more aggressive (faint detail, more noise).\nLarger → gentler, more linear.")
                            MouseArea { id: saLbl; anchors.fill: parent; hoverEnabled: true }
                        }
                        Text {
                            anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            text: viewer.stretchA.toFixed(3)
                            color: Theme.text; font.pixelSize: 12; font.family: Theme.fixedFont
                        }
                    }
                    Slider {
                        visible: viewer.advanced && !viewer.finish
                        width: parent.width
                        from: viewer.stretchMin; to: viewer.stretchMax; stepSize: 0.01
                        value: viewer.stretchA
                        onMoved: viewer.stretchA = value
                    }

                    Item { width: 1; height: 6; visible: viewer.advanced && !viewer.finish }

                    Item {
                        visible: viewer.advanced && !viewer.finish
                        width: parent.width; height: 16
                        Text {
                            anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Clip (%)"); color: Theme.textSoft; font.pixelSize: 12
                            ToolTip.visible: clipLbl.containsMouse; ToolTip.delay: 400
                            ToolTip.text: qsTr("PercentileInterval clip level.\nLower → clips more bright outliers.\n99.0% = top/bottom 0.5% each.")
                            MouseArea { id: clipLbl; anchors.fill: parent; hoverEnabled: true }
                        }
                        Text {
                            anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            text: viewer.stretchP.toFixed(1) + "%"
                            color: Theme.text; font.pixelSize: 12; font.family: Theme.fixedFont
                        }
                    }
                    Slider {
                        visible: viewer.advanced && !viewer.finish
                        width: parent.width
                        from: viewer.clipMin; to: viewer.clipMax; stepSize: 0.1
                        value: viewer.stretchP
                        onMoved: viewer.stretchP = value
                    }

                    Item { width: 1; height: 6; visible: viewer.advanced && !viewer.finish }

                    Item {
                        visible: viewer.advanced
                        width: parent.width; height: 16
                        Text {
                            anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Denoise"); color: Theme.textSoft; font.pixelSize: 12
                            ToolTip.visible: dnLbl.containsMouse; ToolTip.delay: 400
                            ToolTip.text: qsTr("Box blur radius applied after stretching.\n0 = off.  Higher values smooth noise\nbut also soften fine star detail.")
                            MouseArea { id: dnLbl; anchors.fill: parent; hoverEnabled: true }
                        }
                        Text {
                            anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            text: viewer.denoiseRadius === 0 ? qsTr("Off", "noise reduction") : ("r" + viewer.denoiseRadius)
                            color: Theme.text; font.pixelSize: 12; font.family: Theme.fixedFont
                        }
                    }
                    Slider {
                        visible: viewer.advanced
                        width: parent.width
                        from: 0; to: viewer.denoiseMax; stepSize: 1
                        value: viewer.denoiseRadius
                        onMoved: viewer.denoiseRadius = Math.round(value)
                    }

                    Item { width: 1; height: 6; visible: viewer.advanced }

                    Item {
                        width: parent.width; height: 16
                        Text {
                            anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Brightness"); color: Theme.textSoft; font.pixelSize: 12
                            ToolTip.visible: brLbl.containsMouse; ToolTip.delay: 400
                            ToolTip.text: qsTr("Shifts all tones lighter or darker after stretching.\n0 = unchanged.")
                            MouseArea { id: brLbl; anchors.fill: parent; hoverEnabled: true }
                        }
                        Text {
                            anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            text: (viewer.brightness >= 0 ? "+" : "") + viewer.brightness.toFixed(2)
                            color: Theme.text; font.pixelSize: 12; font.family: Theme.fixedFont
                        }
                    }
                    Slider {
                        width: parent.width
                        from: -1.0; to: 1.0; stepSize: 0.01
                        value: viewer.brightness
                        onMoved: viewer.brightness = value
                    }

                    Item { width: 1; height: 6 }

                    Item {
                        width: parent.width; height: 16
                        Text {
                            anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Contrast"); color: Theme.textSoft; font.pixelSize: 12
                            ToolTip.visible: coLbl.containsMouse; ToolTip.delay: 400
                            ToolTip.text: qsTr("Expands or compresses tones around mid-grey.\n1.00 = unchanged.")
                            MouseArea { id: coLbl; anchors.fill: parent; hoverEnabled: true }
                        }
                        Text {
                            anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            text: viewer.contrast.toFixed(2) + "×"
                            color: Theme.text; font.pixelSize: 12; font.family: Theme.fixedFont
                        }
                    }
                    Slider {
                        width: parent.width
                        from: 0.2; to: 2.5; stepSize: 0.01
                        value: viewer.contrast
                        onMoved: viewer.contrast = value
                    }

                    Item { width: 1; height: 6 }

                    Item {
                        visible: viewer.advanced
                        width: parent.width; height: 16
                        Text {
                            anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Gamma"); color: Theme.textSoft; font.pixelSize: 12
                            ToolTip.visible: gaLbl.containsMouse; ToolTip.delay: 400
                            ToolTip.text: qsTr("Brightens or darkens the mid-tones only,\nleaving black and white fixed.  1.00 = unchanged.")
                            MouseArea { id: gaLbl; anchors.fill: parent; hoverEnabled: true }
                        }
                        Text {
                            anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            text: viewer.gamma.toFixed(2)
                            color: Theme.text; font.pixelSize: 12; font.family: Theme.fixedFont
                        }
                    }
                    Slider {
                        visible: viewer.advanced
                        width: parent.width
                        from: 0.2; to: 3.0; stepSize: 0.01
                        value: viewer.gamma
                        onMoved: viewer.gamma = value
                    }

                    Item { width: 1; height: 6; visible: viewer.advanced }

                    Item {
                        width: parent.width; height: 16
                        Text {
                            anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Saturation"); color: Theme.textSoft; font.pixelSize: 12
                            ToolTip.visible: saturLbl.containsMouse; ToolTip.delay: 400
                            ToolTip.text: qsTr("Colour intensity (colour images only).\n0 = greyscale, 1.00 = unchanged.")
                            MouseArea { id: saturLbl; anchors.fill: parent; hoverEnabled: true }
                        }
                        Text {
                            anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            text: viewer.saturation.toFixed(2) + "×"
                            color: Theme.text; font.pixelSize: 12; font.family: Theme.fixedFont
                        }
                    }
                    Slider {
                        width: parent.width
                        from: 0.0; to: 2.0; stepSize: 0.01
                        value: viewer.saturation
                        onMoved: viewer.saturation = value
                    }

                    Item { width: 1; height: 10 }

                    Button {
                        width: parent.width; implicitHeight: 28
                        text: qsTr("Reset")
                        ToolTip.visible: hovered; ToolTip.delay: 400
                        ToolTip.text: qsTr("Reset all adjustments to defaults.")
                        onClicked: {
                            viewer.stretchA = 0.1; viewer.stretchP = 99.0; viewer.denoiseRadius = 0
                            viewer.brightness = 0.0; viewer.contrast = 1.0
                            viewer.gamma = 1.0; viewer.saturation = 1.0
                            viewer.finish = false; viewer.trim = false
                            viewer.glow = 1.0; viewer.green = 1.0; viewer.skyLevel = 0.12; viewer.trimMore = 0.0
                        }
                    }

                    Item { width: 1; height: 6 }

                    Text {
                        width: parent.width
                        text: qsTr("For viewing only. The file is not changed.")
                        color: Theme.textSoft; font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        lineHeight: 1.3
                    }
                    }
                }

                Column {
                    id: actionCol
                    anchors.bottom: parent.bottom; anchors.bottomMargin: 12
                    anchors.left: parent.left; anchors.leftMargin: 10
                    anchors.right: parent.right; anchors.rightMargin: 10
                    spacing: 6

                    Rectangle { width: parent.width; height: 1; color: Theme.line }
                    Item { width: 1; height: 2 }

                    Text {
                        objectName: "saveNote"
                        width: parent.width
                        visible: text !== ""
                        text: pictureService.saving ? qsTr("Saving…")
                            : pictureService.lastError !== "" ? pictureService.lastError
                            : pictureService.savedPath !== "" ? qsTr("Saved to %1").arg(pictureService.savedPath) : ""
                        color: pictureService.stopped ? Theme.textSoft : pictureService.lastError !== "" ? Theme.problem : Theme.good
                        font.pixelSize: 12
                        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                        maximumLineCount: 5
                        elide: Text.ElideRight
                        MouseArea { anchors.fill: parent; enabled: pictureService.savedPath !== ""; cursorShape: Qt.PointingHandCursor; onClicked: pictureService.showSaved() }
                    }
                    Button {
                        objectName: "stopSaving"
                        width: parent.width; implicitHeight: 32
                        visible: pictureService.saving
                        text: qsTr("Stop")
                        onClicked: pictureService.cancel()
                    }
                    Button {
                        objectName: "savePicture"
                        width: parent.width; implicitHeight: 32
                        visible: !viewer.isJpg
                        enabled: viewer.filePath !== "" && !pictureService.saving
                        text: qsTr("Save as a picture…")
                        ToolTip.visible: hovered; ToolTip.delay: 400
                        ToolTip.text: qsTr("Save it as you see it now, as JPEG, PNG or TIFF.\nThe original photo is not changed.")
                        onClicked: pictureService.chooseAndSave(viewer.filePath, viewer.look)
                    }
                    Button {
                        objectName: "viewerSiril"
                        width: parent.width; implicitHeight: 32
                        visible: !viewer.isJpg
                        enabled: viewer.filePath !== "" && !sirilService.opening
                        text: qsTr("Open in Siril")
                        ToolTip.visible: hovered; ToolTip.delay: 400
                        ToolTip.text: qsTr("Starts Siril with this photo open.\nThe first time, Meridian may ask where Siril is.")
                        onClicked: sirilService.openFiles([viewer.filePath], viewer.currentTarget)
                    }

                    Button {
                        width: parent.width; implicitHeight: 32
                        visible: !viewer.isJpg
                        text: viewer.isRejected ? qsTr("Unreject") : qsTr("Reject")
                        highlighted: viewer.isRejected
                        ToolTip.visible: hovered; ToolTip.delay: 400
                        ToolTip.text: viewer.isRejected
                                     ? qsTr("Remove the rejected mark from this image.")
                                     : qsTr("Mark this image as rejected.\nUse Move rejected to move all marked images.")
                        onClicked: viewer.requestToggleReject()
                    }

                    Button {
                        width: parent.width; implicitHeight: 32
                        visible: !viewer.isJpg && (viewer.advanced || viewer.rejectedCount > 0)
                        text: viewer.rejectedCount > 0
                              ? qsTr("Move rejected (%1)").arg(viewer.rejectedCount)
                              : qsTr("Move rejected")
                        enabled: viewer.rejectedCount > 0 && !organizer.running
                        ToolTip.visible: hovered; ToolTip.delay: 400
                        ToolTip.text: qsTr("Move all %1 rejected image(s) to the rejected folder.\nDoes not affect stretch or denoise settings.").arg(viewer.rejectedCount)
                        onClicked: { footerError.text = ""; finalizeDialog.open() }
                    }

                    Button {
                        width: parent.width; implicitHeight: 32
                        text: qsTr("Check photos")
                        ToolTip.visible: hovered; ToolTip.delay: 400
                        ToolTip.text: qsTr("Find weak photos by comparing them with a good one.")
                        onClicked: viewer.sectionRequested(2)
                    }

                    Button {
                        width: parent.width; implicitHeight: 32
                        text: qsTr("Delete")
                        ToolTip.visible: hovered; ToolTip.delay: 400
                        ToolTip.text: qsTr("Move this file to the system Trash.\nA confirmation prompt will appear first.")
                        onClicked: { footerError.text = ""; deleteDialog.open() }
                    }
                }
            }

            Rectangle {
                id: imageArea
                anchors.top: toolbar.bottom; anchors.bottom: thumbnailStrip.top
                anchors.left: sidePanel.right; anchors.right: parent.right
                color: "#111111"
                clip: true

                Flickable {
                    id: flickable
                    anchors.fill: parent
                    clip: true
                    contentWidth:  Math.max(width,  imgWrap.width)
                    contentHeight: Math.max(height, imgWrap.height)

                    Item {
                        id: imgWrap
                        width:  Math.max(1, imageItem.width)
                        height: Math.max(1, imageItem.height)
                        x: Math.max(0, (flickable.width  - width)  / 2)
                        y: Math.max(0, (flickable.height - height) / 2)

                        Image {
                            id: imageItem
                            width:  Math.max(1, sourceSize.width  * viewer.zoomLevel)
                            height: Math.max(1, sourceSize.height * viewer.zoomLevel)
                            fillMode: Image.Stretch
                            smooth: viewer.zoomLevel < 1.5
                            asynchronous: true
                            cache: false
                            source: viewer.filePath !== ""
                                    ? "image://fitsprovider/" + encodeURIComponent(viewer.filePath)
                                      + "?" + viewer.look
                                    : ""

                            onStatusChanged: {
                                if (status === Image.Ready) viewer.fitImage()
                            }
                        }

                        Canvas {
                            id: rejectOverlay
                            anchors.fill: imageItem
                            visible: viewer.isRejected
                            onVisibleChanged: if (visible) requestPaint()
                            onWidthChanged:  requestPaint()
                            onHeightChanged: requestPaint()
                            onPaint: {
                                var ctx = getContext("2d")
                                ctx.clearRect(0, 0, width, height)
                                var lw = Math.max(6, Math.min(width, height) * 0.045)
                                var m  = lw
                                ctx.strokeStyle = "rgba(0,0,0,0.65)"; ctx.lineWidth = lw + 5; ctx.lineCap = "round"
                                ctx.beginPath(); ctx.moveTo(m, m);         ctx.lineTo(width - m, height - m); ctx.stroke()
                                ctx.beginPath(); ctx.moveTo(width - m, m); ctx.lineTo(m, height - m);         ctx.stroke()
                                ctx.strokeStyle = Theme.problem; ctx.lineWidth = lw
                                ctx.beginPath(); ctx.moveTo(m, m);         ctx.lineTo(width - m, height - m); ctx.stroke()
                                ctx.beginPath(); ctx.moveTo(width - m, m); ctx.lineTo(m, height - m);         ctx.stroke()
                            }
                        }

                        BusyIndicator {
                            anchors.centerIn: parent
                            width: 56; height: 56
                            running: imageItem.status === Image.Loading
                        }

                        Column {
                            anchors.centerIn: parent
                            spacing: 8
                            visible: imageItem.status === Image.Error

                            Text {
                                text: qsTr("Could not display image")
                                color: Theme.problem; font.pixelSize: 15; font.bold: true
                                anchors.horizontalCenter: parent.horizontalCenter
                            }
                            Text {
                                text: qsTr("The file may have no pixel data (NAXIS = 0),\nuse a compressed or unsupported FITS variant,\nor the data exceeds the 512 MB safety limit.")
                                color: Theme.textSoft; font.pixelSize: 13
                                horizontalAlignment: Text.AlignHCenter
                                anchors.horizontalCenter: parent.horizontalCenter
                            }
                        }
                    }
                }

                Column {
                    anchors.centerIn: parent
                    spacing: 8
                    visible: viewer.filePath === ""

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: qsTr("No image open")
                        color: Theme.textSoft; font.pixelSize: 15
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: qsTr("Open one from My Photos.")
                        color: Theme.textSoft; font.pixelSize: 13
                    }
                }
            }

            Rectangle {
                id: thumbnailStrip
                anchors.bottom: footer.top
                anchors.left: sidePanel.right; anchors.right: parent.right
                height: viewer.viewedPaths.length > 0 ? 90 : 0
                color: Theme.background
                clip: true

                onVisibleChanged: scrollToCurrent()
                Connections {
                    target: viewer
                    function onFilePathChanged() { Qt.callLater(thumbnailStrip.scrollToCurrent) }
                }

                function scrollToCurrent() {
                    var idx = viewer.viewedPaths.indexOf(viewer.filePath)
                    if (idx >= 0 && thumbList.count > idx)
                        thumbList.positionViewAtIndex(idx, ListView.Contain)
                }

                ListView {
                    id: thumbList
                    anchors.fill: parent
                    anchors.margins: 4
                    orientation: ListView.Horizontal
                    spacing: 4
                    clip: true
                    model: viewer.viewedPaths

                    ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AsNeeded }

                    delegate: Rectangle {
                        required property string modelData
                        required property int    index

                        width: 72
                        height: thumbList.height - 8
                        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                        radius: 3
                        clip: true
                        color:        modelData === viewer.filePath ? Theme.accentTint : Theme.surface
                        border.color: modelData === viewer.filePath ? Theme.accent : Theme.line
                        border.width: modelData === viewer.filePath ? 2 : 1

                        Image {
                            anchors.fill: parent
                            anchors.margins: border.width
                            source: "image://fitsprovider/" + encodeURIComponent(modelData)
                                    + "?a=0.1&p=99.0&d=0"
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            cache: true

                            BusyIndicator {
                                anchors.centerIn: parent
                                width: 20; height: 20
                                running: parent.status === Image.Loading
                            }
                        }

                        Rectangle {
                            visible: !!viewer.rejectedSet[modelData]
                            anchors.top: parent.top; anchors.right: parent.right
                            anchors.margins: 3
                            width: 10; height: 10; radius: 5
                            color: Theme.problem
                            border.color: Theme.text; border.width: 1
                            z: 1
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: viewer.requestOpenPath(modelData)
                            ToolTip.visible: containsMouse
                            ToolTip.delay: 600
                            ToolTip.text: modelData.split("/").pop()
                            hoverEnabled: true
                        }
                    }
                }
            }

            Rectangle {
                id: footer
                anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right
                height: 36
                color: Theme.surfaceHigh

                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left; anchors.leftMargin: 12
                    anchors.right: parent.right; anchors.rightMargin: 12
                    spacing: 2

                    Text {
                        width: parent.width
                        text: viewer.filePath
                        color: Theme.textSoft; font.pixelSize: 12
                        elide: Text.ElideMiddle
                        ToolTip.visible: footerPathMouse.containsMouse
                        ToolTip.delay: 500
                        ToolTip.text: viewer.filePath
                        MouseArea { id: footerPathMouse; anchors.fill: parent; hoverEnabled: true }
                    }
                    Text {
                        id: footerError
                        text: ""; visible: text !== ""
                        color: Theme.problem; font.pixelSize: 12
                        width: parent.width; elide: Text.ElideRight
                    }
                }
            }
        }

        CullingView {
            id: cullingSection
            anchors.fill: parent
            visible: viewer.activeSection === 2
            candidatePaths: viewer.compatiblePaths
            candidateCoords: viewer.compatibleCoords
            targetName:      viewer.currentTarget
            stretchA:      viewer.stretchA
            stretchP:      viewer.stretchP
            denoiseRadius: viewer.denoiseRadius
            brightness:    viewer.brightness
            contrast:      viewer.contrast
            gamma:         viewer.gamma
            saturation:    viewer.saturation
            onRejectionsApplied: function(paths) { viewer.rejectionsApplied(paths) }
            onUnrejectionsApplied: function(paths) { viewer.unrejectionsApplied(paths) }
        }

        StackingView {
            anchors.fill: parent
            visible: viewer.activeSection === 3
            candidatePaths: viewer.fitsFilePaths
            rejectedSet:    viewer.rejectedSet
            referencePath:  viewer.filePath
            targetName:     viewer.currentTarget
            onOpenResultRequested: function(path) { viewer.openFile(path) }
        }
    }

    AppDialog {
        id: finalizeDialog
        title: qsTr("Move Rejected Photos")

        contentItem: Column {
            spacing: 10

            Text {
                width: parent.width
                text: (viewer.rejectedCount === 1 ? qsTr("Move %1 rejected image to the rejected folder?")
                                                  : qsTr("Move %1 rejected images to the rejected folder?")).arg(viewer.rejectedCount)
                color: Theme.text; font.pixelSize: 13; wrapMode: Text.WordWrap
            }
            Text {
                width: parent.width
                text: qsTr("Each file goes into a folder called rejected, close to where it is now.")
                color: Theme.textSoft; font.pixelSize: 12; wrapMode: Text.WordWrap
            }
            Row {
                anchors.right: parent.right
                spacing: Theme.spaceS
                AppButton { text: qsTr("Cancel"); onClicked: finalizeDialog.reject() }
                AppButton { text: qsTr("Move rejected"); primary: true; onClicked: finalizeDialog.accept() }
            }
        }

        onAccepted: viewer.finalizeAccepted()
    }

    AppDialog {
        id: deleteDialog
        title: qsTr("Delete File")

        contentItem: Column {
            spacing: 10

            Text {
                width: parent.width
                text: qsTr("Move to Trash:\n%1").arg(viewer.filePath.split("/").pop())
                color: Theme.text; font.pixelSize: 13; wrapMode: Text.WordWrap
            }
            Text {
                width: parent.width
                text: viewer.filePath
                color: Theme.textSoft; font.pixelSize: 12; wrapMode: Text.WrapAnywhere
            }
            Text {
                text: qsTr("The file is sent to the system Trash and can be restored.")
                color: Theme.textSoft; font.pixelSize: 13
            }
            Row {
                anchors.right: parent.right
                spacing: Theme.spaceS
                AppButton { text: qsTr("Cancel"); onClicked: deleteDialog.reject() }
                AppButton { text: qsTr("Move to the Trash"); primary: true; onClicked: deleteDialog.accept() }
            }
        }

        onAccepted: {
            if (organizer.deleteFile(viewer.filePath)) {
                viewer.fileDeleted(viewer.filePath)
                viewer.closeRequested()
            } else {
                footerError.text = qsTr("Could not move file to Trash — check permissions.")
            }
        }
    }
}
