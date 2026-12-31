import QtQuick
import QtQuick.Controls
import QtCore
import Meridian

Rectangle {
    id: viewer
    color: Theme.background

    property bool standalone: false
    property alias culling:  cullingSection
    property alias stacking: stackingSection
    readonly property bool advanced: appSettings.advanced

    signal sectionRequested(int section)
    signal closeRequested()
    signal glowGuideWanted()

    property string filePath: ""
    property int    fileIndex: -1
    property int    fileCount: 0
    property bool   isRejected: false
    property int    rejectedCount: 0

    property var viewedPaths: []
    property var rejectedSet: ({})

    property real stretchA:    0.1
    property real stretchP:    99.0
    property bool byHand:      false
    property real suitedA:     0.1
    readonly property bool autoStretch: appSettings.autoStretch && !byHand
    readonly property real shownA: autoStretch ? Math.max(stretchMin, Math.min(stretchMax, suitedA)) : stretchA
    readonly property real shownP: autoStretch ? Math.max(clipMin, Math.min(clipMax, 99.9)) : stretchP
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

    readonly property var  glowService: typeof skyGlow === "undefined" ? null : skyGlow
    readonly property bool glowHere: glowService !== null && filePath !== "" && glowService.path === filePath
    readonly property var  glowNow: glowHere ? { look: glowService.look, amount: glowService.settings.amount, available: glowService.available } : null
    property var    glowKept: null
    property bool   modeChosen: false
    readonly property string glowPiece: {
        var kept = glowKept
        if (kept === null || !kept.available) return ""
        return kept.look !== "" ? kept.look.replace(/^&/, "") : finish ? "gl=0" : ""
    }
    readonly property bool pointing:   glowPanel !== null && glowPanel.editing
    readonly property bool undoable:   glowPanel !== null && glowPanel.on && advanced && glowPanel.open && activeSection === 0
    readonly property bool sideBySide: glowPanel !== null && glowPanel.view === "both"
    readonly property var  glowPanel:  glowLoader.item

    readonly property string look:       address(glowPiece, trim)
    readonly property string shownLook:  address(glowPiece, trim && !pointing) + (glowPanel !== null && glowPanel.view === "glow" ? "&gv=1" : "")
    readonly property string lookBefore: address(finish ? "gl=0" : "", trim && !pointing)

    function address(piece, trimmed) {
        var amount = glowKept !== null && glowKept.amount !== undefined ? glowKept.amount : glow
        return (autoStretch ? "auto=1" : "a=" + stretchA.toFixed(3) + "&p=" + stretchP.toFixed(2)) + "&d=" + denoiseRadius
            + "&b=" + brightness.toFixed(3) + "&c=" + contrast.toFixed(3) + "&g=" + gamma.toFixed(3) + "&s=" + saturation.toFixed(3)
            + (finish ? "&f=1&fg=" + amount.toFixed(2) + "&fn=" + green.toFixed(2) + "&fs=" + skyLevel.toFixed(3) : piece !== "" ? "&fg=" + amount.toFixed(2) : "")
            + (piece !== "" ? "&" + piece : "")
            + (trimmed ? "&t=1&tm=" + trimMore.toFixed(3) : "")
    }
    function pictureAddress(look) { return filePath === "" ? "" : "image://fitsprovider/" + encodeURIComponent(filePath) + "?" + look }
    function claimGlow() {
        if (glowService === null || !visible || activeSection !== 0 || glowService.path === filePath) return
        glowService.path = filePath
        if (finish && !modeChosen) glowService.useAutomaticForFinish(true)
    }
    function leaveGlow() {
        if (glowHere && finish) glowService.useAutomaticForFinish(false)
        modeChosen = false
        glowKept = null
    }

    onGlowNowChanged: if (glowNow !== null) glowKept = glowNow
    onActiveSectionChanged: claimGlow()
    Window.onActiveChanged: if (Window.active) claimGlow()
    onFinishChanged: {
        modeChosen = false
        if (glowHere) glowService.useAutomaticForFinish(finish)
    }

    onVisibleChanged: if (!visible) pictureService.forget()

    function standardStretch() {
        byHand = false
        stretchA = Math.max(stretchMin, Math.min(stretchMax, 0.1))
        stretchP = Math.max(clipMin, Math.min(clipMax, 99.0))
    }
    function stretchByHand(a, p) {
        stretchA = a
        stretchP = p
        byHand = appSettings.autoStretch
    }
    function setAuto(on) {
        if (on) standardStretch()
        else byHand = false
        appSettings.autoStretch = on
    }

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
    onOnScreenChanged: if (onScreen) { relist(); claimGlow() }
    onFilePathChanged: { relist(); claimGlow() }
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
    readonly property string pictureObject: !advanced || filePath === "" || !onScreen ? "" : currentTarget !== "" ? currentTarget : libraryPictures.objectOf(filePath)
    readonly property bool   isObjectPicture: pictureObject !== "" && libraryPictures.choices[pictureObject] === filePath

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
            viewer.leaveGlow()
            viewer.finish = false
            viewer.trim = false
            if (viewer.byHand) viewer.standardStretch()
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

    Shortcut { sequence: "Ctrl+Z"; enabled: viewer.undoable; onActivated: if (viewer.glowService.canUndo) viewer.glowService.undo() }
    Shortcut { sequences: ["Ctrl+Shift+Z", "Ctrl+Y"]; enabled: viewer.undoable; onActivated: if (viewer.glowService.canRedo) viewer.glowService.redo() }
    Shortcut { sequence: "Left";  onActivated: { if (viewer.visible && viewer.activeSection === 0 && viewer.fileIndex > 0) viewer.requestPrevious() } }
    Shortcut { sequence: "Right"; onActivated: { if (viewer.visible && viewer.activeSection === 0 && viewer.fileIndex < viewer.fileCount - 1) viewer.requestNext() } }

    function fitImage() {
        if (imageItem.sourceSize.width <= 0 || imageItem.sourceSize.height <= 0) return
        var sw = (flickable.width  - 4) / imageItem.sourceSize.width
        var sh = (flickable.height - 4) / imageItem.sourceSize.height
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
                    objectName: "viewerZoom"
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left; anchors.leftMargin: 10
                    spacing: 6

                    Button {
                        text: "−"; implicitWidth: 32; implicitHeight: 28
                        Accessible.name: qsTr("Zoom out")
                        enabled: viewer.zoomLevel > 0.05
                        property string tip: enabled ? qsTr("Makes the photo smaller on the screen.") : qsTr("The photo cannot get any smaller.")
                        Accessible.description: tip
                        onClicked: viewer.zoomLevel = Math.max(0.05, viewer.zoomLevel - 0.25)
                    }
                    Text {
                        textFormat: Text.PlainText
                        text: Math.round(viewer.zoomLevel * 100) + "%"
                        property string tip: qsTr("How large the photo is shown. At 100% every dot of the photo is one dot of the screen.")
                        Accessible.description: tip
                        color: Theme.text; font.pixelSize: 13; width: 48
                        horizontalAlignment: Text.AlignHCenter
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Button {
                        text: "+"; implicitWidth: 32; implicitHeight: 28
                        Accessible.name: qsTr("Zoom in")
                        enabled: viewer.zoomLevel < 16.0
                        property string tip: enabled ? qsTr("Makes the photo larger on the screen.") : qsTr("The photo cannot get any larger.")
                        Accessible.description: tip
                        onClicked: viewer.zoomLevel = Math.min(16.0, viewer.zoomLevel + 0.25)
                    }
                    Button {
                        text: qsTr("Fit", "zoom to fit the window"); implicitWidth: Math.max(44, implicitContentWidth + leftPadding + rightPadding); implicitHeight: 28
                        property string tip: qsTr("Shows the whole photo, as large as it fits here.")
                        Accessible.description: tip
                        onClicked: viewer.fitImage()
                    }
                    Button {
                        text: "1:1"; implicitWidth: 44; implicitHeight: 28
                        property string tip: qsTr("Shows the photo at its real size: every dot of the photo is one dot of the screen.")
                        Accessible.description: tip
                        onClicked: viewer.zoomLevel = 1.0
                    }
                }

                Row {
                    objectName: "viewerStep"
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: parent.right; anchors.rightMargin: 10
                    spacing: 6

                    Button {
                        text: qsTr("‹ Prev"); implicitWidth: Math.max(64, implicitContentWidth + leftPadding + rightPadding); implicitHeight: 28
                        enabled: viewer.fileIndex > 0
                        property string tip: enabled ? qsTr("Shows the photo before this one. The left arrow key does the same.") : qsTr("There is no photo before this one.")
                        Accessible.description: tip
                        onClicked: viewer.requestPrevious()
                    }
                    Text {
                        textFormat: Text.PlainText
                        text: viewer.fileCount > 0 ? (viewer.fileIndex + 1) + " / " + viewer.fileCount : ""
                        property string tip: qsTr("Which photo this is, and how many there are in this list.")
                        Accessible.description: tip
                        color: Theme.textSoft; font.pixelSize: 13; width: 52
                        horizontalAlignment: Text.AlignHCenter
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Button {
                        text: qsTr("Next ›"); implicitWidth: Math.max(64, implicitContentWidth + leftPadding + rightPadding); implicitHeight: 28
                        enabled: viewer.fileIndex >= 0 && viewer.fileIndex < viewer.fileCount - 1
                        property string tip: enabled ? qsTr("Shows the photo after this one. The right arrow key does the same.") : qsTr("There is no photo after this one.")
                        Accessible.description: tip
                        onClicked: viewer.requestNext()
                    }
                    Button {
                        visible: viewer.standalone
                        text: qsTr("Close"); implicitWidth: Math.max(58, implicitContentWidth + leftPadding + rightPadding); implicitHeight: 28
                        property string tip: qsTr("Closes this photo. What you changed about its look is not kept.")
                        Accessible.description: tip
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

                readonly property bool scrolling: viewer.advanced && !viewer.isJpg && viewer.glowPanel !== null && viewer.glowPanel.open

                function follow(item) {
                    if (!scrolling || !item || item.focusReason !== Qt.TabFocusReason && item.focusReason !== Qt.BacktabFocusReason) return
                    var view = controlsScroll.contentItem, at = item
                    while (at && at !== view.contentItem) at = at.parent
                    if (!at) return
                    var top = item.mapToItem(view.contentItem, 0, 0).y - 8, most = Math.max(0, view.contentHeight - view.height)
                    if (top < view.contentY) view.contentY = Math.max(0, top)
                    else if (top + item.height + 16 > view.contentY + view.height) view.contentY = Math.min(most, top + item.height + 16 - view.height)
                }

                Connections {
                    target: sidePanel.Window.window
                    function onActiveFocusItemChanged() { sidePanel.follow(sidePanel.Window.window.activeFocusItem) }
                }

                ScrollView {
                    id: controlsScroll
                    objectName: "viewerControls"
                    anchors.top: parent.top; anchors.topMargin: 14
                    anchors.left: parent.left; anchors.leftMargin: 10
                    anchors.right: parent.right; anchors.rightMargin: 10
                    anchors.bottom: actionDock.top; anchors.bottomMargin: sidePanel.scrolling ? 0 : 10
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
                        property string tip: viewer.filePath === "" ? qsTr("Open a photo first.") : viewer.finish ? qsTr("Shows the photo as it was before.") : qsTr("Removes leftover sky glow and green tint, then brightens the picture so faint detail shows. The file is not changed.")
                        Accessible.description: tip
                        onClicked: viewer.finish = !viewer.finish
                    }
                    Loader {
                        id: glowLoader
                        width: parent.width
                        active: viewer.glowService !== null
                        visible: active
                        sourceComponent: GlowPanel {
                            width: glowLoader.width
                            glow: viewer.glowService
                            here: viewer.glowHere
                            advanced: viewer.advanced
                            photo: viewer.filePath
                            trimmed: viewer.trim
                            guided: !viewer.standalone
                            onGuideWanted: viewer.glowGuideWanted()
                            onModeChosen: function(mode) { viewer.modeChosen = true; viewer.glowService.mode = mode }
                            onViewChanged: Qt.callLater(viewer.fitImage)
                        }
                    }
                    CheckBox {
                        objectName: "trimEdges"
                        width: parent.width
                        enabled: viewer.filePath !== ""
                        text: qsTr("Trim the edges")
                        checked: viewer.trim
                        property string tip: viewer.filePath === "" ? qsTr("Open a photo first.") : qsTr("Cuts off the black, ragged border. The file is not changed.")
                        Accessible.description: tip
                        onToggled: viewer.trim = checked
                    }
                    CheckBox {
                        objectName: "autoStretch"
                        width: parent.width
                        enabled: viewer.filePath !== "" && !viewer.finish
                        text: qsTr("Auto", "brightness that suits each photo")
                        checked: viewer.autoStretch
                        property string tip: viewer.filePath === "" ? qsTr("Open a photo first.") : viewer.finish ? qsTr("Finish the picture already chooses the brightness. Undo it to use this.") : qsTr("Shows each photo with the brightness that suits it. Turned off, every photo is shown with the same settings.")
                        Accessible.description: tip
                        onToggled: {
                            viewer.setAuto(checked)
                            checked = Qt.binding(function() { return viewer.autoStretch })
                        }
                    }
                    Repeater {
                        model: [
                            { key: "glow",     on: viewer.finish && viewer.glowService === null, label: qsTr("Remove sky glow"),   from: 0,    to: 1,    tip: qsTr("How much of the uneven glow from lights and the Moon is taken away.") },
                            { key: "green",    on: viewer.finish, label: qsTr("Remove green tint"), from: 0,    to: 1,    tip: qsTr("How much of the green tint many cameras add is taken away.") },
                            { key: "skyLevel", on: viewer.finish, label: qsTr("Sky brightness"),    from: 0.04, to: 0.3,  tip: qsTr("How bright the empty sky looks. Higher shows more faint detail, but also more grain.") },
                            { key: "trimMore", on: viewer.trim,   label: qsTr("Trim more"),         from: 0,    to: 0.25, tip: qsTr("Cuts a wider strip off every side.") }
                        ]
                        Column {
                            required property var modelData
                            visible: viewer.advanced && modelData.on
                            property string tip: modelData.tip
                            Accessible.description: tip
                            width: controlsCol.width
                            Item {
                                width: parent.width; height: 16
                                Text { textFormat: Text.PlainText; anchors.left: parent.left; text: modelData.label; color: Theme.textSoft; font.pixelSize: 12 }
                                Text { textFormat: Text.PlainText; anchors.right: parent.right; text: Math.round(viewer[modelData.key] * 100) + "%"; color: Theme.text; font.pixelSize: 12; font.family: Theme.fixedFont }
                            }
                            Slider {
                                objectName: modelData.key
                                property string tip: modelData.tip
                                Accessible.name: modelData.label
                                Accessible.description: tip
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
                        property string tip: qsTr("How strongly faint light is brightened. Lower shows more faint detail and more grain, higher looks softer.")
                        Accessible.description: tip
                        visible: viewer.advanced && !viewer.finish
                        width: parent.width; height: 16
                        Text {
                            anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Stretch (a)"); color: Theme.textSoft; font.pixelSize: 12
                        }
                        Text {
                            textFormat: Text.PlainText
                            anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            text: viewer.shownA.toFixed(3)
                            color: Theme.text; font.pixelSize: 12; font.family: Theme.fixedFont
                        }
                    }
                    Slider {
                        visible: viewer.advanced && !viewer.finish
                        width: parent.width
                        from: viewer.stretchMin; to: viewer.stretchMax; stepSize: 0.01
                        objectName: "stretchSlider"
                        value: viewer.shownA
                        property string tip: qsTr("How strongly faint light is brightened. Lower shows more faint detail and more grain, higher looks softer.")
                        Accessible.name: qsTr("Stretch (a)")
                        Accessible.description: tip
                        onMoved: viewer.stretchByHand(value, viewer.shownP)
                    }

                    Item { width: 1; height: 6; visible: viewer.advanced && !viewer.finish }

                    Item {
                        property string tip: qsTr("How much of the photo keeps its detail. Lower turns more of the brightest parts plain white and the darkest plain black.")
                        Accessible.description: tip
                        visible: viewer.advanced && !viewer.finish
                        width: parent.width; height: 16
                        Text {
                            anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Clip (%)"); color: Theme.textSoft; font.pixelSize: 12
                        }
                        Text {
                            textFormat: Text.PlainText
                            anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            text: viewer.shownP.toFixed(1) + "%"
                            color: Theme.text; font.pixelSize: 12; font.family: Theme.fixedFont
                        }
                    }
                    Slider {
                        visible: viewer.advanced && !viewer.finish
                        width: parent.width
                        from: viewer.clipMin; to: viewer.clipMax; stepSize: 0.1
                        objectName: "clipSlider"
                        value: viewer.shownP
                        property string tip: qsTr("How much of the photo keeps its detail. Lower turns more of the brightest parts plain white and the darkest plain black.")
                        Accessible.name: qsTr("Clip (%)")
                        Accessible.description: tip
                        onMoved: viewer.stretchByHand(viewer.shownA, value)
                    }

                    Item { width: 1; height: 6; visible: viewer.advanced && !viewer.finish }

                    Item {
                        property string tip: qsTr("Smooths away grain. 0 is off. Higher also softens the stars.")
                        Accessible.description: tip
                        visible: viewer.advanced
                        width: parent.width; height: 16
                        Text {
                            anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Denoise"); color: Theme.textSoft; font.pixelSize: 12
                        }
                        Text {
                            textFormat: Text.PlainText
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
                        property string tip: qsTr("Smooths away grain. 0 is off. Higher also softens the stars.")
                        Accessible.name: qsTr("Denoise")
                        Accessible.description: tip
                        onMoved: viewer.denoiseRadius = Math.round(value)
                    }

                    Item { width: 1; height: 6; visible: viewer.advanced }

                    Item {
                        property string tip: qsTr("Makes everything lighter or darker. 0 leaves it as it is.")
                        Accessible.description: tip
                        width: parent.width; height: 16
                        Text {
                            anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Brightness"); color: Theme.textSoft; font.pixelSize: 12
                        }
                        Text {
                            textFormat: Text.PlainText
                            anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            text: (viewer.brightness >= 0 ? "+" : "") + viewer.brightness.toFixed(2)
                            color: Theme.text; font.pixelSize: 12; font.family: Theme.fixedFont
                        }
                    }
                    Slider {
                        objectName: "brightness"
                        width: parent.width
                        from: -1.0; to: 1.0; stepSize: 0.01
                        value: viewer.brightness
                        property string tip: qsTr("Makes everything lighter or darker. 0 leaves it as it is.")
                        Accessible.name: qsTr("Brightness")
                        Accessible.description: tip
                        onMoved: viewer.brightness = value
                    }

                    Item { width: 1; height: 6 }

                    Item {
                        property string tip: qsTr("More makes light parts lighter and dark parts darker. 1.00 leaves it as it is.")
                        Accessible.description: tip
                        width: parent.width; height: 16
                        Text {
                            anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Contrast"); color: Theme.textSoft; font.pixelSize: 12
                        }
                        Text {
                            textFormat: Text.PlainText
                            anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            text: viewer.contrast.toFixed(2) + "×"
                            color: Theme.text; font.pixelSize: 12; font.family: Theme.fixedFont
                        }
                    }
                    Slider {
                        width: parent.width
                        from: 0.2; to: 2.5; stepSize: 0.01
                        value: viewer.contrast
                        property string tip: qsTr("More makes light parts lighter and dark parts darker. 1.00 leaves it as it is.")
                        Accessible.name: qsTr("Contrast")
                        Accessible.description: tip
                        onMoved: viewer.contrast = value
                    }

                    Item { width: 1; height: 6 }

                    Item {
                        property string tip: qsTr("Makes only the middle tones lighter or darker. Black and white stay. 1.00 leaves it as it is.")
                        Accessible.description: tip
                        visible: viewer.advanced
                        width: parent.width; height: 16
                        Text {
                            anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Gamma"); color: Theme.textSoft; font.pixelSize: 12
                        }
                        Text {
                            textFormat: Text.PlainText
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
                        property string tip: qsTr("Makes only the middle tones lighter or darker. Black and white stay. 1.00 leaves it as it is.")
                        Accessible.name: qsTr("Gamma")
                        Accessible.description: tip
                        onMoved: viewer.gamma = value
                    }

                    Item { width: 1; height: 6; visible: viewer.advanced }

                    Item {
                        property string tip: qsTr("How strong the colours are. 0 is black and white, 1.00 leaves it as it is.")
                        Accessible.description: tip
                        width: parent.width; height: 16
                        Text {
                            anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Saturation"); color: Theme.textSoft; font.pixelSize: 12
                        }
                        Text {
                            textFormat: Text.PlainText
                            anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            text: viewer.saturation.toFixed(2) + "×"
                            color: Theme.text; font.pixelSize: 12; font.family: Theme.fixedFont
                        }
                    }
                    Slider {
                        width: parent.width
                        from: 0.0; to: 2.0; stepSize: 0.01
                        value: viewer.saturation
                        property string tip: qsTr("How strong the colours are. 0 is black and white, 1.00 leaves it as it is.")
                        Accessible.name: qsTr("Saturation")
                        Accessible.description: tip
                        onMoved: viewer.saturation = value
                    }

                    Item { width: 1; height: 10 }

                    Button {
                        width: parent.width; implicitHeight: 28
                        objectName: "resetLook"
                        text: qsTr("Reset")
                        property string tip: qsTr("Undoes everything you changed about the look of this picture. Auto stays on or off, as you left it.")
                        Accessible.description: tip
                        onClicked: {
                            viewer.standardStretch(); viewer.denoiseRadius = 0
                            viewer.brightness = 0.0; viewer.contrast = 1.0
                            viewer.gamma = 1.0; viewer.saturation = 1.0
                            viewer.finish = false; viewer.trim = false
                            if (viewer.glowHere) { viewer.glowService.mode = "off"; viewer.glowService.set("amount", 1.0) }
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
                    Item {
                        id: actionSlot
                        width: parent.width
                        height: actionCol.height + 6
                        visible: sidePanel.scrolling
                    }
                    }
                }

                Loader {
                    anchors { top: parent.top; topMargin: 14; left: parent.left; leftMargin: 10; right: parent.right; rightMargin: 10 }
                    active: viewer.isJpg && viewer.glowService !== null
                    visible: active
                    sourceComponent: GlowPanel {
                        glow: viewer.glowService
                        here: viewer.glowHere
                        photo: viewer.filePath
                    }
                }

                Item {
                    id: actionDock
                    anchors.bottom: parent.bottom; anchors.bottomMargin: 12
                    anchors.left: parent.left; anchors.leftMargin: 10
                    anchors.right: parent.right; anchors.rightMargin: 10
                    height: sidePanel.scrolling ? 0 : actionCol.height

                Column {
                    id: actionCol
                    objectName: "viewerActions"
                    parent: sidePanel.scrolling ? actionSlot : actionDock
                    width: parent.width
                    readonly property int high: sidePanel.height < 480 ? 26 : 32
                    spacing: high < 32 ? 4 : 6

                    Rectangle { width: parent.width; height: 1; color: Theme.line }
                    Item { width: 1; height: 2 }

                    Text {
                        textFormat: Text.PlainText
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
                        property string tip: pictureService.savedPath !== "" ? qsTr("Click to open the folder it is in.") : ""
                        Accessible.description: tip
                        MouseArea { anchors.fill: parent; enabled: pictureService.savedPath !== ""; cursorShape: Qt.PointingHandCursor; onClicked: pictureService.showSaved() }
                    }
                    Button {
                        objectName: "stopSaving"
                        property string tip: qsTr("Stops saving. No picture is made.")
                        Accessible.description: tip
                        width: parent.width; implicitHeight: actionCol.high
                        visible: pictureService.saving
                        text: qsTr("Stop")
                        onClicked: pictureService.cancel()
                    }
                    Button {
                        objectName: "savePicture"
                        width: parent.width; implicitHeight: actionCol.high
                        visible: !viewer.isJpg
                        enabled: viewer.filePath !== "" && !pictureService.saving
                        text: qsTr("Save as a picture…")
                        property string tip: viewer.filePath === "" ? qsTr("Open a photo first.") : pictureService.saving ? qsTr("Wait until the picture before this one is saved, or stop it.") : qsTr("Saves it as you see it now, as JPEG, PNG or TIFF. The original photo is not changed.")
                        Accessible.description: tip
                        onClicked: pictureService.chooseAndSave(viewer.filePath, viewer.look)
                    }
                    Button {
                        objectName: "objectPicture"
                        width: parent.width; implicitHeight: actionCol.high
                        visible: viewer.pictureObject !== ""
                        enabled: viewer.isObjectPicture || !viewer.isRejected
                        text: viewer.isObjectPicture ? qsTr("Use automatic picture") : qsTr("Use as object's picture")
                        property string tip: !enabled ? qsTr("This photo is rejected. Take the mark away to use it.")
                                                   : viewer.isObjectPicture ? qsTr("Lets Meridian pick the picture for %1 again.").arg(viewer.pictureObject)
                                                   : qsTr("Shows this picture for %1 in My Photos. The file is not changed.").arg(viewer.pictureObject)
                        Accessible.description: tip
                        onClicked: viewer.isObjectPicture ? libraryPictures.automatic(viewer.pictureObject)
                                                          : libraryPictures.choose(viewer.pictureObject, viewer.filePath)
                    }
                    Button {
                        objectName: "viewerSiril"
                        width: parent.width; implicitHeight: actionCol.high
                        visible: !viewer.isJpg
                        enabled: viewer.filePath !== "" && !sirilService.opening
                        text: qsTr("Open in Siril")
                        property string tip: viewer.filePath === "" ? qsTr("Open a photo first.") : sirilService.opening ? qsTr("Siril is already being started.") : qsTr("Starts Siril with this photo open. The first time, Meridian may ask where Siril is.")
                        Accessible.description: tip
                        onClicked: sirilService.openFiles([viewer.filePath], viewer.currentTarget)
                    }

                    Button {
                        objectName: "viewerReject"
                        width: parent.width; implicitHeight: actionCol.high
                        visible: !viewer.isJpg
                        text: viewer.isRejected ? qsTr("Unreject") : qsTr("Reject")
                        highlighted: viewer.isRejected
                        property string tip: viewer.isRejected ? qsTr("Takes the rejected mark away, so the photo is used again.") : qsTr("Marks this photo as not good enough. It stays where it is, but is left out when you combine photos.")
                        Accessible.description: tip
                        onClicked: viewer.requestToggleReject()
                    }

                    Button {
                        objectName: "moveRejected"
                        width: parent.width; implicitHeight: actionCol.high
                        visible: !viewer.isJpg && (viewer.advanced || viewer.rejectedCount > 0)
                        text: viewer.rejectedCount > 0
                              ? qsTr("Move rejected (%1)").arg(viewer.rejectedCount)
                              : qsTr("Move rejected")
                        enabled: viewer.rejectedCount > 0 && !organizer.running
                        property string tip: viewer.rejectedCount === 0 ? qsTr("No photo is rejected. Press Reject on a weak photo first.") : organizer.running ? qsTr("Wait until the other work with files is done.")
                                                   : qsTr("Moves the photos you rejected into a folder called rejected, near where they are now. Asks first.")
                        Accessible.description: tip
                        onClicked: { footerError.text = ""; finalizeDialog.open() }
                    }

                    Button {
                        width: parent.width; implicitHeight: actionCol.high
                        text: qsTr("Check photos")
                        property string tip: qsTr("Finds weak photos by comparing them with a good one. Nothing is moved or deleted.")
                        Accessible.description: tip
                        onClicked: viewer.sectionRequested(2)
                    }

                    Button {
                        width: parent.width; implicitHeight: actionCol.high
                        text: qsTr("Delete")
                        property string tip: qsTr("Moves this file to the Trash. Asks first.")
                        Accessible.description: tip
                        onClicked: { footerError.text = ""; deleteDialog.open() }
                    }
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
                    objectName: "viewerPicture"
                    anchors { top: parent.top; bottom: parent.bottom; right: parent.right }
                    width: viewer.sideBySide ? Math.floor((parent.width - 2) / 2) : parent.width
                    clip: true
                    contentWidth:  Math.max(width,  imgWrap.width)
                    contentHeight: Math.max(height, imgWrap.height)
                    onContentXChanged: if (viewer.sideBySide && beforeSide.contentX !== contentX) beforeSide.contentX = contentX
                    onContentYChanged: if (viewer.sideBySide && beforeSide.contentY !== contentY) beforeSide.contentY = contentY

                    Item {
                        id: imgWrap
                        width:  Math.max(1, imageItem.width)
                        height: Math.max(1, imageItem.height)
                        x: Math.max(0, (flickable.width  - width)  / 2)
                        y: Math.max(0, (flickable.height - height) / 2)

                        SteadyPicture {
                            id: imageItem
                            property string fittedFile: ""
                            property size   fittedSize
                            objectName: "viewerImage"
                            width:  Math.max(1, sourceSize.width  * viewer.zoomLevel)
                            height: Math.max(1, sourceSize.height * viewer.zoomLevel)
                            smooth: viewer.zoomLevel < 1.5
                            file: viewer.filePath
                            source: viewer.pictureAddress(viewer.shownLook)

                            onArrived: {
                                if (fittedFile !== file || fittedSize !== sourceSize) viewer.fitImage()
                                fittedFile = file
                                fittedSize = sourceSize
                                if (viewer.autoStretch) viewer.suitedA = pictureService.suitedStretch(viewer.filePath) || 0.1
                            }
                        }
                        SteadyPicture {
                            objectName: "viewerBefore"
                            anchors.fill: imageItem
                            visible: viewer.glowPanel !== null && viewer.glowPanel.holding && ready
                            smooth: imageItem.smooth
                            file: viewer.filePath
                            source: viewer.glowPanel !== null && viewer.glowPanel.wantsBefore ? viewer.pictureAddress(viewer.lookBefore) : ""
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
                            running: imageItem.loading
                        }

                        Loader {
                            id: glowOverlay
                            anchors.fill: imageItem
                            active: viewer.pointing && imageItem.ready
                            sourceComponent: GlowOverlay {
                                objectName: "glowOverlay"
                                glow: viewer.glowService
                                protecting: viewer.glowPanel ? viewer.glowPanel.protecting : ""
                                middle: Qt.point((flickable.contentX + flickable.width / 2 - imgWrap.x) / Math.max(1, imgWrap.width),
                                                 (flickable.contentY + flickable.height / 2 - imgWrap.y) / Math.max(1, imgWrap.height))
                                onFinished: viewer.glowPanel.protecting = ""
                                onLeaving: viewer.glowPanel.focusPoints()
                            }
                        }

                        Column {
                            anchors.centerIn: parent
                            spacing: 8
                            visible: imageItem.failed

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

                Flickable {
                    id: beforeSide
                    objectName: "viewerBeforeSide"
                    anchors { top: parent.top; bottom: parent.bottom; left: parent.left }
                    width: flickable.width
                    visible: viewer.sideBySide
                    clip: true
                    contentWidth:  flickable.contentWidth
                    contentHeight: flickable.contentHeight
                    onVisibleChanged: if (visible) { contentX = flickable.contentX; contentY = flickable.contentY }
                    onContentXChanged: if (visible && flickable.contentX !== contentX) flickable.contentX = contentX
                    onContentYChanged: if (visible && flickable.contentY !== contentY) flickable.contentY = contentY

                    SteadyPicture {
                        x: imgWrap.x
                        y: imgWrap.y
                        width: imgWrap.width
                        height: imgWrap.height
                        smooth: imageItem.smooth
                        file: viewer.filePath
                        source: viewer.sideBySide ? viewer.pictureAddress(viewer.lookBefore) : ""
                    }
                }
                Repeater {
                    model: viewer.sideBySide ? [qsTr("Before"), qsTr("After")] : []
                    Rectangle {
                        required property string modelData
                        required property int index
                        x: (index === 0 ? 0 : flickable.x) + 8
                        y: 8
                        width: sideName.implicitWidth + 16
                        height: 24
                        radius: 4
                        color: "#b0000000"
                        Text { textFormat: Text.PlainText; id: sideName; anchors.centerIn: parent; text: parent.modelData; color: "#eef2f4"; font.pixelSize: 13 }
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
                        property string tip: modelData.split("/").pop() + "\n" + (viewer.rejectedSet[modelData] ? qsTr("Rejected, as the red dot shows. Click to open it.") : qsTr("Click to open it."))
                        Accessible.description: tip
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData.split("/").pop()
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
                                    + (appSettings.autoStretch ? "?auto=1" : "?a=0.1&p=99.0&d=0")
                            sourceSize: Qt.size(240, 240)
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
                        textFormat: Text.PlainText
                        width: parent.width
                        text: viewer.filePath
                        color: Theme.textSoft; font.pixelSize: 12
                        elide: Text.ElideMiddle
                        property string tip: qsTr("Where this photo is on your computer.")
                        Accessible.description: tip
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
            id: stackingSection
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
                textFormat: Text.PlainText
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
                AppButton { text: qsTr("Cancel"); onClicked: finalizeDialog.reject(); tip: qsTr("Leaves every photo where it is.") }
                AppButton { text: qsTr("Move rejected"); primary: true; tip: qsTr("Moves them now. Nothing is deleted."); onClicked: finalizeDialog.accept() }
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
                textFormat: Text.PlainText
                width: parent.width
                text: qsTr("Move to Trash:\n%1").arg(viewer.filePath.split("/").pop())
                color: Theme.text; font.pixelSize: 13; wrapMode: Text.WordWrap
            }
            Text {
                textFormat: Text.PlainText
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
                AppButton { text: qsTr("Cancel"); onClicked: deleteDialog.reject(); tip: qsTr("Keeps the photo.") }
                AppButton { text: qsTr("Move to the Trash"); primary: true; tip: qsTr("Moves the photo to the Trash of your computer. You can get it back from there."); onClicked: deleteDialog.accept() }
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
