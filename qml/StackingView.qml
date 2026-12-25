import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtCore
import Meridian

Item {
    id: root

    property var    candidatePaths: []
    property var    rejectedSet: ({})
    property string referencePath: ""
    property string targetName: ""

    signal openResultRequested(string path)

    property alias cometDialog: cometDialog

    Settings {
        category: "stacking"
        property alias mosaicDecisions: root.mosaicDecisions
        property alias masterMethod: root.masterMethod
        property alias blendSeams: root.blendSeams
        property alias evenBackground: root.evenBackground
        property alias placeByPointing: root.placeByPointing
        property alias favourBest: root.favourBest
    }

    // Mosaic awareness: the frame set is clustered by pointing (RA/DEC), exactly
    // as the Culling tab does. When it falls into separate panels the user picks
    // whether to assemble a mosaic or stack only the open frame's panel.
    property int    detectedPanels: 1
    property int    significantPanels: 1
    property real   mosaicWidth: 0
    property bool   mosaicMode: false
    property string mosaicDecisions: "{}"
    readonly property bool mosaicActive: mosaicMode && alignFrames && significantPanels >= 2 && !cometMode

    property bool favourBest: true
    property int  keepBest: 100

    property bool cometMode: false
    property var  cometMarks: null
    readonly property bool looksLikeComet: /comet|(^|\s)[CPDXA][\s_\/-]?\d{4}[\s_-]?[A-Z]{1,2}\d|^\s*\d{1,3}P([\s\/_-]|$)/i.test(targetName)
    onReferencePathChanged: suggestOutput()

    function cometPhotos() {
        return metadataModel.nightAround(root.frameList(), root.referencePath)
    }

    onVisibleChanged: {
        if (visible) root.refreshMosaic()
        else mosaicDialog.close()
    }
    onSourceModeChanged:  root.refreshMosaic()
    onTargetNameChanged:  { stackingService.stopSearch(); root.cometMode = false; root.cometMarks = null; root.keepBest = 100; root.outputChosen = false; root.suggestOutput(); root.refreshMosaic() }

    function angSep(a, b) {
        var dRa = Math.abs(a.ra - b.ra)
        if (dRa > 180) dRa = 360 - dRa
        var mdec = (a.dec + b.dec) / 2 * Math.PI / 180
        var x = dRa * Math.cos(mdec)
        var y = a.dec - b.dec
        return Math.sqrt(x * x + y * y)
    }

    // Clusters a path list into panels at 0.2°, returning per-path panel ids
    // (aligned to the list), the panel count, and how many panels are populated.
    function clusterIds(paths) {
        var coords = metadataModel.pointingsForPaths(paths)
        var tol = 0.2
        var panels = []
        var ids = []
        for (var i = 0; i < paths.length; i++) {
            var c = coords[paths[i]]
            if (!c) { ids.push(-1); continue }
            var best = -1, bestD = 1e9
            for (var j = 0; j < panels.length; j++) {
                var d = angSep(c, panels[j])
                if (d < tol && d < bestD) { bestD = d; best = j }
            }
            if (best === -1) {
                panels.push({ ra: c.ra, dec: c.dec, n: 1 })
                best = panels.length - 1
            } else {
                var pn = panels[best]
                pn.ra  = (pn.ra + ((c.ra - pn.ra + 540) % 360 - 180) / (pn.n + 1) + 360) % 360
                pn.dec = (pn.dec * pn.n + c.dec) / (pn.n + 1)
                pn.n  += 1
            }
            ids.push(best)
        }
        var sig = 0
        var first = null, west = 0, east = 0, south = 90, north = -90
        for (var k = 0; k < panels.length; k++) {
            var group = panels[k]
            if (group.n < 3) continue
            sig++
            if (group.n < paths.length / 1000) continue
            if (!first) first = group
            var along = ((group.ra - first.ra + 540) % 360 - 180) * Math.cos(group.dec * Math.PI / 180)
            west = Math.min(west, along); east = Math.max(east, along)
            south = Math.min(south, group.dec); north = Math.max(north, group.dec)
        }
        return { ids: ids, count: panels.length, significant: sig, wide: Math.max(east - west, north - south) }
    }

    function refPanelOf(paths, ids) {
        var ri = paths.indexOf(root.referencePath)
        if (ri < 0) ri = 0
        return (ids.length > ri) ? ids[ri] : -1
    }

    // The frames that will actually be stacked, plus the panel ids and mosaic
    // flag to hand the service. Mosaic → every panel; focus → only the open
    // frame's panel; no mosaic → the whole list unchanged.
    function stackPlan() {
        if (root.cometMode)
            return { list: root.cometPhotos(), panelIds: [], mosaic: false }
        var fl = root.frameList()
        var info = root.clusterIds(fl)
        if (root.mosaicActive)
            return { list: fl, panelIds: info.ids, mosaic: true }
        if (info.significant >= 2) {
            var rp = root.refPanelOf(fl, info.ids)
            var sub = []
            for (var i = 0; i < fl.length; i++)
                if (info.ids[i] === rp) sub.push(fl[i])
            return { list: sub, panelIds: [], mosaic: false }
        }
        return { list: fl, panelIds: [], mosaic: false }
    }

    function mosaicDecisionFor(target) {
        if (target === "") return ""
        try {
            var m = JSON.parse(root.mosaicDecisions || "{}")
            if (m[target] === true)  return "yes"
            if (m[target] === false) return "no"
        } catch (e) {}
        return ""
    }

    function setMosaicDecision(target, enabled) {
        root.mosaicMode = enabled
        if (target === "") return
        var m = {}
        try { m = JSON.parse(root.mosaicDecisions || "{}") } catch (e) { m = {} }
        m[target] = enabled
        root.mosaicDecisions = JSON.stringify(m)
    }

    function refreshMosaic() {
        if (!root.visible || stackingService.stacking) return
        var info = root.clusterIds(root.frameList())
        root.detectedPanels = info.count
        root.significantPanels = info.significant
        root.mosaicWidth = info.wide
        if (info.significant >= 2) {
            var decided = root.mosaicDecisionFor(root.targetName)
            if (decided === "yes")      root.mosaicMode = true
            else if (decided === "no")  root.mosaicMode = false
            else if (root.visible && !mosaicDialog.opened) {
                mosaicDialog.open()
            }
        } else {
            root.mosaicMode = false
        }
    }

    // "shown" = the Files-tab list (current File-Level Details view);
    // "target" = every scanned frame of the open image's target, across all folders.
    property string sourceMode: "target"
    readonly property var effectiveCandidates:
        (sourceMode === "target" && targetName !== "")
            ? metadataModel.pathsForTarget(targetName)
            : candidatePaths

    function frameList() {
        var base = effectiveCandidates
        var out = []
        for (var i = 0; i < base.length; i++) {
            var p = base[i]
            if (p && !rejectedSet[p]) out.push(p)
        }
        return out
    }

    readonly property int availableCount: frameList().length
    property string combineMethod: "average"
    property bool   alignFrames: true
    property string outputMode: "mono"
    property bool   outputChosen: false

    function suggestOutput() {
        if (!outputChosen && !stackingService.stacking)
            outputMode = stackingService.isColour(referencePath) ? "colorfull" : "mono"
    }
    property bool   autoBalance: true
    readonly property bool colourOutput: outputMode === "color" || outputMode === "colorfull"

    property bool   calibrationEnabled: false
    property string calibMode: "auto"       // "auto" = find near lights, "manual" = choose folders
    property bool   calibProbed: false
    property string masterMethod: "clip"
    property real   drizzle: 1
    property real   dropSize: 0.7
    property bool   blendSeams: true
    property bool   evenBackground: true
    property bool   placeByPointing: true
    property string calibNote: ""
    readonly property bool busy: stackingService.stacking || sirilService.running

    function stackOptions() {
        var options = { master: masterMethod, drizzle: drizzle, dropSize: dropSize,
                        feather: blendSeams, gradients: evenBackground, placeByPointing: placeByPointing,
                        favourBest: favourBest, keepBest: keepBest }
        if (cometMode && cometMarks) options.comet = cometMarks
        return options
    }
    function findCalibration() {
        root.calibProbed = false
        stackingService.searchCalibration(root.frameList(), metadataModel.calibrationPaths())
    }
    function useCalibration(found) {
        root.darkPaths = found.darks || []
        root.flatPaths = found.flats || []
        root.biasPaths = found.bias || []
        var borrowed = [found.darksFrom, found.flatsFrom, found.biasFrom].indexOf("library") >= 0
        root.calibNote = root.darkPaths.length + root.flatPaths.length + root.biasPaths.length === 0
            ? qsTr("No matching calibration frames were found beside the photos or in your other folders.")
            : borrowed ? qsTr("Some of these come from your other folders. They match the camera, size and settings of these photos.")
                       : qsTr("Found beside the photos. Darks match the exposure and temperature.")
        root.calibProbed = true
    }

    Connections {
        target: stackingService
        function onCalibrationFound(found, stopped) { if (!stopped) root.useCalibration(found) }
    }

    property var  darkPaths: []
    property var  flatPaths: []
    property var  biasPaths: []

    function clearCalibration() {
        stackingService.stopSearch()
        root.darkPaths = []; root.flatPaths = []; root.biasPaths = []; root.calibProbed = false
    }

    Rectangle { anchors.fill: parent; color: Theme.background }

    Flickable {
        anchors.fill: parent
        anchors.margins: 20
        contentHeight: content.height
        clip: true

        Column {
            id: content
            width: parent.width
            spacing: 16



            Rectangle {
                width: parent.width
                height: summaryCol.height + 24
                radius: 6; color: Theme.surface; border.color: Theme.line; border.width: 1

                Column {
                    id: summaryCol
                    anchors.left: parent.left; anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 12
                    spacing: 6

                    Row {
                        spacing: 8
                        Text { text: qsTr("Object:"); color: Theme.textSoft; font.pixelSize: 13 }
                        Text {
                            text: root.targetName !== "" ? root.targetName : qsTr("(unknown)", "object")
                            color: Theme.text; font.pixelSize: 13; font.bold: true
                        }
                    }
                    Row {
                        spacing: 8
                        Text { text: qsTr("Use:"); color: Theme.textSoft; font.pixelSize: 13
                               anchors.verticalCenter: parent.verticalCenter }
                        RadioButton {
                            id: srcTarget
                            text: qsTr("All photos of this object")
                            checked: root.sourceMode === "target"
                            enabled: !stackingService.stacking && root.targetName !== ""
                            onCheckedChanged: if (checked) root.sourceMode = "target"
                            contentItem: Text {
                                text: srcTarget.text; color: Theme.text; font.pixelSize: 13
                                leftPadding: srcTarget.indicator.width + 4
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                        RadioButton {
                            id: srcShown
                            text: qsTr("Only the ones listed in All files")
                            checked: root.sourceMode === "shown"
                            enabled: !stackingService.stacking
                            onCheckedChanged: if (checked) root.sourceMode = "shown"
                            contentItem: Text {
                                text: srcShown.text; color: Theme.text; font.pixelSize: 13
                                leftPadding: srcShown.indicator.width + 4
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }
                    Row {
                        spacing: 8
                        Text { text: qsTr("Photos to combine:"); color: Theme.textSoft; font.pixelSize: 13 }
                        Text {
                            text: (root.sourceMode === "target" ? qsTr("%1 of %2") : qsTr("%1 of %2 listed"))
                                  .arg(root.availableCount).arg(root.effectiveCandidates.length)
                            color: Theme.text; font.pixelSize: 13; font.bold: true
                        }
                    }
                    Row {
                        spacing: 8
                        Text { text: qsTr("Lined up to:"); color: Theme.textSoft; font.pixelSize: 13 }
                        Text {
                            width: summaryCol.width - 90
                            text: root.referencePath !== ""
                                  ? root.referencePath.split("/").pop() : qsTr("(first frame)")
                            color: Theme.text; font.pixelSize: 13
                            elide: Text.ElideMiddle
                        }
                    }
                }
            }

            Rectangle {
                visible: root.significantPanels >= 2
                width: parent.width
                height: mosaicCol.height + 24
                radius: 6; color: Theme.surface; border.color: Theme.caution; border.width: 1

                Column {
                    id: mosaicCol
                    anchors.left: parent.left; anchors.right: parent.right
                    anchors.top: parent.top; anchors.margins: 12
                    spacing: 8

                    Text {
                        text: qsTr("◈ Mosaic — these photos are spread over %1° of sky").arg(root.mosaicWidth.toFixed(1))
                        color: Theme.caution; font.pixelSize: 13; font.bold: true
                    }
                    Text {
                        width: parent.width; wrapMode: Text.WordWrap
                        text: qsTr("Join them all into one wide picture, or combine only the photos taken close to the open one.")
                        color: Theme.textSoft; font.pixelSize: 12
                    }
                    RadioButton {
                        id: mosaicAll
                        text: qsTr("One wide picture (all photos)")
                        checked: root.mosaicMode
                        enabled: !stackingService.stacking && root.alignFrames
                        onCheckedChanged: if (checked) root.setMosaicDecision(root.targetName, true)
                        contentItem: Text {
                            text: mosaicAll.text; color: Theme.text; font.pixelSize: 13
                            leftPadding: mosaicAll.indicator.width + 6; verticalAlignment: Text.AlignVCenter
                        }
                    }
                    RadioButton {
                        id: mosaicOne
                        text: qsTr("Only the photos near the open one")
                        checked: !root.mosaicMode
                        enabled: !stackingService.stacking
                        onCheckedChanged: if (checked) root.setMosaicDecision(root.targetName, false)
                        contentItem: Text {
                            text: mosaicOne.text; color: Theme.text; font.pixelSize: 13
                            leftPadding: mosaicOne.indicator.width + 6; verticalAlignment: Text.AlignVCenter
                        }
                    }
                    Text {
                        visible: root.mosaicMode && !root.alignFrames
                        width: parent.width; wrapMode: Text.WordWrap
                        text: qsTr("Mosaic assembly needs alignment — turn on “Line the photos up on their stars” below.")
                        color: Theme.caution; font.pixelSize: 12
                    }
                    Text {
                        visible: root.mosaicActive
                        width: parent.width; wrapMode: Text.WordWrap
                        text: qsTr("Every photo gets its own place on the sky, found from its stars. A wider picture needs more memory.")
                        color: Theme.textSoft; font.pixelSize: 12
                    }
                }
            }

            Column {
                width: parent.width
                spacing: 10

                Text { text: qsTr("Options"); color: Theme.textSoft; font.pixelSize: 14; font.bold: true }

                CheckBox {
                    id: alignCheck
                    text: qsTr("Line the photos up on their stars")
                    checked: root.alignFrames
                    onCheckedChanged: root.alignFrames = checked
                    enabled: !stackingService.stacking
                    contentItem: Text {
                        text: alignCheck.text
                        color: Theme.text; font.pixelSize: 13
                        leftPadding: alignCheck.indicator.width + 6
                        verticalAlignment: Text.AlignVCenter
                    }
                }
                Text {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: qsTr("Turn off only if they already line up.")
                    color: Theme.textSoft; font.pixelSize: 12
                    leftPadding: 26
                }

                Row {
                    spacing: 16
                    Text {
                        text: qsTr("Combine:"); color: Theme.textSoft; font.pixelSize: 13
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    RadioButton {
                        id: rbAverage
                        text: qsTr("Average")
                        checked: root.combineMethod === "average"
                        enabled: !stackingService.stacking
                        onCheckedChanged: if (checked) root.combineMethod = "average"
                        contentItem: Text {
                            text: rbAverage.text; color: Theme.text; font.pixelSize: 13
                            leftPadding: rbAverage.indicator.width + 6
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                    RadioButton {
                        id: rbSigma
                        text: qsTr("Sigma-clipped average")
                        checked: root.combineMethod === "sigma"
                        enabled: !stackingService.stacking
                        onCheckedChanged: if (checked) root.combineMethod = "sigma"
                        contentItem: Text {
                            text: rbSigma.text; color: Theme.text; font.pixelSize: 13
                            leftPadding: rbSigma.indicator.width + 6
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
                Text {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: root.combineMethod === "sigma"
                          ? qsTr("Leaves out satellite trails and hot pixels. Works from 4 photos up. Slower.")
                          : qsTr("The plain average of every photo. Fastest.")
                    color: Theme.textSoft; font.pixelSize: 12
                }

                CheckBox {
                    objectName: "favourBest"
                    text: qsTr("Let the best photos count more")
                    checked: root.favourBest
                    enabled: !root.busy && root.alignFrames
                    onToggled: root.favourBest = checked
                }
                Text {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    leftPadding: 26
                    text: qsTr("Sharp, clear photos add more to the picture than hazy or blurred ones.")
                    color: Theme.textSoft; font.pixelSize: 12
                }
                Row {
                    spacing: 10
                    Text {
                        text: qsTr("Use:"); color: Theme.textSoft; font.pixelSize: 13
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    ComboBox {
                        objectName: "keepBest"
                        width: 220
                        enabled: !root.busy && root.alignFrames
                        model: [{ label: qsTr("Every photo"), value: 100 }, { label: qsTr("The best %1%").arg(95), value: 95 },
                                { label: qsTr("The best %1%").arg(90), value: 90 }, { label: qsTr("The best %1%").arg(75), value: 75 },
                                { label: qsTr("The best %1%").arg(50), value: 50 }]
                        textRole: "label"
                        valueRole: "value"
                        readonly property int wanted: Math.max(0, model.findIndex(function(m) { return m.value === root.keepBest }))
                        onWantedChanged: currentIndex = wanted
                        Component.onCompleted: currentIndex = wanted
                        onActivated: root.keepBest = model[currentIndex].value
                    }
                }

                Column {
                    visible: appSettings.advanced || root.looksLikeComet || root.cometMode
                    width: parent.width
                    spacing: 6
                    CheckBox {
                        objectName: "cometMode"
                        text: qsTr("This is a comet")
                        checked: root.cometMode
                        enabled: !root.busy
                        onToggled: root.cometMode = checked
                    }
                    Text {
                        width: parent.width
                        wrapMode: Text.WordWrap
                        leftPadding: 26
                        text: root.cometMode ? qsTr("Uses the photos of one night. The comet stays sharp and the stars become short lines. Sigma-clipped average fades the lines.")
                                             : qsTr("A comet moves between the stars. Turn this on to line the photos up on the comet.")
                        color: Theme.textSoft; font.pixelSize: 12
                    }
                    Row {
                        x: 26
                        visible: root.cometMode
                        spacing: 10
                        Button {
                            objectName: "markComet"
                            text: root.cometMarks ? qsTr("Mark the comet again…") : qsTr("Mark the comet…")
                            highlighted: !root.cometMarks
                            enabled: !root.busy && root.availableCount >= 2
                            onClicked: cometDialog.begin(root.cometPhotos())
                        }
                        Text {
                            visible: root.cometMarks !== null
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("✓ Marked"); color: Theme.good; font.pixelSize: 13
                        }
                    }
                }

                Row {
                    spacing: 10
                    Text {
                        text: qsTr("Output:"); color: Theme.textSoft; font.pixelSize: 13
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    ComboBox {
                        id: outputCombo
                        width: 220
                        enabled: !stackingService.stacking
                        model: [
                            { label: qsTr("Mono (luminance)"),          value: "mono" },
                            { label: qsTr("Colour — full resolution"),  value: "colorfull" },
                            { label: qsTr("Colour — superpixel (½ res)"), value: "color" },
                            { label: qsTr("Red channel"),               value: "r" },
                            { label: qsTr("Green channel"),             value: "g" },
                            { label: qsTr("Blue channel"),              value: "b" }
                        ]
                        textRole: "label"
                        valueRole: "value"
                        readonly property int wanted: model.findIndex(function(m) { return m.value === root.outputMode })
                        onWantedChanged: currentIndex = wanted
                        Component.onCompleted: currentIndex = wanted
                        onActivated: { root.outputChosen = true; root.outputMode = model[currentIndex].value }
                    }
                }
                Text {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: root.outputMode === "mono"
                          ? qsTr("One greyscale picture. Works for any photo.")
                          : (root.outputMode === "colorfull"
                             ? qsTr("Full-size colour, best detail. For colour cameras only.")
                             : (root.outputMode === "color"
                                ? qsTr("Half-size colour. Faster and uses less memory. For colour cameras only.")
                                : qsTr("One colour channel as a greyscale picture. For colour cameras only.")))
                    color: Theme.textSoft; font.pixelSize: 12
                }

                CheckBox {
                    id: balanceCheck
                    text: qsTr("Auto colour balance")
                    visible: root.colourOutput
                    checked: root.autoBalance
                    onCheckedChanged: root.autoBalance = checked
                    enabled: !stackingService.stacking
                    contentItem: Text {
                        text: balanceCheck.text
                        color: Theme.text; font.pixelSize: 13
                        leftPadding: balanceCheck.indicator.width + 6
                        verticalAlignment: Text.AlignVCenter
                    }
                }
                Text {
                    visible: root.colourOutput
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: qsTr("Removes the green cast of raw colour photos.")
                    color: Theme.textSoft; font.pixelSize: 12
                    leftPadding: 26
                }

                CheckBox {
                    id: calibCheck
                    text: qsTr("Apply calibration frames (darks / flats / bias)")
                    checked: root.calibrationEnabled
                    onCheckedChanged: { root.calibrationEnabled = checked; if (!checked) stackingService.stopSearch() }
                    enabled: !stackingService.stacking
                    contentItem: Text {
                        text: calibCheck.text
                        color: Theme.text; font.pixelSize: 13
                        leftPadding: calibCheck.indicator.width + 6
                        verticalAlignment: Text.AlignVCenter
                    }
                }
                Text {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: qsTr("For telescopes that need their own darks, flats or bias. A Seestar does not. Frames of a different size are skipped.")
                    color: Theme.textSoft; font.pixelSize: 12
                    leftPadding: 26
                }

                Column {
                    visible: root.calibrationEnabled
                    width: parent.width
                    spacing: 6
                    leftPadding: 26

                    Row {
                        spacing: 16
                        RadioButton {
                            id: calAuto
                            text: qsTr("Find them for me")
                            checked: root.calibMode === "auto"
                            enabled: !stackingService.stacking
                            onCheckedChanged: if (checked) { root.calibMode = "auto"; root.clearCalibration() }
                            contentItem: Text {
                                text: calAuto.text; color: Theme.text; font.pixelSize: 13
                                leftPadding: calAuto.indicator.width + 4; verticalAlignment: Text.AlignVCenter
                            }
                        }
                        RadioButton {
                            id: calManual
                            text: qsTr("Choose folders")
                            checked: root.calibMode === "manual"
                            enabled: !stackingService.stacking
                            onCheckedChanged: if (checked) { root.calibMode = "manual"; root.clearCalibration() }
                            contentItem: Text {
                                text: calManual.text; color: Theme.text; font.pixelSize: 13
                                leftPadding: calManual.indicator.width + 4; verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }

                    Row {
                        visible: root.calibMode === "auto"
                        spacing: 10
                        Button {
                            objectName: "findCalibration"
                            text: stackingService.searching ? qsTr("Searching…") : qsTr("Find matching calibration")
                            enabled: !stackingService.stacking && !stackingService.searching && root.frameList().length > 0
                            onClicked: root.findCalibration()
                        }
                        Button {
                            objectName: "stopSearch"
                            visible: stackingService.searching
                            text: qsTr("Stop")
                            onClicked: stackingService.stopSearch()
                        }
                    }
                    Text {
                        visible: root.calibMode === "auto" && root.calibProbed
                        width: parent.width; wrapMode: Text.WordWrap
                        readonly property int total: root.darkPaths.length + root.flatPaths.length + root.biasPaths.length
                        text: root.calibNote
                        color: total > 0 ? Theme.textSoft : Theme.caution; font.pixelSize: 12
                    }

                    Repeater {
                        model: [
                            { label: qsTr("Darks"), choose: qsTr("Choose Darks…"), key: "dark" },
                            { label: qsTr("Flats"), choose: qsTr("Choose Flats…"), key: "flat" },
                            { label: qsTr("Bias"),  choose: qsTr("Choose Bias…"),  key: "bias" }
                        ]
                        delegate: Row {
                            required property var modelData
                            spacing: 8
                            Button {
                                visible: root.calibMode === "manual"
                                text: modelData.choose
                                width: 150
                                enabled: !stackingService.stacking
                                onClicked: {
                                    var l = stackingService.selectCalibrationFolder()
                                    if (l && l.length > 0) {
                                        if (modelData.key === "dark") root.darkPaths = l
                                        else if (modelData.key === "flat") root.flatPaths = l
                                        else root.biasPaths = l
                                    }
                                }
                            }
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                readonly property int cnt: modelData.key === "dark" ? root.darkPaths.length
                                                         : (modelData.key === "flat" ? root.flatPaths.length
                                                            : root.biasPaths.length)
                                text: modelData.label + ": " + (cnt === 0 ? qsTr("none", "calibration frames")
                                                              : (cnt === 1 ? qsTr("%1 frame") : qsTr("%1 frames")).arg(cnt))
                                color: cnt > 0 ? Theme.good : Theme.textSoft
                                font.pixelSize: 13
                            }
                        }
                    }
                }
            }

            Column {
                visible: appSettings.advanced
                width: parent.width
                spacing: 8

                Row {
                    visible: root.calibrationEnabled
                    spacing: 10
                    Text { text: qsTr("Calibration masters:"); color: Theme.textSoft; font.pixelSize: 13; anchors.verticalCenter: parent.verticalCenter }
                    ComboBox {
                        objectName: "masterMethod"
                        width: 220
                        enabled: !root.busy
                        model: [{ label: qsTr("Sigma-clipped average"), value: "clip" }, { label: qsTr("Median"), value: "median" }]
                        textRole: "label"
                        valueRole: "value"
                        readonly property int wanted: root.masterMethod === "median" ? 1 : 0
                        onWantedChanged: currentIndex = wanted
                        Component.onCompleted: currentIndex = wanted
                        onActivated: root.masterMethod = model[currentIndex].value
                    }
                }
                Row {
                    spacing: 10
                    Text { text: qsTr("Drizzle:"); color: Theme.textSoft; font.pixelSize: 13; anchors.verticalCenter: parent.verticalCenter }
                    ComboBox {
                        id: drizzleCombo
                        objectName: "drizzle"
                        width: 220
                        enabled: !root.busy && root.alignFrames
                        model: [{ label: qsTr("Off", "drizzle"), value: 1 }, { label: qsTr("1.5 times larger"), value: 1.5 }, { label: qsTr("2 times larger"), value: 2 }]
                        textRole: "label"
                        valueRole: "value"
                        readonly property int wanted: root.drizzle === 2 ? 2 : root.drizzle === 1.5 ? 1 : 0
                        onWantedChanged: currentIndex = wanted
                        Component.onCompleted: currentIndex = wanted
                        onActivated: root.drizzle = model[currentIndex].value
                    }
                    Text {
                        visible: root.drizzle > 1
                        text: qsTr("Drop size: %1").arg(Number(root.dropSize).toLocaleString(Qt.locale(), "f", 1))
                        color: Theme.textSoft; font.pixelSize: 13; anchors.verticalCenter: parent.verticalCenter
                    }
                    Slider {
                        objectName: "dropSize"
                        visible: root.drizzle > 1
                        width: 140
                        from: 0.4; to: 1.0; stepSize: 0.1
                        value: root.dropSize
                        enabled: !root.busy
                        anchors.verticalCenter: parent.verticalCenter
                        onMoved: root.dropSize = Math.round(value * 10) / 10
                    }
                }
                Text {
                    width: parent.width; wrapMode: Text.WordWrap
                    text: root.drizzle > 1
                          ? qsTr("Brings out finer detail when there are many photos that are slightly shifted from each other. Works best with 30 or more. The picture is much larger and takes longer.")
                          : qsTr("Drizzle can bring out finer detail when you have 30 or more photos.")
                    color: Theme.textSoft; font.pixelSize: 12
                }
                Column {
                    visible: root.mosaicActive
                    width: parent.width
                    spacing: 6
                    CheckBox { objectName: "blendSeams"; text: qsTr("Blend the seams between photos"); checked: root.blendSeams; enabled: !root.busy; onToggled: root.blendSeams = checked }
                    CheckBox { objectName: "evenBackground"; text: qsTr("Even out the sky background"); checked: root.evenBackground; enabled: !root.busy; onToggled: root.evenBackground = checked }
                    CheckBox { objectName: "placeByPointing"; text: qsTr("Place photos that share no stars by where the telescope pointed"); checked: root.placeByPointing; enabled: !root.busy; onToggled: root.placeByPointing = checked }
                }
            }

            Row {
                spacing: 10

                Button {
                    id: stackBtn
                    text: stackingService.stacking
                          ? qsTr("Stacking…")
                          : (root.mosaicActive ? qsTr("Combine into a mosaic") : qsTr("Combine the photos"))
                    highlighted: true
                    enabled: !root.busy && !stackingService.searching && root.availableCount >= 2 && (!root.cometMode || root.cometMarks !== null)
                    onClicked: {
                        var plan = root.stackPlan()
                        stackingService.integrate(plan.list,
                                                   root.referencePath,
                                                   root.targetName,
                                                   root.alignFrames,
                                                   root.combineMethod,
                                                   root.outputMode,
                                                   root.autoBalance,
                                                   root.calibrationEnabled
                                                      ? { darks: root.darkPaths, flats: root.flatPaths, bias: root.biasPaths }
                                                      : ({}),
                                                   plan.panelIds,
                                                   plan.mosaic,
                                                   root.stackOptions())
                    }
                }
                Button {
                    objectName: "stopStacking"
                    text: qsTr("Stop")
                    visible: stackingService.stacking
                    onClicked: stackingService.cancel()
                }
            }

            Text {
                visible: root.availableCount < 2
                text: qsTr("Open a photo in the Photo viewer first. Combining needs at least two that match.")
                color: Theme.caution; font.pixelSize: 13
                width: parent.width; wrapMode: Text.WordWrap
            }

            Column {
                width: parent.width
                spacing: 6
                visible: stackingService.stacking

                Text {
                    text: stackingService.phase + "  "
                          + stackingService.progressDone + " / " + stackingService.progressTotal
                    color: Theme.textSoft; font.pixelSize: 13
                }
                Rectangle {
                    width: parent.width; height: 8; radius: 4; color: Theme.surfaceHigh
                    Rectangle {
                        height: parent.height; radius: 4; color: Theme.accent
                        width: stackingService.progressTotal > 0
                               ? parent.width * stackingService.progressDone / stackingService.progressTotal
                               : 0
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: resultCol.height + 24
                radius: 6
                visible: stackingService.resultPath !== "" || stackingService.lastError !== ""
                         || stackingService.lastWarning !== ""
                color: stackingService.stopped ? Theme.surface : stackingService.lastError !== "" ? Theme.problemTint : Theme.goodTint
                border.color: stackingService.stopped ? Theme.line : stackingService.lastError !== "" ? Theme.problem : Theme.good
                border.width: 1

                Column {
                    id: resultCol
                    anchors.left: parent.left; anchors.right: parent.right
                    anchors.top: parent.top; anchors.margins: 12
                    spacing: 8

                    Text {
                        visible: stackingService.lastError !== ""
                        width: parent.width; wrapMode: Text.WordWrap
                        text: stackingService.stopped ? qsTr("Stopped. No picture was made.")
                                                      : qsTr("Stacking failed: %1").arg(stackingService.lastError)
                        color: stackingService.stopped ? Theme.text : Theme.problem; font.pixelSize: 13
                    }
                    Text {
                        visible: stackingService.resultPath !== ""
                        text: stackingService.framesUsed < stackingService.framesTotal
                              ? qsTr("✓ Stacked %1 of %2 photos").arg(stackingService.framesUsed).arg(stackingService.framesTotal)
                              : qsTr("✓ Stacked %1 frames").arg(stackingService.framesUsed)
                        color: Theme.good; font.pixelSize: 13; font.bold: true
                    }
                    Text {
                        visible: stackingService.resultPath !== "" && stackingService.framesSetAside > 0
                        width: parent.width; wrapMode: Text.WordWrap
                        text: qsTr("Left out because the others were better: %1").arg(stackingService.framesSetAside)
                        color: Theme.textSoft; font.pixelSize: 13
                    }
                    Text {
                        visible: stackingService.lastWarning !== ""
                        width: parent.width; wrapMode: Text.WordWrap
                        text: "⚠ " + stackingService.lastWarning
                        color: Theme.caution; font.pixelSize: 13
                    }
                    Text {
                        visible: stackingService.resultPath !== ""
                        width: parent.width; wrapMode: Text.WrapAnywhere
                        text: stackingService.resultPath
                        color: Theme.textSoft; font.pixelSize: 12
                    }
                    Row {
                        visible: stackingService.resultPath !== ""
                        spacing: 10
                        Button {
                            text: qsTr("Open Result in Viewer")
                            highlighted: true
                            onClicked: root.openResultRequested(stackingService.resultPath)
                        }
                        Button {
                            objectName: "resultSiril"
                            enabled: !sirilService.opening
                            text: qsTr("Open in Siril")
                            onClicked: sirilService.openFiles([stackingService.resultPath], root.targetName)
                        }
                    }
                }
            }

            ToolRow {
                objectName: "openInSirilCard"
                width: parent.width
                visible: root.availableCount > 0 || sirilService.opening
                glyph: "create"
                title: qsTr("Hand the photos to Siril")
                body: qsTr("Starts Siril with these photos open, so you can work on them there. Siril gets copies, so your originals stay as they are.")
                SirilButton {
                    objectName: "handToSiril"
                    enabled: !root.busy || sirilService.opening
                    photos: function() { return root.stackPlan().list }
                    target: root.targetName
                }
            }

            ToolRow {
                objectName: "sirilCard"
                width: parent.width
                visible: appSettings.advanced || sirilService.running
                glyph: "create"
                title: qsTr("Combine with Siril instead")
                body: sirilService.running
                          ? qsTr("Siril is working: step %1 of %2").arg(Math.max(1, sirilService.step)).arg(Math.max(1, sirilService.steps))
                    : sirilService.lastError !== "" ? sirilService.lastError
                    : sirilService.resultPath !== "" ? qsTr("Finished. Saved to %1").arg(sirilService.resultPath)
                    : !sirilService.available ? qsTr("Siril is a free program with more ways to process photos. Install it, or show Meridian where it is.")
                    : root.mosaicActive ? qsTr("Siril joins all the photos into one wide picture. This needs Siril 1.4 or newer, an internet connection for its star maps, and a lot of free space.")
                    : qsTr("Sends these photos and the calibration frames chosen above to Siril, then brings the finished picture back. Your originals are not changed.")
                AppButton {
                    objectName: "findSiril"
                    visible: !sirilService.available
                    text: qsTr("Find Siril…")
                    onClicked: sirilService.chooseProgram()
                }
                AppButton {
                    objectName: "changeSiril"
                    visible: sirilService.available && !sirilService.running
                    quiet: true
                    text: qsTr("Change…")
                    ToolTip.visible: hovered; ToolTip.delay: 400
                    ToolTip.text: qsTr("Show Meridian where Siril is.\nNow: %1").arg(sirilService.program)
                    onClicked: sirilService.chooseProgram()
                }
                AppButton {
                    visible: sirilService.resultPath !== "" && !sirilService.running
                    text: qsTr("Open the picture")
                    onClicked: root.openResultRequested(sirilService.resultPath)
                }
                AppButton {
                    objectName: "startSiril"
                    visible: sirilService.available && !sirilService.running
                    enabled: !root.busy && !stackingService.searching && root.availableCount >= 3
                    text: qsTr("Combine with Siril")
                    onClicked: {
                        var plan = root.stackPlan()
                        sirilService.start(plan.list,
                                           root.calibrationEnabled ? root.darkPaths : [],
                                           root.calibrationEnabled ? root.flatPaths : [],
                                           root.calibrationEnabled ? root.biasPaths : [],
                                           root.targetName, stackingService.isColour(plan.list[0]), plan.mosaic)
                    }
                }
                AppButton { visible: sirilService.running; text: qsTr("Stop"); onClicked: sirilService.cancel() }
                below: ProgressBar {
                    visible: sirilService.running
                    Layout.fillWidth: true
                    from: 0
                    to: Math.max(1, sirilService.steps)
                    value: Math.max(0, sirilService.step - 1) + sirilService.progress
                }
            }
        }
    }

    CometDialog {
        id: cometDialog
        objectName: "cometDialog"
        onMarked: function(first, last) { root.cometMarks = { first: first, last: last } }
    }

    AppDialog {
        id: mosaicDialog
        width: Math.min(600, parent ? parent.width - 2 * Theme.spaceL : 600)
        title: qsTr("This looks like a mosaic")

        contentItem: Column {
            spacing: 12

            Text {
                width: parent.width
                text: (root.targetName !== ""
                       ? qsTr("The photos of “%1” are spread over %2° of sky, so this looks like a mosaic.").arg(root.targetName)
                       : qsTr("These photos are spread over %1° of sky, so this looks like a mosaic."))
                      .arg(root.mosaicWidth.toFixed(1))
                color: Theme.text; wrapMode: Text.WordWrap; font.pixelSize: 13
            }
            Text {
                width: parent.width
                text: qsTr("Meridian can join them all into one wide picture, or combine only the photos taken close to the open one.")
                color: Theme.textSoft; wrapMode: Text.WordWrap; font.pixelSize: 13
            }
            Text {
                width: parent.width
                text: qsTr("Your choice is remembered for this target. You can change it on the Stacking screen.")
                color: Theme.textSoft; wrapMode: Text.WordWrap; font.pixelSize: 12; opacity: 0.8
            }
            Row {
                spacing: 8
                anchors.right: parent.right
                AppButton {
                    text: qsTr("Only nearby photos")
                    onClicked: { root.setMosaicDecision(root.targetName, false); mosaicDialog.close() }
                }
                AppButton {
                    text: qsTr("One wide picture")
                    primary: true
                    onClicked: { root.setMosaicDecision(root.targetName, true); mosaicDialog.close() }
                }
            }
        }
    }
}
