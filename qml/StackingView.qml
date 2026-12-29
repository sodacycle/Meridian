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
    property alias mosaicQuestion: mosaicDialog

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
            return { list: root.cometPhotos().concat(metadataModel.withoutTime(root.frameList())), panelIds: [], mosaic: false }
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
        root.flatDarkPaths = found.flatDarks || []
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
    property var  flatDarkPaths: []
    readonly property bool flatsAlone: flatPaths.length > 0 && biasPaths.length === 0 && darkPaths.length === 0 && flatDarkPaths.length === 0

    function clearCalibration() {
        stackingService.stopSearch()
        root.darkPaths = []; root.flatPaths = []; root.biasPaths = []; root.flatDarkPaths = []; root.calibProbed = false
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
                objectName: "stackSummary"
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
                            textFormat: Text.PlainText
                            text: root.targetName !== "" ? root.targetName : qsTr("(unknown)", "object")
                            color: Theme.text; font.pixelSize: 13; font.bold: true
                        }
                    }
                    Row {
                        objectName: "stackSource"
                        spacing: 8
                        Text { text: qsTr("Use:"); color: Theme.textSoft; font.pixelSize: 13
                               anchors.verticalCenter: parent.verticalCenter }
                        RadioButton {
                            id: srcTarget
                            property string tip: stackingService.stacking ? qsTr("Wait until the photos are combined, or stop it.") : root.targetName === "" ? qsTr("Meridian does not know which object this is.") : qsTr("Uses all your photos of this object, from every folder and night.")
                            Accessible.description: tip
                            text: qsTr("All photos of this object")
                            checked: root.sourceMode === "target"
                            enabled: !stackingService.stacking && root.targetName !== ""
                            onCheckedChanged: if (checked) root.sourceMode = "target"
                            contentItem: Text {
                                textFormat: Text.PlainText
                                text: srcTarget.text; color: Theme.text; font.pixelSize: 13
                                leftPadding: srcTarget.indicator.width + 4
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                        RadioButton {
                            id: srcShown
                            property string tip: stackingService.stacking ? qsTr("Wait until the photos are combined, or stop it.") : qsTr("Uses only the photos in the list under All files.")
                            Accessible.description: tip
                            text: qsTr("Only the ones listed in All files")
                            checked: root.sourceMode === "shown"
                            enabled: !stackingService.stacking
                            onCheckedChanged: if (checked) root.sourceMode = "shown"
                            contentItem: Text {
                                textFormat: Text.PlainText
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
                            textFormat: Text.PlainText
                            text: (root.sourceMode === "target" ? qsTr("%1 of %2") : qsTr("%1 of %2 listed"))
                                  .arg(root.availableCount).arg(root.effectiveCandidates.length)
                                  property string tip: qsTr("How many photos will be used. Rejected ones are left out.")
                                  Accessible.description: tip
                            color: Theme.text; font.pixelSize: 13; font.bold: true
                        }
                    }
                    Row {
                        objectName: "linedUpTo"
                        spacing: 8
                        Text { text: qsTr("Lined up to:"); color: Theme.textSoft; font.pixelSize: 13 }
                        Text {
                            textFormat: Text.PlainText
                            width: summaryCol.width - 90
                            text: root.referencePath !== ""
                                  ? root.referencePath.split("/").pop() : qsTr("(first frame)")
                                  property string tip: qsTr("All the others are turned and shifted to fit this photo. Open another photo to change it.")
                                  Accessible.description: tip
                            color: Theme.text; font.pixelSize: 13
                            elide: Text.ElideMiddle
                        }
                    }
                }
            }

            Rectangle {
                objectName: "mosaicChoice"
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
                        textFormat: Text.PlainText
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
                        property string tip: stackingService.stacking ? qsTr("Wait until the photos are combined, or stop it.") : !root.alignFrames ? qsTr("Turn on “Line the photos up on their stars” first.") : qsTr("Joins the photos side by side into one wide picture. Needs more memory and time.")
                        Accessible.description: tip
                        text: qsTr("One wide picture (all photos)")
                        checked: root.mosaicMode
                        enabled: !stackingService.stacking && root.alignFrames
                        onCheckedChanged: if (checked) root.setMosaicDecision(root.targetName, true)
                        contentItem: Text {
                            textFormat: Text.PlainText
                            text: mosaicAll.text; color: Theme.text; font.pixelSize: 13
                            leftPadding: mosaicAll.indicator.width + 6; verticalAlignment: Text.AlignVCenter
                        }
                    }
                    RadioButton {
                        id: mosaicOne
                        property string tip: stackingService.stacking ? qsTr("Wait until the photos are combined, or stop it.") : qsTr("Leaves out the photos of other parts of the sky.")
                        Accessible.description: tip
                        text: qsTr("Only the photos near the open one")
                        checked: !root.mosaicMode
                        enabled: !stackingService.stacking
                        onCheckedChanged: if (checked) root.setMosaicDecision(root.targetName, false)
                        contentItem: Text {
                            textFormat: Text.PlainText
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
                    objectName: "alignPhotos"
                    property string tip: stackingService.stacking ? qsTr("Wait until the photos are combined, or stop it.") : qsTr("Turns and shifts every photo so the stars lie on top of each other. Without it, stars come out as lines.")
                    Accessible.description: tip
                    text: qsTr("Line the photos up on their stars")
                    checked: root.alignFrames
                    onCheckedChanged: root.alignFrames = checked
                    enabled: !stackingService.stacking
                    contentItem: Text {
                        textFormat: Text.PlainText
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
                    objectName: "combineMethod"
                    spacing: 16
                    Text {
                        text: qsTr("Combine:"); color: Theme.textSoft; font.pixelSize: 13
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    RadioButton {
                        id: rbAverage
                        property string tip: stackingService.stacking ? qsTr("Wait until the photos are combined, or stop it.") : qsTr("Adds the photos up and divides. Quick, but satellite trails stay visible.")
                        Accessible.description: tip
                        text: qsTr("Average")
                        checked: root.combineMethod === "average"
                        enabled: !stackingService.stacking
                        onCheckedChanged: if (checked) root.combineMethod = "average"
                        contentItem: Text {
                            textFormat: Text.PlainText
                            text: rbAverage.text; color: Theme.text; font.pixelSize: 13
                            leftPadding: rbAverage.indicator.width + 6
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                    RadioButton {
                        id: rbSigma
                        property string tip: stackingService.stacking ? qsTr("Wait until the photos are combined, or stop it.") : qsTr("Leaves out dots that are far brighter or darker than in the other photos, such as satellite trails. Takes longer.")
                        Accessible.description: tip
                        text: qsTr("Sigma-clipped average")
                        checked: root.combineMethod === "sigma"
                        enabled: !stackingService.stacking
                        onCheckedChanged: if (checked) root.combineMethod = "sigma"
                        contentItem: Text {
                            textFormat: Text.PlainText
                            text: rbSigma.text; color: Theme.text; font.pixelSize: 13
                            leftPadding: rbSigma.indicator.width + 6
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: root.combineMethod === "sigma"
                          ? qsTr("Leaves out satellite trails and hot pixels. Works from 4 photos up. Slower.")
                          : qsTr("The plain average of every photo. Fastest.")
                    color: Theme.textSoft; font.pixelSize: 12
                }

                CheckBox {
                    objectName: "favourBest"
                    property string tip: root.busy ? qsTr("Wait until the photos are combined, or stop it.") : !root.alignFrames ? qsTr("Turn on “Line the photos up on their stars” first.") : qsTr("Gives sharp photos with many stars more weight. No photo is left out by this.")
                    Accessible.description: tip
                    text: qsTr("Let the best photos count more")
                    checked: root.favourBest
                    enabled: !root.busy && root.alignFrames
                    onToggled: root.favourBest = checked
                }
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    wrapMode: Text.WordWrap
                    leftPadding: 26
                    text: !root.alignFrames ? qsTr("Turn on “Line the photos up on their stars” first.") : qsTr("Sharp, clear photos add more to the picture than hazy or blurred ones.")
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
                        property string tip: root.busy ? qsTr("Wait until the photos are combined, or stop it.") : !root.alignFrames ? qsTr("Turn on “Line the photos up on their stars” first.") : qsTr("How many of the photos to use. The weakest are left out of the picture. They are not moved or deleted.")
                        Accessible.description: tip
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
                        property string tip: root.busy ? qsTr("Wait until the photos are combined, or stop it.") : qsTr("Lines the photos up on the comet, not on the stars. You mark the comet in two photos first.")
                        Accessible.description: tip
                        text: qsTr("This is a comet")
                        checked: root.cometMode
                        enabled: !root.busy
                        onToggled: root.cometMode = checked
                    }
                    Text {
                        textFormat: Text.PlainText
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
                            property string tip: root.busy ? qsTr("Wait until the photos are combined, or stop it.") : root.availableCount < 2 ? qsTr("This needs at least two photos.") : qsTr("Opens two photos of the night, so you can click the comet in both.")
                            Accessible.description: tip
                            text: root.cometMarks ? qsTr("Mark the comet again…") : qsTr("Mark the comet…")
                            highlighted: !root.cometMarks
                            enabled: !root.busy && root.availableCount >= 2
                            onClicked: cometDialog.begin(root.cometPhotos())
                        }
                        Text {
                            visible: root.cometMarks !== null
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("✓ Marked"); color: Theme.good; font.pixelSize: 13
                            property string tip: qsTr("You marked the comet in two photos.")
                            Accessible.description: tip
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
                        objectName: "outputMode"
                        property string tip: stackingService.stacking ? qsTr("Wait until the photos are combined, or stop it.") : qsTr("What kind of picture to make: colour, black and white, or one colour only.")
                        Accessible.description: tip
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
                    textFormat: Text.PlainText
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
                    property string tip: stackingService.stacking ? qsTr("Wait until the photos are combined, or stop it.") : qsTr("Evens out red, green and blue, so the sky looks grey and not green.")
                    Accessible.description: tip
                    text: qsTr("Auto colour balance")
                    visible: root.colourOutput
                    checked: root.autoBalance
                    onCheckedChanged: root.autoBalance = checked
                    enabled: !stackingService.stacking
                    contentItem: Text {
                        textFormat: Text.PlainText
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
                    objectName: "useCalibration"
                    property string tip: stackingService.stacking ? qsTr("Wait until the photos are combined, or stop it.") : qsTr("Uses special frames to remove hot dots, dust spots and dark corners from the photos.")
                    Accessible.description: tip
                    text: qsTr("Apply calibration frames (darks / flats / bias)")
                    checked: root.calibrationEnabled
                    onCheckedChanged: { root.calibrationEnabled = checked; if (!checked) stackingService.stopSearch() }
                    enabled: !stackingService.stacking
                    contentItem: Text {
                        textFormat: Text.PlainText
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
                            property string tip: stackingService.stacking ? qsTr("Wait until the photos are combined, or stop it.") : qsTr("Looks beside the photos and in your other folders for frames that match.")
                            Accessible.description: tip
                            text: qsTr("Find them for me")
                            checked: root.calibMode === "auto"
                            enabled: !stackingService.stacking
                            onCheckedChanged: if (checked) { root.calibMode = "auto"; root.clearCalibration() }
                            contentItem: Text {
                                textFormat: Text.PlainText
                                text: calAuto.text; color: Theme.text; font.pixelSize: 13
                                leftPadding: calAuto.indicator.width + 4; verticalAlignment: Text.AlignVCenter
                            }
                        }
                        RadioButton {
                            id: calManual
                            property string tip: stackingService.stacking ? qsTr("Wait until the photos are combined, or stop it.") : qsTr("You show Meridian the folder for each kind of frame.")
                            Accessible.description: tip
                            text: qsTr("Choose folders")
                            checked: root.calibMode === "manual"
                            enabled: !stackingService.stacking
                            onCheckedChanged: if (checked) { root.calibMode = "manual"; root.clearCalibration() }
                            contentItem: Text {
                                textFormat: Text.PlainText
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
                            property string tip: stackingService.stacking ? qsTr("Wait until the photos are combined, or stop it.") : stackingService.searching ? qsTr("The search is running.") : root.availableCount === 0 ? qsTr("There are no photos to match them to.") : qsTr("Looks for darks, flats and bias frames that fit these photos. Nothing is moved.")
                            Accessible.description: tip
                            text: stackingService.searching ? qsTr("Searching…") : qsTr("Find matching calibration")
                            enabled: !stackingService.stacking && !stackingService.searching && root.frameList().length > 0
                            onClicked: root.findCalibration()
                        }
                        Button {
                            objectName: "stopSearch"
                            property string tip: qsTr("Stops looking. Frames found earlier stay chosen.")
                            Accessible.description: tip
                            visible: stackingService.searching
                            text: qsTr("Stop")
                            onClicked: stackingService.stopSearch()
                        }
                    }
                    Text {
                        textFormat: Text.PlainText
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
                                property string tip: stackingService.stacking ? qsTr("Wait until the photos are combined, or stop it.") : modelData.key === "dark" ? qsTr("Choose the folder with your darks. Those are taken with the lens covered, as long as your photos.")
                                                                              : modelData.key === "flat" ? qsTr("Choose the folder with your flats. Those are photos of an evenly lit surface.")
                                                                              : qsTr("Choose the folder with your bias frames. Those are taken with the lens covered, as short as possible.")
                                Accessible.description: tip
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
                                textFormat: Text.PlainText
                                anchors.verticalCenter: parent.verticalCenter
                                readonly property int cnt: modelData.key === "dark" ? root.darkPaths.length
                                                         : (modelData.key === "flat" ? root.flatPaths.length
                                                            : root.biasPaths.length)
                                                            property string tip: modelData.key === "dark" ? qsTr("Darks show the glow of the camera itself, so that it can be taken away.")
                                                    : modelData.key === "flat" ? qsTr("Flats show dust and dark corners, so that they can be evened out.")
                                                    : qsTr("Bias frames show what the camera adds to every photo, so that it can be taken away.")
                                                            Accessible.description: tip
                                text: modelData.label + ": " + (cnt === 0 ? qsTr("none", "calibration frames")
                                                              : (cnt === 1 ? qsTr("%1 frame") : qsTr("%1 frames")).arg(cnt))
                                color: cnt > 0 ? Theme.good : Theme.textSoft
                                font.pixelSize: 13
                            }
                        }
                    }
                    Text {
                        textFormat: Text.PlainText
                        objectName: "flatsHint"
                        visible: root.flatsAlone || (root.flatPaths.length > 0 && root.biasPaths.length === 0 && root.flatDarkPaths.length > 0)
                        width: parent.width - 26
                        wrapMode: Text.WordWrap
                        text: root.flatsAlone
                              ? qsTr("These flats have no bias frames, so the corners may come out too bright. You can still go on. Bias frames: lens covered, shortest exposure, same gain.")
                              : qsTr("There are no bias frames. Short darks that match the flats are used instead (%1).").arg(root.flatDarkPaths.length)
                        color: root.flatsAlone ? Theme.caution : Theme.textSoft; font.pixelSize: 12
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
                        property string tip: root.busy ? qsTr("Wait until the photos are combined, or stop it.") : qsTr("How the darks, flats and bias frames are joined before they are used. Median takes the middle value of each dot.")
                        Accessible.description: tip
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
                        property string tip: root.busy ? qsTr("Wait until the photos are combined, or stop it.") : !root.alignFrames ? qsTr("Turn on “Line the photos up on their stars” first.") : qsTr("Drizzle spreads each photo as small drops over a larger picture. With many photos this can show finer detail. Takes longer and needs more memory.")
                        Accessible.description: tip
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
                        textFormat: Text.PlainText
                        visible: root.drizzle > 1
                        text: qsTr("Drop size: %1").arg(Number(root.dropSize).toLocaleString(Qt.locale(), "f", 1))
                        color: Theme.textSoft; font.pixelSize: 13; anchors.verticalCenter: parent.verticalCenter
                    }
                    Slider {
                        objectName: "dropSize"
                        property string tip: root.busy ? qsTr("Wait until the photos are combined, or stop it.") : qsTr("How large each drop is. Smaller can be sharper but needs more photos, or the picture gets grainy.")
                        Accessible.description: tip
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
                    textFormat: Text.PlainText
                    width: parent.width; wrapMode: Text.WordWrap
                    text: !root.alignFrames ? qsTr("Turn on “Line the photos up on their stars” first.") : root.drizzle > 1
                          ? qsTr("Brings out finer detail when there are many photos that are slightly shifted from each other. Works best with 30 or more. The picture is much larger and takes longer.")
                          : qsTr("Drizzle can bring out finer detail when you have 30 or more photos.")
                    color: Theme.textSoft; font.pixelSize: 12
                }
                Column {
                    visible: root.mosaicActive
                    width: parent.width
                    spacing: 6
                    CheckBox { objectName: "blendSeams"; text: qsTr("Blend the seams between photos"); checked: root.blendSeams; enabled: !root.busy; onToggled: root.blendSeams = checked; property string tip: root.busy ? qsTr("Wait until the photos are combined, or stop it.") : qsTr("Fades the photos into each other, so no edges show."); Accessible.description: tip }
                    CheckBox { objectName: "evenBackground"; text: qsTr("Even out the sky background"); checked: root.evenBackground; enabled: !root.busy; onToggled: root.evenBackground = checked; property string tip: root.busy ? qsTr("Wait until the photos are combined, or stop it.") : qsTr("Makes the empty sky equally bright in every part."); Accessible.description: tip }
                    CheckBox { objectName: "placeByPointing"; text: qsTr("Place photos that share no stars by where the telescope pointed"); checked: root.placeByPointing; enabled: !root.busy; onToggled: root.placeByPointing = checked; property string tip: root.busy ? qsTr("Wait until the photos are combined, or stop it.") : qsTr("Less exact, but keeps parts that would be left out. Turned off, they are left out."); Accessible.description: tip }
                }
            }

            Row {
                spacing: 10

                Button {
                    id: stackBtn
                    objectName: "combinePhotos"
                    property string tip: root.busy ? qsTr("Photos are already being combined.") : stackingService.searching ? qsTr("Wait until the search for calibration frames is done, or stop it.")
                                         : root.availableCount < 2 ? qsTr("Combining needs at least two photos.") : root.cometMode && !root.cometMarks ? qsTr("Mark the comet first.")
                                         : qsTr("Makes one better picture out of all these photos. This can take a while. The photos stay as they are.")
                    Accessible.description: tip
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
                                                      ? { darks: root.darkPaths, flats: root.flatPaths, bias: root.biasPaths, flatDarks: root.flatDarkPaths }
                                                      : ({}),
                                                   plan.panelIds,
                                                   plan.mosaic,
                                                   root.stackOptions())
                    }
                }
                Button {
                    objectName: "stopStacking"
                    property string tip: qsTr("Stops combining. No picture is made and your photos stay as they are.")
                    Accessible.description: tip
                    text: qsTr("Stop")
                    visible: stackingService.stacking
                    onClicked: stackingService.cancel()
                }
            }

            Text {
                textFormat: Text.PlainText
                objectName: "whyNot"
                visible: root.availableCount < 2 || root.cometMode && !root.cometMarks
                text: root.availableCount >= 2 ? qsTr("Mark the comet first.") : qsTr("Open a photo in the Photo viewer first. Combining needs at least two that match.")
                color: Theme.caution; font.pixelSize: 13
                width: parent.width; wrapMode: Text.WordWrap
            }

            Column {
                objectName: "stackProgress"
                width: parent.width
                spacing: 6
                visible: stackingService.stacking

                Text {
                    textFormat: Text.PlainText
                    text: stackingService.phase + "  "
                          + stackingService.progressDone + " / " + stackingService.progressTotal
                          property string tip: qsTr("What is being done now, and how far it is.")
                          Accessible.description: tip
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
                objectName: "stackResult"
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
                        textFormat: Text.PlainText
                        visible: stackingService.lastError !== ""
                        width: parent.width; wrapMode: Text.WordWrap
                        text: stackingService.stopped ? qsTr("Stopped. No picture was made.")
                                                      : qsTr("Stacking failed: %1").arg(stackingService.lastError)
                        color: stackingService.stopped ? Theme.text : Theme.problem; font.pixelSize: 13
                    }
                    Text {
                        textFormat: Text.PlainText
                        visible: stackingService.resultPath !== ""
                        text: stackingService.framesUsed < stackingService.framesTotal
                              ? qsTr("✓ Stacked %1 of %2 photos").arg(stackingService.framesUsed).arg(stackingService.framesTotal)
                              : qsTr("✓ Stacked %1 frames").arg(stackingService.framesUsed)
                        color: Theme.good; font.pixelSize: 13; font.bold: true
                    }
                    Text {
                        textFormat: Text.PlainText
                        visible: stackingService.resultPath !== "" && stackingService.framesSetAside > 0
                        width: parent.width; wrapMode: Text.WordWrap
                        text: qsTr("Left out because the others were better: %1").arg(stackingService.framesSetAside)
                        color: Theme.textSoft; font.pixelSize: 13
                    }
                    Text {
                        textFormat: Text.PlainText
                        visible: stackingService.lastWarning !== ""
                        width: parent.width; wrapMode: Text.WordWrap
                        text: "⚠ " + stackingService.lastWarning
                        color: Theme.caution; font.pixelSize: 13
                    }
                    Text {
                        textFormat: Text.PlainText
                        visible: stackingService.resultPath !== ""
                        width: parent.width; wrapMode: Text.WrapAnywhere
                        text: stackingService.resultPath
                        color: Theme.textSoft; font.pixelSize: 12
                    }
                    Row {
                        visible: stackingService.resultPath !== ""
                        spacing: 10
                        Button {
                            objectName: "openResult"
                            text: qsTr("Open Result in Viewer")
                            property string tip: qsTr("Shows the new picture, where you can make it brighter and save it to share.")
                            Accessible.description: tip
                            highlighted: true
                            onClicked: root.openResultRequested(stackingService.resultPath)
                        }
                        Button {
                            objectName: "resultSiril"
                            property string tip: enabled ? qsTr("Starts Siril with the new picture open.") : qsTr("Siril is already being started.")
                            Accessible.description: tip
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
                    : root.availableCount < 3 ? qsTr("Siril needs at least three photos.")
                    : root.mosaicActive ? qsTr("Siril joins all the photos into one wide picture. This needs Siril 1.4 or newer, an internet connection for its star maps, and a lot of free space.")
                    : qsTr("Sends these photos and the calibration frames chosen above to Siril, then brings the finished picture back. Your originals are not changed.")
                AppButton {
                    objectName: "findSiril"
                    tip: qsTr("Asks where Siril is on this computer.")
                    visible: !sirilService.available
                    text: qsTr("Find Siril…")
                    onClicked: sirilService.chooseProgram()
                }
                AppButton {
                    objectName: "changeSiril"
                    visible: sirilService.available && !sirilService.running
                    quiet: true
                    text: qsTr("Change…")
                    tip: qsTr("Show Meridian where Siril is. Now: %1").arg(sirilService.program)
                    onClicked: sirilService.chooseProgram()
                }
                AppButton {
                    visible: sirilService.resultPath !== "" && !sirilService.running
                    text: qsTr("Open the picture")
                    tip: qsTr("Shows the picture Siril made.")
                    onClicked: root.openResultRequested(sirilService.resultPath)
                }
                AppButton {
                    objectName: "startSiril"
                    tip: enabled ? qsTr("Siril combines the photos in the background. This can take long and needs much free space. Your originals are not changed.")
                         : root.busy ? qsTr("Photos are already being combined.") : stackingService.searching ? qsTr("Wait until the search for calibration frames is done, or stop it.") : qsTr("Siril needs at least three photos.")
                    visible: sirilService.available && !sirilService.running
                    enabled: !root.busy && !stackingService.searching && root.availableCount >= 3
                    text: qsTr("Combine with Siril")
                    onClicked: {
                        var plan = root.stackPlan()
                        sirilService.start(plan.list,
                                           root.calibrationEnabled ? root.darkPaths : [],
                                           root.calibrationEnabled ? root.flatPaths : [],
                                           root.calibrationEnabled ? (root.biasPaths.length > 0 ? root.biasPaths : root.flatDarkPaths) : [],
                                           root.targetName, stackingService.isColour(plan.list[0]), plan.mosaic)
                    }
                }
                AppButton { visible: sirilService.running; text: qsTr("Stop"); tip: qsTr("Stops Siril. No picture is made and your photos stay as they are."); onClicked: sirilService.cancel() }
                below: ProgressBar {
                    property string tip: qsTr("How far Siril is.")
                    Accessible.description: tip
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
                textFormat: Text.PlainText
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
                    tip: qsTr("Combines only the photos taken close to the open one. You can change this later.")
                    onClicked: { root.setMosaicDecision(root.targetName, false); mosaicDialog.close() }
                }
                AppButton {
                    text: qsTr("One wide picture")
                    tip: qsTr("Joins all the photos into one wide picture. You can change this later.")
                    primary: true
                    onClicked: { root.setMosaicDecision(root.targetName, true); mosaicDialog.close() }
                }
            }
        }
    }
}
