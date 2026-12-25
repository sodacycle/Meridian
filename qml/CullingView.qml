import QtQuick
import QtQuick.Controls
import QtCore
import Meridian

Item {
    id: culling

    Settings {
        category: "culling"
        property alias custStarOk:       culling.custStarOk
        property alias custStarReject:   culling.custStarReject
        property alias custBrightOk:     culling.custBrightOk
        property alias custBrightReject: culling.custBrightReject
        property alias custFwhmOk:       culling.custFwhmOk
        property alias custFwhmReject:   culling.custFwhmReject
        property alias custEccOk:        culling.custEccOk
        property alias custEccReject:    culling.custEccReject
        property alias custNoiseOk:      culling.custNoiseOk
        property alias custNoiseReject:  culling.custNoiseReject
        property alias singleFields:     culling.singleFields
    }

    property int step: 1
    property string reviewMode: ""
    property var candidatePaths: []
    property var candidateCoords: ({})
    property string targetName: ""

    property bool mosaicMode: false
    property int  detectedPanels: 1
    property string singleFields: "{}"
    readonly property var places: mosaicMode ? candidateCoords : ({})

    onCandidateCoordsChanged: culling.refreshMosaic()
    onVisibleChanged: if (visible) culling.refreshMosaic()

    function angSep(a, b) {
        var dRa = Math.abs(a.ra - b.ra)
        if (dRa > 180) dRa = 360 - dRa
        var mdec = (a.dec + b.dec) / 2 * Math.PI / 180
        var x = dRa * Math.cos(mdec)
        var y = a.dec - b.dec
        return Math.sqrt(x * x + y * y)
    }

    function computePanels() {
        var tol = 0.2
        var panels = []
        for (var i = 0; i < candidatePaths.length; i++) {
            var p = candidatePaths[i]
            var c = candidateCoords[p]
            if (!c) continue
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
        }
        var significant = 0
        for (var k = 0; k < panels.length; k++) if (panels[k].n >= 3) significant++
        culling.detectedPanels = panels.length
        return { count: panels.length, significant: significant }
    }

    function setMosaicMode(enabled) {
        culling.mosaicMode = enabled
        if (targetName === "") return
        var single = {}
        try { single = JSON.parse(culling.singleFields || "{}") } catch (e) { single = {} }
        if (enabled) delete single[targetName]
        else single[targetName] = true
        culling.singleFields = JSON.stringify(single)
    }

    function refreshMosaic() {
        if (!culling.visible) return
        var single = {}
        try { single = JSON.parse(culling.singleFields || "{}") } catch (e) { single = {} }
        culling.mosaicMode = computePanels().significant >= 2 && !single[targetName]
    }

    property int reviewIndex: 0
    property var reviewFrames: filterReview(cullingService.batchResults, reviewMode)

    onReviewModeChanged: reviewIndex = 0

    function filterReview(results, mode) {
        if (mode === "") return []
        var want = mode === "rejected" ? "REJECT" : "BORDERLINE"
        var out = []
        for (var i = 0; i < results.length; i++) {
            if (results[i].classification === want) out.push({ gi: i, f: results[i] })
        }
        return out
    }

    function pct(n, total) { return total > 0 ? (100 * n / total).toFixed(1) + "%" : "0%" }

    property real stretchA: 0.1
    property real stretchP: 99.0
    property int  denoiseRadius: 0
    property real brightness: 0.0
    property real contrast:   1.0
    property real gamma:      1.0
    property real saturation: 1.0

    function imgSource(path) {
        if (!path || path === "") return ""
        return "image://fitsprovider/" + encodeURIComponent(path)
               + "?a=" + stretchA.toFixed(3) + "&p=" + stretchP.toFixed(2) + "&d=" + denoiseRadius
               + "&b=" + brightness.toFixed(3) + "&c=" + contrast.toFixed(3)
               + "&g=" + gamma.toFixed(3) + "&s=" + saturation.toFixed(3)
    }

    property string sensitivity: "balanced"
    property bool mStarcount:    true
    property bool mBrightness:   true
    property bool mFwhm:         true
    property bool mEccentricity: true
    property bool mNoise:        true

    // These mirror the app-wide Auto-Sort defaults so edits made here or in the
    // Preferences window stay in sync. The Binding keeps the local value tracking
    // appSettings even after the Culling screen assigns to it imperatively.
    Binding { target: culling; property: "sensitivity";  value: appSettings.cullSensitivity }
    Binding { target: culling; property: "mStarcount";   value: appSettings.cullStarCount }
    Binding { target: culling; property: "mBrightness";  value: appSettings.cullBrightness }
    Binding { target: culling; property: "mFwhm";        value: appSettings.cullFwhm }
    Binding { target: culling; property: "mEccentricity";value: appSettings.cullEcc }
    Binding { target: culling; property: "mNoise";       value: appSettings.cullNoise }

    onSensitivityChanged:  if (appSettings.cullSensitivity !== sensitivity) appSettings.cullSensitivity = sensitivity
    onMStarcountChanged:   if (appSettings.cullStarCount  !== mStarcount)   appSettings.cullStarCount  = mStarcount
    onMBrightnessChanged:  if (appSettings.cullBrightness !== mBrightness)  appSettings.cullBrightness = mBrightness
    onMFwhmChanged:        if (appSettings.cullFwhm       !== mFwhm)        appSettings.cullFwhm       = mFwhm
    onMEccentricityChanged:if (appSettings.cullEcc        !== mEccentricity)appSettings.cullEcc        = mEccentricity
    onMNoiseChanged:       if (appSettings.cullNoise      !== mNoise)       appSettings.cullNoise      = mNoise

    property bool hasApplied: false
    property bool applying: false
    property int  appliedCount: 0

    property int custStarOk:       15
    property int custStarReject:   30
    property int custBrightOk:     20
    property int custBrightReject: 30
    property int custFwhmOk:       25
    property int custFwhmReject:   35
    property int custEccOk:        25
    property int custEccReject:    40
    property int custNoiseOk:      30
    property int custNoiseReject:  50

    signal rejectionsApplied(var paths)
    signal unrejectionsApplied(var paths)

    function resetCycle() {
        resetTimer.stop()
        culling.reviewMode   = ""
        culling.reviewIndex  = 0
        culling.hasApplied   = false
        culling.appliedCount = 0
        cullingService.clearBatch()
        culling.step = 1
    }

    Timer {
        id: resetTimer
        interval: 1500
        repeat: false
        onTriggered: {
            if (culling.hasApplied && culling.step === 4)
                culling.resetCycle()
        }
    }

    Connections {
        target: cullingService
        function onBatchResultsChanged() { culling.hasApplied = false }
        function onBatchStopped() { if (culling.step === 3) culling.step = 2 }
    }

    Connections {
        target: organizer
        function onPhotosMarked(rejected, unrejected, cancelled) {
            if (!culling.applying) return
            culling.applying = false
            if (rejected.length > 0) culling.rejectionsApplied(rejected)
            if (unrejected.length > 0) culling.unrejectionsApplied(unrejected)
            if (cancelled || rejected.length + unrejected.length === 0) return
            culling.appliedCount = rejected.length
            culling.hasApplied = true
            resetTimer.restart()
        }
    }

    function pushCustomThresholds() {
        cullingService.setCustomThresholds({
            starOk: custStarOk, starReject: custStarReject,
            brightOk: custBrightOk, brightReject: custBrightReject,
            fwhmOk: custFwhmOk, fwhmReject: custFwhmReject,
            eccOk: custEccOk, eccReject: custEccReject,
            noiseOk: custNoiseOk, noiseReject: custNoiseReject
        })
    }

    function sensitivityLabel() {
        return ({
            "conservative": qsTr("Conservative"),
            "balanced":     qsTr("Balanced"),
            "aggressive":   qsTr("Aggressive"),
            "custom":       qsTr("Custom")
        })[sensitivity] || sensitivity
    }

    function enabledMetrics() {
        var m = []
        if (mStarcount)    m.push("starcount")
        if (mBrightness)   m.push("brightness")
        if (mFwhm)         m.push("fwhm")
        if (mEccentricity) m.push("eccentricity")
        if (mNoise)        m.push("noise")
        return m
    }

    readonly property color surface:      Theme.background
    readonly property color panel:         Theme.surface
    readonly property color card:          Theme.surfaceHigh
    readonly property color divider:       Theme.line
    readonly property color textPrimary:   Theme.text
    readonly property color textSecondary: Theme.textSoft
    readonly property color textMuted:     Theme.textSoft

    readonly property color accent:        Theme.accent
    readonly property color controlBlue:   Theme.accent

    readonly property color goodColor:     Theme.good
    readonly property color okColor:       Theme.caution
    readonly property color badColor:      Theme.problem
    readonly property color goodBg:        Theme.goodTint
    readonly property color okBg:          Theme.cautionTint
    readonly property color badBg:         Theme.problemTint
    readonly property color goodBorder:    Theme.good
    readonly property color okBorder:      Theme.caution
    readonly property color badBorder:     Theme.problem

    function metric(value, digits) {
        return value.toFixed(digits === undefined ? 2 : digits)
    }

    Rectangle { anchors.fill: parent; color: culling.surface }

    Rectangle {
        id: stepperBar
        anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
        height: 60
        color: culling.panel

        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: culling.divider }

        Row {
            anchors.centerIn: parent
            spacing: 0

            Repeater {
                model: [
                    { n: 1, label: qsTr("Control", "step: choose the comparison photo") },
                    { n: 2, label: qsTr("Analyze") },
                    { n: 3, label: qsTr("Review")  },
                    { n: 4, label: qsTr("Apply", "step")   }
                ]

                delegate: Row {
                    spacing: 0
                    required property var modelData

                    readonly property bool isActive: culling.reviewMode === "" && culling.step === modelData.n
                    readonly property bool isDone:   culling.step > modelData.n

                    Item {
                        width: Math.min(130, (stepperBar.width - 8) / 4 - (stepperBar.width < 640 ? 0 : 34)); height: 60

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: { culling.reviewMode = ""; culling.step = modelData.n }
                        }

                        Row {
                            anchors.centerIn: parent
                            spacing: stepperBar.width < 480 ? 4 : 8

                            Rectangle {
                                width: 26; height: 26; radius: 13
                                anchors.verticalCenter: parent.verticalCenter
                                color: isDone ? culling.goodColor
                                      : isActive ? culling.accent : "transparent"
                                border.width: isDone || isActive ? 0 : 1
                                border.color: culling.textMuted

                                Text {
                                    anchors.centerIn: parent
                                    text: isDone ? "✓" : modelData.n
                                    color: isDone || isActive ? Theme.accentInk : culling.textMuted
                                    font.pixelSize: 13; font.bold: true
                                }
                            }

                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: modelData.label
                                font.pixelSize: 14
                                font.bold: isActive
                                color: isActive ? culling.textPrimary
                                      : isDone ? culling.goodColor : culling.textSecondary
                            }
                        }
                    }

                    Rectangle {
                        visible: modelData.n < 4 && stepperBar.width >= 640
                        width: 34; height: 2
                        anchors.verticalCenter: parent.verticalCenter
                        color: isDone ? culling.goodColor : culling.divider
                    }
                }
            }
        }
    }

    Loader {
        anchors.top: stepperBar.bottom; anchors.bottom: parent.bottom
        anchors.left: parent.left; anchors.right: parent.right
        sourceComponent: culling.reviewMode !== "" ? reviewFrameScreen
                        : culling.step === 1 ? controlScreen
                        : culling.step === 2 ? analyzeScreen
                        : culling.step === 3 ? resultsScreen
                        : applyScreen
    }

    Component {
        id: controlScreen

        ScrollView {
            id: controlScroll
            clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            readonly property real previewH: Math.max(300, height - 320)

            Column {
                width: culling.width
                spacing: 16
                padding: 24

                Text {
                    text: qsTr("1. Select Control Image")
                    font.pixelSize: Theme.textL; font.weight: Font.DemiBold; color: culling.textPrimary
                }
                Text {
                    width: parent.width - 48
                    wrapMode: Text.WordWrap
                    color: culling.textSecondary; font.pixelSize: 13
                    text: qsTr("Choose a good frame to establish the quality baseline. Every compatible frame in your collection is later compared against this control image.")
                }

                Row {
                    spacing: 16
                    width: parent.width - 48

                    Rectangle {
                        width: (parent.width - 16) * 0.5
                        height: controlScroll.previewH
                        color: "#111111"
                        border.color: culling.divider; border.width: 1
                        radius: 6
                        clip: true

                        Image {
                            anchors.fill: parent
                            anchors.margins: 1
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                            cache: false
                            visible: cullingService.controlPath !== ""
                            source: culling.imgSource(cullingService.controlPath)
                        }

                        Column {
                            anchors.centerIn: parent
                            width: parent.width - 40
                            spacing: 10
                            visible: cullingService.controlPath === "" && !cullingService.recommending

                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: qsTr("No control image selected")
                                color: culling.textMuted; font.pixelSize: 13
                            }
                            Row {
                                anchors.horizontalCenter: parent.horizontalCenter
                                spacing: 8
                                Button {
                                    text: qsTr("Choose Control Image…")
                                    enabled: !cullingService.analyzing
                                    onClicked: {
                                        var path = cullingService.selectControlImage()
                                        if (path !== "") cullingService.analyzeControl(path)
                                    }
                                }
                                Button {
                                    text: qsTr("Recommend for Me")
                                    enabled: !cullingService.analyzing && !cullingService.recommending && culling.candidatePaths.length > 1
                                    onClicked: {
                                        if (culling.candidatePaths.length > 1)
                                            cullingService.recommendControlImage(culling.candidatePaths, culling.places)
                                    }
                                }
                            }
                            Text {
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                text: culling.candidatePaths.length > 1
                                      ? qsTr("Not sure which photo to use? Recommend looks at %1 matching photos (same object, filter and exposure) and picks a sharp, clean one.").arg(Math.min(culling.candidatePaths.length, cullingService.recommendLimit))
                                      : qsTr("Recommend compares frames matching the opened image. Open a frame from a set with more than one matching sub to enable it.")
                                color: Theme.textSoft; font.pixelSize: 12
                            }
                        }

                        Rectangle {
                            visible: cullingService.controlPath !== ""
                            anchors.left: parent.left; anchors.bottom: parent.bottom
                            anchors.margins: 6
                            width: fileTag.implicitWidth + 16; height: fileTag.implicitHeight + 10
                            color: "#000000cc"; radius: 4
                            Text {
                                id: fileTag
                                anchors.centerIn: parent
                                text: cullingService.controlPath.split("/").pop()
                                color: culling.textPrimary; font.pixelSize: 12
                            }
                        }

                        Column {
                            anchors.centerIn: parent
                            spacing: 10
                            visible: cullingService.analyzing
                            BusyIndicator { anchors.horizontalCenter: parent.horizontalCenter; width: 48; height: 48; running: cullingService.analyzing }
                            AppButton { anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("Stop"); onClicked: cullingService.cancel() }
                        }

                        Rectangle {
                            visible: cullingService.recommending
                            anchors.fill: parent; anchors.margins: 1
                            radius: 6
                            color: "#000000cc"

                            Column {
                                anchors.centerIn: parent
                                spacing: 10
                                BusyIndicator {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    running: cullingService.recommending
                                    width: 44; height: 44
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: qsTr("Analyzing frames to recommend a control…")
                                    color: culling.textPrimary; font.pixelSize: 13
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: cullingService.recommendDone + " / " + cullingService.recommendTotal
                                    color: culling.textSecondary; font.pixelSize: 13
                                }
                                AppButton {
                                    objectName: "stopRecommend"
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: qsTr("Stop")
                                    onClicked: cullingService.cancel()
                                }
                            }
                        }
                    }

                    Rectangle {
                        width: (parent.width - 16) * 0.5
                        height: controlScroll.previewH
                        color: culling.card
                        border.color: culling.divider; border.width: 1
                        radius: 6

                        Column {
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 8

                            Text {
                                text: qsTr("Control Image Metrics")
                                font.pixelSize: 14; font.bold: true; color: culling.textPrimary
                            }

                            Rectangle { width: parent.width; height: 1; color: culling.divider }

                            Repeater {
                                model: [
                                    { label: qsTr("Stars"),            value: cullingService.controlValid ? cullingService.controlStarCount : "—" },
                                    { label: qsTr("Usable stars"),     value: cullingService.controlValid ? cullingService.controlUsableStarCount : "—" },
                                    { label: qsTr("Median FWHM"),      value: cullingService.controlValid ? culling.metric(cullingService.controlFwhm) + " px" : "—" },
                                    { label: qsTr("Median star flux"), value: cullingService.controlValid ? culling.metric(cullingService.controlFlux, 1) + " ADU" : "—" },
                                    { label: qsTr("Eccentricity"),     value: cullingService.controlValid ? culling.metric(cullingService.controlEccentricity, 3) : "—" },
                                    { label: qsTr("Background noise"), value: cullingService.controlValid ? culling.metric(cullingService.controlBackgroundNoise, 1) + " ADU" : "—" }
                                ]
                                delegate: Row {
                                    width: parent.width
                                    height: 26
                                    required property var modelData
                                    Text {
                                        width: parent.width * 0.6
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: modelData.label
                                        color: culling.textSecondary; font.pixelSize: 13
                                    }
                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: modelData.value
                                        color: culling.textPrimary; font.pixelSize: 13; font.bold: true
                                    }
                                }
                            }
                        }
                    }
                }

                Text {
                    visible: cullingService.stoppedNote !== ""
                    width: parent.width - 48; wrapMode: Text.WordWrap
                    text: cullingService.stoppedNote
                    color: culling.okColor; font.pixelSize: 13
                }

                Rectangle {
                    visible: cullingService.controlWarning !== ""
                    width: parent.width - 48
                    height: warnRow.implicitHeight + 20
                    color: culling.okBg
                    border.color: culling.okBorder; border.width: 1
                    radius: 6

                    Text {
                        id: warnRow
                        anchors.fill: parent; anchors.margins: 10
                        wrapMode: Text.WordWrap
                        color: culling.okColor; font.pixelSize: 13
                        text: "⚠  " + cullingService.controlWarning
                    }
                }

                Rectangle {
                    visible: cullingService.controlValid
                    width: parent.width - 48
                    height: 58
                    color: culling.goodBg
                    border.color: culling.goodBorder; border.width: 1
                    radius: 6

                    Row {
                        anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 12

                        Rectangle {
                            width: 24; height: 24; radius: 12; color: culling.goodColor
                            anchors.verticalCenter: parent.verticalCenter
                            Text { anchors.centerIn: parent; text: "✓"; color: Theme.accentInk; font.pixelSize: 14; font.bold: true }
                        }
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 2
                            Text { text: cullingService.controlRecommended ? qsTr("Recommended Control") : qsTr("Control Quality: Good"); color: culling.goodColor; font.pixelSize: 14; font.bold: true }
                            Text { text: cullingService.controlRecommended ? qsTr("Meridian picked a sharp, clean photo from your folders.") : qsTr("Sufficient stars and good signal characteristics."); color: culling.textSecondary; font.pixelSize: 13 }
                        }
                    }
                }

                Row {
                    width: parent.width - 48
                    spacing: 8
                    Button {
                        id: chooseAnotherBtn
                        visible: cullingService.controlPath !== ""
                        text: qsTr("Choose Another…")
                        enabled: !cullingService.analyzing && !cullingService.recommending
                        onClicked: {
                            var p = cullingService.selectControlImage()
                            if (p !== "") cullingService.analyzeControl(p)
                        }
                    }
                    Button {
                        id: recAgainBtn
                        visible: cullingService.controlPath !== ""
                        text: qsTr("Recommend for Me")
                        enabled: !cullingService.analyzing && !cullingService.recommending && culling.candidatePaths.length > 1
                        onClicked: {
                            if (culling.candidatePaths.length > 1)
                                cullingService.recommendControlImage(culling.candidatePaths, culling.places)
                        }
                    }
                    Item {
                        width: Math.max(0, parent.width - nextBtn.width
                                 - (cullingService.controlPath !== "" ? chooseAnotherBtn.width + recAgainBtn.width + 24 : 8))
                        height: 1
                    }
                    Button {
                        id: nextBtn
                        text: qsTr("Use This Image →")
                        highlighted: true
                        enabled: cullingService.controlValid
                        onClicked: culling.step = 2
                    }
                }
            }
        }
    }

    Component {
        id: analyzeScreen

        ScrollView {
            clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            Column {
                width: culling.width
                spacing: 16
                padding: 24

                Text { text: qsTr("2. Analysis Settings"); font.pixelSize: Theme.textL; font.weight: Font.DemiBold; color: culling.textPrimary }
                Text {
                    width: parent.width - 48; wrapMode: Text.WordWrap
                    color: culling.textSecondary; font.pixelSize: 13
                    text: qsTr("Pick which metrics to weigh and how strict the culling should be, then analyze the compatible frames against your control image.")
                }

                Row {
                    spacing: 16
                    width: parent.width - 48

                    Rectangle {
                        width: (parent.width - 16) * 0.5
                        height: settingsCol.height + 32
                        color: culling.card; border.color: culling.divider; border.width: 1; radius: 6

                        Column {
                            id: settingsCol
                            anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
                            anchors.margins: 16
                            spacing: 10

                            Text { text: qsTr("Metrics to Analyze"); font.pixelSize: 14; font.bold: true; color: culling.textPrimary }

                            CheckBox { text: qsTr("Star Count");        checked: culling.mStarcount;    onToggled: culling.mStarcount = checked;    font.pixelSize: 13 }
                            CheckBox { text: qsTr("Star Brightness");   checked: culling.mBrightness;   onToggled: culling.mBrightness = checked;   font.pixelSize: 13 }
                            CheckBox { text: qsTr("FWHM");              checked: culling.mFwhm;         onToggled: culling.mFwhm = checked;         font.pixelSize: 13 }
                            CheckBox { text: qsTr("Star Eccentricity"); checked: culling.mEccentricity; onToggled: culling.mEccentricity = checked; font.pixelSize: 13 }
                            CheckBox { text: qsTr("Background Noise");  checked: culling.mNoise;        onToggled: culling.mNoise = checked;        font.pixelSize: 13 }

                            Rectangle { width: parent.width; height: 1; color: culling.divider; visible: culling.detectedPanels >= 2 }

                            CheckBox {
                                visible: culling.detectedPanels >= 2
                                text: qsTr("This is a mosaic: compare each photo with its neighbours")
                                checked: culling.mosaicMode
                                onToggled: culling.setMosaicMode(checked)
                                font.pixelSize: 13
                                ToolTip.visible: hovered
                                ToolTip.delay: 500
                                ToolTip.text: qsTr("Parts of a mosaic show different stars. Star count, brightness and noise are compared\nwith photos of the same part of the sky, sharpness and roundness with the control image.\nTurned off, good photos of parts with few stars are rejected.")
                            }

                            Rectangle { width: parent.width; height: 1; color: culling.divider }

                            Text { text: qsTr("Culling Sensitivity"); font.pixelSize: 14; font.bold: true; color: culling.textPrimary }

                            Column {
                                spacing: 4
                                RadioButton { text: qsTr("Conservative"); checked: culling.sensitivity === "conservative"; onToggled: if (checked) culling.sensitivity = "conservative"; font.pixelSize: 13 }
                                RadioButton { text: qsTr("Balanced");     checked: culling.sensitivity === "balanced";     onToggled: if (checked) culling.sensitivity = "balanced"; font.pixelSize: 13 }
                                RadioButton { text: qsTr("Aggressive");   checked: culling.sensitivity === "aggressive";   onToggled: if (checked) culling.sensitivity = "aggressive"; font.pixelSize: 13 }
                                RadioButton { text: qsTr("Custom");       checked: culling.sensitivity === "custom";       onToggled: if (checked) { culling.sensitivity = "custom"; culling.pushCustomThresholds() } font.pixelSize: 13 }
                            }
                            Text {
                                width: parent.width - 8; wrapMode: Text.WordWrap
                                text: culling.sensitivity === "conservative"
                                      ? qsTr("Conservative rejects only clearly bad frames — the fewest rejections.")
                                      : culling.sensitivity === "aggressive"
                                      ? qsTr("Aggressive rejects anything measurably below the control — the most rejections.")
                                      : culling.sensitivity === "custom"
                                      ? qsTr("Custom uses your own per-metric limits — edit them in the Thresholds panel.")
                                      : qsTr("Balanced trades a good mix of sensitivity and false positives.")
                                color: culling.textMuted; font.pixelSize: 12
                            }
                        }
                    }

                    Column {
                        width: (parent.width - 16) * 0.5
                        spacing: 16

                        Rectangle {
                            width: parent.width
                            height: profileCol.height + 32
                            color: culling.card; border.color: culling.divider; border.width: 1; radius: 6

                            Column {
                                id: profileCol
                                anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
                                anchors.margins: 16
                                spacing: 8

                                Text { text: qsTr("Control Profile"); font.pixelSize: 14; font.bold: true; color: culling.textPrimary }
                                Rectangle { width: parent.width; height: 1; color: culling.divider }

                                Repeater {
                                    model: [
                                        { label: qsTr("Stars"),            value: cullingService.controlValid ? cullingService.controlStarCount : "1,247" },
                                        { label: qsTr("Star Flux"),        value: cullingService.controlValid ? culling.metric(cullingService.controlFlux, 0) + " ADU" : "18,420 ADU" },
                                        { label: qsTr("FWHM"),             value: cullingService.controlValid ? culling.metric(cullingService.controlFwhm) + " px" : "2.31 px" },
                                        { label: qsTr("Eccentricity"),     value: cullingService.controlValid ? culling.metric(cullingService.controlEccentricity, 2) : "0.17" },
                                        { label: qsTr("Background Noise"), value: cullingService.controlValid ? culling.metric(cullingService.controlBackgroundNoise, 1) + " ADU" : "38.2 ADU" }
                                    ]
                                    delegate: Row {
                                        width: parent.width; height: 24
                                        required property var modelData
                                        Text { width: parent.width * 0.6; anchors.verticalCenter: parent.verticalCenter; text: modelData.label; color: culling.textSecondary; font.pixelSize: 13 }
                                        Text { anchors.verticalCenter: parent.verticalCenter; text: modelData.value; color: culling.textPrimary; font.pixelSize: 13; font.bold: true }
                                    }
                                }
                            }
                        }

                        Rectangle {
                            width: parent.width
                            height: threshCol.height + 32
                            color: culling.card; border.color: culling.divider; border.width: 1; radius: 6

                            Column {
                                id: threshCol
                                anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
                                anchors.margins: 16
                                spacing: 8

                                Text { text: qsTr("Thresholds (%1)").arg(culling.sensitivityLabel()); font.pixelSize: 14; font.bold: true; color: culling.textPrimary }
                                Rectangle { width: parent.width; height: 1; color: culling.divider }

                                Repeater {
                                    model: culling.sensitivity === "custom" ? [] : (language.current, cullingService.thresholdTable(culling.sensitivity))
                                    delegate: Row {
                                        width: parent.width; height: 22
                                        required property var modelData
                                        Text { width: parent.width * 0.4; anchors.verticalCenter: parent.verticalCenter; text: modelData.label; color: culling.textSecondary; font.pixelSize: 13 }
                                        Text { width: parent.width * 0.25; anchors.verticalCenter: parent.verticalCenter; text: modelData.value; color: culling.textPrimary; font.pixelSize: 13; font.bold: true }
                                        Text { anchors.verticalCenter: parent.verticalCenter; text: modelData.reject; color: culling.textMuted; font.pixelSize: 12 }
                                    }
                                }

                                Column {
                                    width: parent.width
                                    spacing: 6
                                    visible: culling.sensitivity === "custom"

                                    Text {
                                        width: parent.width; wrapMode: Text.WordWrap
                                        text: qsTr("Percent a frame may be worse than the control before it is borderline (OK ≤) or rejected (Reject >).")
                                        color: culling.textMuted; font.pixelSize: 12
                                    }

                                    Repeater {
                                        model: [
                                            { label: qsTr("Star Count"),      okKey: "custStarOk",   rejKey: "custStarReject" },
                                            { label: qsTr("Star Brightness"), okKey: "custBrightOk", rejKey: "custBrightReject" },
                                            { label: qsTr("FWHM"),            okKey: "custFwhmOk",   rejKey: "custFwhmReject" },
                                            { label: qsTr("Eccentricity"),    okKey: "custEccOk",    rejKey: "custEccReject" },
                                            { label: qsTr("Noise"),           okKey: "custNoiseOk",  rejKey: "custNoiseReject" }
                                        ]
                                        delegate: Row {
                                            width: parent.width; height: 32; spacing: 6
                                            required property var modelData
                                            Text { width: parent.width * 0.30; anchors.verticalCenter: parent.verticalCenter; text: modelData.label; color: culling.textSecondary; font.pixelSize: 13 }
                                            Text { anchors.verticalCenter: parent.verticalCenter; text: qsTr("OK ≤"); color: culling.textMuted; font.pixelSize: 12 }
                                            SpinBox {
                                                anchors.verticalCenter: parent.verticalCenter
                                                implicitWidth: 88; height: 28
                                                from: 0; to: 100
                                                value: culling[modelData.okKey]
                                                onValueModified: { culling[modelData.okKey] = value; culling.pushCustomThresholds() }
                                            }
                                            Text { anchors.verticalCenter: parent.verticalCenter; text: qsTr("% · Rej >"); color: culling.textMuted; font.pixelSize: 12 }
                                            SpinBox {
                                                anchors.verticalCenter: parent.verticalCenter
                                                implicitWidth: 88; height: 28
                                                from: 0; to: 200
                                                value: culling[modelData.rejKey]
                                                onValueModified: { culling[modelData.rejKey] = value; culling.pushCustomThresholds() }
                                            }
                                            Text { anchors.verticalCenter: parent.verticalCenter; text: "%"; color: culling.textMuted; font.pixelSize: 12 }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                Text {
                    visible: cullingService.stoppedNote !== ""
                    width: parent.width - 48; wrapMode: Text.WordWrap
                    text: cullingService.stoppedNote
                    color: culling.okColor; font.pixelSize: 13
                }

                Row {
                    width: parent.width - 48
                    Text {
                        id: foundText
                        anchors.verticalCenter: parent.verticalCenter
                        text: culling.enabledMetrics().length > 0 ? qsTr("%1 compatible frames found").arg(culling.candidatePaths.length)
                                                                 : qsTr("Turn on at least one check above.")
                        color: culling.textSecondary; font.pixelSize: 13
                    }
                    Item { width: Math.max(0, parent.width - analyzeBtn.width - foundText.width); height: 1 }
                    Button {
                        id: analyzeBtn
                        text: qsTr("Analyze Frames →")
                        highlighted: true
                        enabled: cullingService.controlValid && culling.candidatePaths.length > 0 && !cullingService.batchAnalyzing
                                 && culling.enabledMetrics().length > 0
                        onClicked: {
                            culling.hasApplied = false
                            cullingService.rejectUnclear = false
                            if (culling.sensitivity === "custom") culling.pushCustomThresholds()
                            cullingService.analyzeBatch(culling.candidatePaths, culling.sensitivity, culling.enabledMetrics(), culling.places)
                            culling.step = 3
                        }
                    }
                }
            }
        }
    }

    Component {
        id: resultsScreen

        ScrollView {
            clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            readonly property int total: cullingService.passCount + cullingService.borderlineCount
                                         + cullingService.rejectCount + cullingService.insufficientCount

            Column {
                width: culling.width
                spacing: 16
                padding: 24

                Text { text: qsTr("3. Frame Culling Results"); font.pixelSize: Theme.textL; font.weight: Font.DemiBold; color: culling.textPrimary }

                Rectangle {
                    visible: cullingService.batchAnalyzing
                    width: parent.width - 48
                    height: 150
                    color: culling.card; border.color: culling.divider; border.width: 1; radius: 6
                    Column {
                        anchors.centerIn: parent; spacing: 10
                        BusyIndicator { anchors.horizontalCenter: parent.horizontalCenter; running: cullingService.batchAnalyzing; width: 40; height: 40 }
                        Text { anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("Analyzing %1 / %2 frames…").arg(cullingService.batchDone).arg(cullingService.batchTotal); color: culling.textSecondary; font.pixelSize: 13 }
                        AppButton { objectName: "stopAnalysis"; anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("Stop"); onClicked: cullingService.cancel() }
                    }
                }

                Column {
                    visible: !cullingService.batchAnalyzing && total === 0
                    width: parent.width - 48
                    spacing: 10
                    Text { text: qsTr("No analysis yet."); color: culling.textSecondary; font.pixelSize: 14 }
                    Text { width: parent.width; wrapMode: Text.WordWrap; text: qsTr("Go back to Analyze and run the batch analyzer to classify the compatible frames against your control image."); color: culling.textMuted; font.pixelSize: 13 }
                    Button { text: qsTr("← Back to Analyze"); onClicked: culling.step = 2 }
                }

                Row {
                    visible: !cullingService.batchAnalyzing && total > 0
                    width: parent.width - 48
                    spacing: 14

                    Repeater {
                        model: [
                            { label: qsTr("Pass", "photos good enough to keep"),       count: cullingService.passCount,       fg: culling.goodColor, bg: culling.goodBg, bd: culling.goodBorder, glyph: "✓" },
                            { label: qsTr("Borderline"), count: cullingService.borderlineCount, fg: culling.okColor,   bg: culling.okBg,   bd: culling.okBorder,   glyph: "⚠" },
                            { label: qsTr("Reject"),     count: cullingService.rejectCount,     fg: culling.badColor,  bg: culling.badBg,  bd: culling.badBorder,  glyph: "✕" }
                        ]
                        delegate: Rectangle {
                            required property var modelData
                            width: (culling.width - 48 - 28) / 3
                            height: 92
                            color: modelData.bg; border.color: modelData.bd; border.width: 1; radius: 8

                            Column {
                                anchors.left: parent.left; anchors.leftMargin: 16
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 2
                                Row {
                                    spacing: 8
                                    Text { text: modelData.glyph; color: modelData.fg; font.pixelSize: Theme.textL; font.weight: Font.DemiBold }
                                    Text { text: modelData.count; color: culling.textPrimary; font.pixelSize: 30; font.bold: true }
                                }
                                Text { text: modelData.label + "  ·  " + culling.pct(modelData.count, total); color: modelData.fg; font.pixelSize: 13; font.bold: true }
                            }
                        }
                    }
                }

                Text {
                    visible: !cullingService.batchAnalyzing && cullingService.insufficientCount > cullingService.unreadableCount
                    width: parent.width - 48; wrapMode: Text.WordWrap
                    text: qsTr("%1 frame(s) had too few usable stars (insufficient data) and were left unclassified.").arg(cullingService.insufficientCount - cullingService.unreadableCount)
                    color: culling.textMuted; font.pixelSize: 13
                }

                Text {
                    visible: !cullingService.batchAnalyzing && cullingService.unreadableCount > 0
                    width: parent.width - 48; wrapMode: Text.WordWrap
                    text: (cullingService.unreadableCount === 1 ? qsTr("%1 photo could not be read. The file may be damaged.")
                                                                : qsTr("%1 photos could not be read. The files may be damaged.")).arg(cullingService.unreadableCount)
                    color: culling.textMuted; font.pixelSize: 13
                }

                Text {
                    visible: !cullingService.batchAnalyzing && cullingService.keptForGapsCount > 0
                    width: parent.width - 48; wrapMode: Text.WordWrap
                    text: (cullingService.keptForGapsCount === 1
                           ? qsTr("%1 weak photo is kept as borderline, because without it too little would be left of its part of the mosaic.")
                           : qsTr("%1 weak photos are kept as borderline, because without them too little would be left of their part of the mosaic.")).arg(cullingService.keptForGapsCount)
                    color: culling.textMuted; font.pixelSize: 13
                }

                CheckBox {
                    visible: !cullingService.batchAnalyzing && cullingService.insufficientCount > 0
                    text: qsTr("Reject these photos too")
                    checked: cullingService.rejectUnclear
                    onToggled: cullingService.rejectUnclear = checked
                }

                Rectangle {
                    visible: !cullingService.batchAnalyzing && cullingService.rejectionReasons.length > 0
                    width: parent.width - 48
                    height: reasonsCol.height + 32
                    color: culling.card; border.color: culling.divider; border.width: 1; radius: 6

                    Column {
                        id: reasonsCol
                        anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
                        anchors.margins: 16
                        spacing: 8

                        Text { text: qsTr("Rejection Reasons"); font.pixelSize: 14; font.bold: true; color: culling.textPrimary }

                        Repeater {
                            model: cullingService.rejectionReasons
                            delegate: Row {
                                width: parent.width; height: 22; spacing: 10
                                required property var modelData
                                Text { width: parent.width * 0.35; anchors.verticalCenter: parent.verticalCenter; text: modelData.label; color: culling.textSecondary; font.pixelSize: 13 }
                                Item {
                                    width: parent.width * 0.5; height: 10
                                    anchors.verticalCenter: parent.verticalCenter
                                    Rectangle {
                                        anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
                                        width: parent.width * (modelData.count / Math.max(1, cullingService.rejectionReasons[0].count))
                                        height: 10; radius: 5; color: culling.badColor
                                    }
                                }
                                Text { anchors.verticalCenter: parent.verticalCenter; text: modelData.count; color: culling.textPrimary; font.pixelSize: 13; font.bold: true }
                            }
                        }
                    }
                }

                Row {
                    visible: !cullingService.batchAnalyzing && total > 0
                    width: parent.width - 48
                    spacing: 10
                    Button { id: revRejBtn; text: qsTr("Review Rejected (%1)").arg(cullingService.rejectCount); enabled: cullingService.rejectCount > 0; onClicked: culling.reviewMode = "rejected" }
                    Button { id: revBorBtn; text: qsTr("Review Borderline (%1)").arg(cullingService.borderlineCount); enabled: cullingService.borderlineCount > 0; onClicked: culling.reviewMode = "borderline" }
                    Item { width: Math.max(0, parent.width - revRejBtn.width - revBorBtn.width - contBtn.width - 30); height: 1 }
                    Button {
                        id: contBtn
                        text: qsTr("Continue to Apply →")
                        highlighted: true
                        onClicked: culling.step = 4
                    }
                }
            }
        }
    }

    Component {
        id: reviewFrameScreen

        ScrollView {
            id: reviewScroll
            clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            readonly property real previewH: Math.max(300, height - 160)
            readonly property bool isReject: culling.reviewMode === "rejected"
            readonly property int frameCount: culling.reviewFrames.length
            readonly property var entry: (frameCount > 0 && culling.reviewIndex < frameCount) ? culling.reviewFrames[culling.reviewIndex] : null
            readonly property var frame: entry ? entry.f : null
            readonly property string decision: frame ? frame.decision : "auto"

            Column {
                width: culling.width
                spacing: 16
                padding: 24

                Row {
                    width: parent.width - 48
                    Text {
                        id: revTitle
                        anchors.verticalCenter: parent.verticalCenter
                        text: (isReject ? qsTr("Review Rejected Frames") : qsTr("Review Borderline Frames"))
                              + (frameCount > 0 ? "    " + (culling.reviewIndex + 1) + " / " + frameCount : "")
                        font.pixelSize: Theme.textL; font.weight: Font.DemiBold; color: culling.textPrimary
                    }
                    Item { width: Math.max(0, parent.width - revTitle.width - backBtn.width); height: 1 }
                    Button { id: backBtn; text: qsTr("← Back to Results"); onClicked: culling.reviewMode = "" }
                }

                Text {
                    visible: frameCount === 0
                    width: parent.width - 48
                    text: qsTr("No frames in this category.")
                    color: culling.textSecondary; font.pixelSize: 13
                }

                Row {
                    visible: frameCount > 0
                    width: parent.width - 48
                    spacing: 16

                    Rectangle {
                        width: (parent.width - 16) * 0.55
                        height: reviewScroll.previewH
                        color: "#111111"; border.color: culling.divider; border.width: 1; radius: 6
                        clip: true

                        Image {
                            anchors.fill: parent; anchors.margins: 1
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true; cache: false
                            source: frame ? culling.imgSource(frame.path) : ""
                        }

                        Rectangle {
                            anchors.left: parent.left; anchors.bottom: parent.bottom; anchors.margins: 6
                            width: nameTag.implicitWidth + 16; height: nameTag.implicitHeight + 10
                            color: "#000000cc"; radius: 4
                            Text { id: nameTag; anchors.centerIn: parent; text: frame ? frame.file : ""; color: culling.textPrimary; font.pixelSize: 12 }
                        }
                    }

                    Rectangle {
                        width: (parent.width - 16) * 0.45
                        height: reviewScroll.previewH
                        color: culling.card; border.color: culling.divider; border.width: 1; radius: 6

                        Column {
                            anchors.fill: parent; anchors.margins: 16
                            spacing: 10

                            Row {
                                spacing: 8
                                Rectangle {
                                    width: badge.implicitWidth + 20; height: badge.implicitHeight + 10; radius: 4
                                    color: isReject ? culling.badBg : culling.okBg
                                    border.color: isReject ? culling.badBorder : culling.okBorder; border.width: 1
                                    Text {
                                        id: badge
                                        anchors.centerIn: parent
                                        text: (isReject ? qsTr("✕  REJECT") : qsTr("⚠  BORDERLINE"))
                                        color: isReject ? culling.badColor : culling.okColor
                                        font.pixelSize: 13; font.bold: true
                                    }
                                }
                                Rectangle {
                                    visible: decision !== "auto"
                                    width: ovr.implicitWidth + 20; height: ovr.implicitHeight + 10; radius: 4
                                    color: Theme.accentTint; border.color: Theme.accent; border.width: 1
                                    Text { id: ovr; anchors.centerIn: parent; text: decision === "keep" ? qsTr("◆ Kept") : qsTr("◆ Rejected"); color: Theme.accent; font.pixelSize: 13; font.bold: true }
                                }
                            }

                            Text { text: qsTr("Frame Analysis"); font.pixelSize: 13; font.bold: true; color: culling.textPrimary }

                            Repeater {
                                model: frame ? frame.metrics : []
                                delegate: Row {
                                    width: parent.width; height: 26; spacing: 8
                                    required property var modelData
                                    readonly property color sc: modelData.status === "bad" ? culling.badColor
                                                               : modelData.status === "ok" ? culling.okColor : culling.goodColor
                                    Text { width: parent.width * 0.34; anchors.verticalCenter: parent.verticalCenter; text: modelData.key; color: culling.textSecondary; font.pixelSize: 13 }
                                    Item {
                                        width: parent.width * 0.36; height: 8
                                        anchors.verticalCenter: parent.verticalCenter
                                        Rectangle {
                                            anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
                                            width: parent.width * Math.min(1, Math.abs(modelData.delta) / 70)
                                            height: 8; radius: 4; color: sc
                                        }
                                    }
                                    Text { width: 44; anchors.verticalCenter: parent.verticalCenter; text: (modelData.delta > 0 ? "+" : "") + modelData.delta + "%"; color: sc; font.pixelSize: 13; font.bold: true }
                                    Text { anchors.verticalCenter: parent.verticalCenter; text: modelData.status === "good" ? "✓" : (modelData.status === "ok" ? "⚠" : "✕"); color: sc; font.pixelSize: 13; font.bold: true }
                                }
                            }
                        }
                    }
                }

                Item {
                    visible: frameCount > 0
                    width: parent.width - 48
                    height: keepRow.height

                    Row {
                        id: keepRow
                        anchors.left: parent.left
                        spacing: 10
                        Button {
                            text: qsTr("✓ Keep")
                            highlighted: decision === "keep"
                            onClicked: if (entry) cullingService.setFrameDecision(entry.gi, "keep")
                        }
                        Button {
                            text: qsTr("✕ Reject")
                            highlighted: decision === "reject"
                            onClicked: if (entry) cullingService.setFrameDecision(entry.gi, "reject")
                        }
                    }

                    Row {
                        anchors.left: parent.left
                        anchors.leftMargin: (parent.width - 16) * 0.55 + 16
                        anchors.verticalCenter: keepRow.verticalCenter
                        spacing: 10
                        Button { text: qsTr("‹ Previous"); enabled: culling.reviewIndex > 0; onClicked: culling.reviewIndex = Math.max(0, culling.reviewIndex - 1) }
                        Button { text: qsTr("Next ›"); enabled: culling.reviewIndex < frameCount - 1; onClicked: culling.reviewIndex = Math.min(frameCount - 1, culling.reviewIndex + 1) }
                        Button { text: qsTr("Finish Review"); highlighted: true; onClicked: culling.reviewMode = "" }
                    }
                }
            }
        }
    }

    Component {
        id: applyScreen

        Item {
            Column {
                anchors.centerIn: parent
                width: Math.min(460, culling.width - 48)
                spacing: 16

                Rectangle {
                    width: parent.width; height: 92
                    color: culling.hasApplied ? culling.goodBg : culling.badBg
                    border.color: culling.hasApplied ? culling.goodBorder : culling.badBorder; border.width: 1; radius: 8
                    Column {
                        anchors.centerIn: parent; spacing: 4
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: culling.hasApplied ? qsTr("✓  Rejections Applied") : qsTr("4. Apply Rejections")
                            color: culling.hasApplied ? culling.goodColor : culling.textPrimary
                            font.pixelSize: 18; font.bold: true
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: culling.hasApplied
                                  ? qsTr("%1 frame(s) marked rejected via .mrj sidecars").arg(culling.appliedCount)
                                  : qsTr("%1 frames marked for rejection").arg(cullingService.rejectionCount)
                            color: culling.hasApplied ? culling.textSecondary : culling.badColor
                            font.pixelSize: 13
                        }
                    }
                }

                Text {
                    width: parent.width; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter
                    color: culling.textSecondary; font.pixelSize: 13
                    text: culling.hasApplied
                          ? qsTr("The rejected frames now carry .mrj sidecars, so they show as rejected in the Photo viewer and All files, and stay rejected on the next scan. Move them out of the way with Move rejected in the Photo viewer whenever you like.")
                          : qsTr("Apply writes the approved rejection set (auto-rejections, minus any you kept, plus any you rejected by hand) through the same .mrj sidecar mechanism used in the Photo viewer. Nothing is rejected without this confirmation.")
                }

                Button {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: culling.hasApplied ? qsTr("Applied") : qsTr("Apply %1 Rejections").arg(cullingService.rejectionCount)
                    highlighted: true
                    enabled: !culling.hasApplied
                             && !organizer.running && (cullingService.rejectionCount > 0 || cullingService.unrejectionPaths().length > 0)
                    onClicked: {
                        var rej = cullingService.rejectionPaths()
                        var unrej = cullingService.unrejectionPaths()
                        culling.applying = true
                        organizer.markPhotos(rej, unrej)
                    }
                }
            }
        }
    }
}
