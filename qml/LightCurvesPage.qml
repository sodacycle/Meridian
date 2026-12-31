import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Controls.Basic as Basic
import Meridian

AppPage {
    id: page

    required property var shell

    readonly property var  stars: lightCurves.stars
    property string star: ""
    property string night: ""
    readonly property var  chosen: {
        for (var i = 0; i < stars.length; i++) if (stars[i].key === star) return stars[i]
        return null
    }
    readonly property var  nights: chosen ? lightCurves.nights(star) : []
    readonly property bool several: nights.length > 1
    readonly property var  nightColors: [Theme.accent, "#7db8f0", "#8fd6a4", "#e39ad0", "#c9b6ff", "#f0907a", "#7fd6d2", "#d8d27a"]

    function settle() {
        if (stars.length === 0) { star = ""; night = ""; return }
        if (!chosen) { star = stars[0].key; night = "" }
        if (night !== "" && !nights.some(function(one) { return one.date === night })) night = ""
    }
    function choose(key) {
        if (key === star) return
        star = key
        night = ""
    }
    onStarsChanged: settle()
    Component.onCompleted: settle()

    readonly property bool low: innerHeight < 560
    readonly property bool advanced: appSettings.advanced
    property int  view: 0
    property int  minutes: 5
    property bool errorBars: false
    property bool hideWeak: false
    property int  signalLimit: 10
    property real errorLimit: 0.1
    property string note: ""
    readonly property int shownView: advanced ? view : 0

    function applyLimits() { lightCurves.setLimits(advanced ? signalLimit : 10, advanced ? errorLimit : 0.1) }
    onAdvancedChanged: applyLimits()
    onSignalLimitChanged: applyLimits()
    onErrorLimitChanged: applyLimits()
    onStarChanged: note = ""
    onNightChanged: note = ""
    onViewChanged: note = ""

    title: qsTr("Light curves")
    subtitle: qsTr("How the brightness of the stars you measured changed")

    area: Item {
        anchors.fill: parent

        EmptyState {
            anchors.fill: parent
            visible: !lightCurves.hasStars
            glyph: "curve"
            title: lightCurves.reading ? qsTr("Reading your measurements…") : qsTr("Your star measurements will appear here")
            body: qsTr("In the Seestar app, open Stargazing and switch to Photometry. Choose a star that changes, press Start Logging and let it run for an hour or more. Then copy your photos as usual: the measurements come along.")
            note: qsTr("Tip: turn on saving single photos in the Seestar app first. Then the star can be measured again later.")
            AppButton {
                objectName: "curvesCopy"
                text: qsTr("Copy and sort photos")
                tip: qsTr("Goes to three short questions. Nothing is copied or moved until you press the button there.")
                primary: true
                onClicked: page.shell.go("ready")
            }
        }

        RowLayout {
            anchors.fill: parent
            visible: lightCurves.hasStars
            spacing: Theme.spaceM

            ListView {
                id: list
                objectName: "curveStars"
                Layout.preferredWidth: page.innerWidth < 720 ? 184 : 248
                Layout.fillHeight: true
                clip: true
                spacing: Theme.spaceS
                activeFocusOnTab: true
                boundsBehavior: Flickable.StopAtBounds
                topMargin: 3
                bottomMargin: 3
                model: page.stars
                currentIndex: page.stars.findIndex(function(one) { return one.key === page.star })
                ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }
                Accessible.role: Accessible.List
                Accessible.name: qsTr("Stars you measured")
                Keys.onUpPressed: if (currentIndex > 0) page.choose(page.stars[currentIndex - 1].key)
                Keys.onDownPressed: if (currentIndex + 1 < count) page.choose(page.stars[currentIndex + 1].key)

                delegate: AppCard {
                    id: card
                    required property int index
                    required property var modelData
                    readonly property string tip: qsTr("Shows how the brightness of this star changed.")
                    readonly property string nightText: (modelData.nights === 1 ? qsTr("%1 night, last on %2") : qsTr("%1 nights, last on %2")).arg(modelData.nights).arg(modelData.last)
                    objectName: "curveStar-" + index
                    x: 3
                    width: list.width - 14
                    height: 68 + cardWords.height
                    selected: page.star === modelData.key
                    hovered: over.containsMouse
                    focused: list.activeFocus && selected
                    Accessible.role: Accessible.ListItem
                    Accessible.name: modelData.name + ", " + nightText
                    Accessible.description: tip
                    Accessible.selected: selected
                    Accessible.onPressAction: page.choose(modelData.key)

                    LightCurveView {
                        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 8 }
                        height: 50
                        compact: true
                        curves: lightCurves
                        star: card.modelData.key
                        nightColors: page.nightColors
                    }
                    Column {
                        id: cardWords
                        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 10; leftMargin: 12 }
                        AppText {
                            width: parent.width
                            text: card.modelData.name
                            font.weight: Font.DemiBold
                            wrapMode: Text.NoWrap
                            elide: Text.ElideRight
                        }
                        AppText {
                            width: parent.width
                            text: card.nightText
                            soft: true
                            font.pixelSize: Theme.textS
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                    }
                    MouseArea {
                        id: over
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: { list.forceActiveFocus(); page.choose(card.modelData.key) }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: Theme.spaceS

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spaceM
                    Text {
                        Layout.fillWidth: true
                        text: page.chosen ? page.chosen.name : ""
                        textFormat: Text.PlainText
                        color: Theme.text
                        font.pixelSize: Theme.textL
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                    ComboBox {
                        id: nightChoice
                        objectName: "curveNight"
                        readonly property string tip: qsTr("Shows all nights beside each other, or one night on its own.")
                        visible: page.several
                        implicitWidth: 190
                        model: [qsTr("All nights")].concat(page.nights.map(function(one) { return one.text }))
                        readonly property int wanted: 1 + page.nights.findIndex(function(one) { return one.date === page.night })
                        onWantedChanged: currentIndex = wanted
                        onModelChanged: Qt.callLater(function() { nightChoice.currentIndex = nightChoice.wanted })
                        Component.onCompleted: currentIndex = wanted
                        Accessible.name: qsTr("Night")
                        Accessible.description: tip
                        onActivated: function(row) { page.night = row === 0 ? "" : page.nights[row - 1].date }
                    }
                }

                Flow {
                    Layout.fillWidth: true
                    visible: page.advanced
                    spacing: Theme.spaceS
                    ComboBox {
                        objectName: "curveView"
                        readonly property string tip: qsTr("Shows the graph, the numbers, or how far the star moved on the photos. A jump there can explain a jump in brightness.")
                        implicitWidth: 170
                        implicitHeight: 34
                        model: [qsTr("Graph"), qsTr("Table"), qsTr("Movement")]
                        Component.onCompleted: currentIndex = page.view
                        onModelChanged: Qt.callLater(function() { currentIndex = page.view })
                        Accessible.name: qsTr("What to show")
                        Accessible.description: tip
                        onActivated: function(row) { page.view = row }
                    }
                    AppButton {
                        id: adjust
                        objectName: "curveAdjust"
                        implicitHeight: 34
                        text: qsTr("Adjust")
                        tip: qsTr("Averages, error bars, and which measurements count as less reliable.")
                        onClicked: options.opened ? options.close() : options.open()
                    }
                    AppButton {
                        id: keep
                        objectName: "curveSave"
                        implicitHeight: 34
                        text: qsTr("Save…")
                        tip: qsTr("Saves the graph as a picture, or the numbers for another program.")
                        onClicked: saving.popup(keep, 0, keep.height + 4)
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 150
                    visible: page.shownView === 1
                    radius: Theme.radiusM
                    color: Theme.surface
                    border.color: Theme.line
                    FontMetrics {
                        id: letters
                        font.pixelSize: Theme.textS
                    }
                    Row {
                        id: heads
                        readonly property var titles: [qsTr("Date"), qsTr("Time"), qsTr("Magnitude"), qsTr("Error"), qsTr("Signal")]
                        x: Theme.spaceM
                        y: Theme.spaceS
                        height: 24
                        Repeater {
                            model: heads.titles
                            AppText {
                                required property string modelData
                                required property int index
                                width: table.cells[index]
                                text: modelData
                                soft: true
                                font.pixelSize: Theme.textS
                                wrapMode: Text.NoWrap
                                elide: Text.ElideRight
                            }
                        }
                    }
                    ListView {
                        id: table
                        objectName: "curveTable"
                        readonly property string tip: qsTr("Every measurement, one below the other. A circle marks the less reliable ones.")
                        Accessible.description: tip
                        readonly property var cells: {
                            const room = width - 14, parts = [0.27, 0.19, 0.22, 0.16, 0.16]
                            const one = count > 0 && version >= 0 ? lightCurves.row(page.star, page.night, 0) : ({})
                            const first = [one.date, one.time, "\u25cb " + (one.magnitude || ""), one.error, one.signal]
                            const least = heads.titles.map(function(title, i) { return Math.ceil(Math.max(letters.advanceWidth(title), letters.advanceWidth(String(first[i] || "")))) + 6 })
                            const wide = parts.map(function(part, i) { return Math.max(part * room, least[i]) })
                            const sum = function(list) { return list.reduce(function(a, b) { return a + b }, 0) }
                            const over = sum(wide) - room, spare = sum(wide) - sum(least)
                            return over <= 0 || spare <= 0 ? wide : wide.map(function(cell, i) { return cell - Math.min(1, over / spare) * (cell - least[i]) })
                        }
                        property int version: 0
                        anchors { left: parent.left; right: parent.right; top: heads.bottom; bottom: parent.bottom; leftMargin: Theme.spaceM; rightMargin: 4; bottomMargin: Theme.spaceS }
                        clip: true
                        activeFocusOnTab: true
                        boundsBehavior: Flickable.StopAtBounds
                        model: page.shownView === 1 && page.stars.length > 0 ? lightCurves.pointCount(page.star, page.night) : 0
                        ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }
                        Accessible.role: Accessible.Table
                        Accessible.name: qsTr("Table of the measurements")
                        Keys.onUpPressed: contentY = Math.max(0, contentY - 24)
                        Keys.onDownPressed: contentY = Math.min(Math.max(0, contentHeight - height), contentY + 24)
                        Keys.onPressed: function(event) {
                            if (event.key === Qt.Key_PageDown) contentY = Math.min(Math.max(0, contentHeight - height), contentY + height - 24)
                            else if (event.key === Qt.Key_PageUp) contentY = Math.max(0, contentY - height + 24)
                            else if (event.key === Qt.Key_Home) contentY = 0
                            else if (event.key === Qt.Key_End) contentY = Math.max(0, contentHeight - height)
                            else return
                            event.accepted = true
                        }
                        delegate: Row {
                            id: line
                            required property int index
                            readonly property var one: page.stars.length > 0 && table.version >= 0 ? lightCurves.row(page.star, page.night, index) : ({})
                            height: 24
                            Repeater {
                                model: [line.one.date, line.one.time, (line.one.weak ? "\u25cb " : "") + line.one.magnitude, line.one.error, line.one.signal]
                                AppText {
                                    required property var modelData
                                    required property int index
                                    width: table.cells[index]
                                    height: 24
                                    text: modelData === undefined ? "" : modelData
                                    soft: line.one.weak === true
                                    font.pixelSize: Theme.textS
                                    wrapMode: Text.NoWrap
                                    elide: Text.ElideRight
                                }
                            }
                        }
                        Connections {
                            target: lightCurves
                            function onChanged() { table.version++ }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 150
                    visible: page.shownView !== 1
                    radius: Theme.radiusM
                    color: Theme.surface
                    border.color: Theme.line

                    AppText {
                        id: up
                        anchors { left: parent.left; top: parent.top; leftMargin: Theme.spaceM; topMargin: Theme.spaceS }
                        text: page.shownView === 2 ? qsTr("Pixels away from its usual place") : "\u2191 " + qsTr("brighter")
                        soft: true
                        font.pixelSize: Theme.textS
                    }
                    AppText {
                        anchors { right: parent.right; top: parent.top; rightMargin: Theme.spaceM; topMargin: Theme.spaceS }
                        visible: weak > 0 && !graph.hideWeak && page.shownView !== 2
                        readonly property int weak: page.chosen ? lightCurves.weakPoints(page.star, page.night) : 0
                        text: "\u25cb " + qsTr("less reliable")
                        soft: true
                        font.pixelSize: Theme.textS
                    }
                    LightCurveView {
                        id: graph
                        objectName: "curveGraph"
                        readonly property string tip: ""
                        anchors { left: parent.left; right: parent.right; top: up.bottom; bottom: parent.bottom; margins: Theme.spaceS; topMargin: 2 }
                        curves: lightCurves
                        star: page.star
                        night: page.night
                        minutes: page.advanced ? page.minutes : 5
                        errorBars: page.advanced && page.errorBars
                        hideWeak: page.advanced && page.hideWeak
                        position: page.shownView === 2
                        textSize: Theme.textS
                        ink: Theme.textSoft
                        lines: Theme.line
                        nightColors: page.nightColors
                        Accessible.role: Accessible.Graphic
                        Accessible.name: qsTr("Graph of the brightness")
                        Accessible.description: sentence.text
                        MouseArea {
                            anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.NoButton
                            onPositionChanged: function(mouse) { graph.pointAt(mouse.x, mouse.y) }
                            onExited: graph.pointAway()
                        }
                        Rectangle {
                            visible: graph.pointed.time !== undefined
                            x: visible ? graph.pointed.x - 6 : 0
                            y: visible ? graph.pointed.y - 6 : 0
                            width: 12
                            height: 12
                            radius: 6
                            color: "transparent"
                            border.width: 2
                            border.color: Theme.text
                        }
                        Rectangle {
                            objectName: "curvePointed"
                            visible: graph.pointed.time !== undefined
                            width: about.implicitWidth + 2 * Theme.spaceS
                            height: about.implicitHeight + Theme.spaceS
                            x: visible ? Math.max(0, Math.min(graph.width - width, graph.pointed.x - width / 2)) : 0
                            y: visible ? (graph.pointed.y > height + 14 ? graph.pointed.y - height - 12 : graph.pointed.y + 14) : 0
                            radius: Theme.radiusS
                            color: Theme.surfaceTop
                            border.color: Theme.lineStrong
                            AppText {
                                id: about
                                anchors.centerIn: parent
                                wrapMode: Text.NoWrap
                                font.pixelSize: Theme.textS
                                text: {
                                    var point = graph.pointed
                                    if (point.time === undefined) return ""
                                    if (point.position) return qsTr("%1, %2 pixels away").arg(point.time).arg(point.magnitude)
                                    var lines = [point.error === "" ? qsTr("%1, magnitude %2").arg(point.time).arg(point.magnitude)
                                                                    : qsTr("%1, magnitude %2 ± %3").arg(point.time).arg(point.magnitude).arg(point.error)]
                                    if (point.weak === "signal") lines.push(qsTr("Less reliable: the star was hard to see."))
                                    else if (point.weak === "error") lines.push(qsTr("Less reliable: large measuring error."))
                                    else if (point.weak === "unknown") lines.push(qsTr("Less reliable: no measuring error was saved."))
                                    return lines.join("\n")
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    objectName: "curveSentence"
                    Layout.fillWidth: true
                    implicitHeight: words.implicitHeight + 2 * (page.low ? Theme.spaceS : Theme.spaceM)
                    radius: Theme.radiusM
                    color: Theme.surface
                    border.color: Theme.line
                    Column {
                        id: words
                        anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: Theme.spaceM }
                        spacing: Theme.spaceXs
                        AppText {
                            id: sentence
                            width: parent.width
                            text: page.chosen ? lightCurves.summary(page.star, page.night) : ""
                            font.pixelSize: page.low ? Theme.textM : Theme.textL
                        }
                        AppText {
                            objectName: "curveLevels"
                            width: parent.width
                            visible: page.several && page.night === "" && lightCurves.levelsDiffer(page.star)
                            soft: true
                            font.pixelSize: Theme.textS
                            text: qsTr("The nights are not equally bright. That can come from the star, but also from the weather or the comparison stars.")
                        }
                        AppText {
                            width: parent.width
                            visible: !page.low
                            soft: true
                            font.pixelSize: Theme.textS
                            text: qsTr("Magnitude is the measure of brightness: the smaller the number, the brighter the star. Clouds and haze can look like a change too.")
                        }
                    }
                }
                AppText {
                    objectName: "curveNote"
                    Layout.fillWidth: true
                    visible: page.advanced && page.note !== ""
                    text: page.note
                    soft: true
                    font.pixelSize: Theme.textS
                    wrapMode: Text.WrapAnywhere
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
                AppText {
                    objectName: "curveUnreadable"
                    Layout.fillWidth: true
                    visible: lightCurves.unreadable.length > 0
                    soft: true
                    font.pixelSize: Theme.textS
                    text: lightCurves.unreadable.length === 1 ? qsTr("1 measurement file could not be read. It was left as it is.")
                                                              : qsTr("%1 measurement files could not be read. They were left as they are.").arg(lightCurves.unreadable.length)
                }
            }
        }
    }

    AppMenu {
        id: saving
        objectName: "curveSaveMenu"
        Action {
            readonly property string tip: enabled ? qsTr("Saves the graph as you see it now, for sharing.") : qsTr("Choose Graph or Movement first. The table can be saved for a spreadsheet.")
            text: qsTr("Graph as a picture…")
            enabled: page.shownView !== 1
            onTriggered: page.note = graph.choosePicture(Theme.surface, Theme.text)
        }
        Action {
            readonly property string tip: qsTr("Saves every measurement. Spreadsheet programs can open it.")
            text: qsTr("Table for a spreadsheet…")
            onTriggered: page.note = lightCurves.chooseAndWrite("table", page.star, page.night)
        }
        Action {
            readonly property string tip: qsTr("Saves time, brightness and error for VStar, a free program for variable stars. Less reliable measurements are left out.")
            text: qsTr("File for VStar…")
            onTriggered: page.note = lightCurves.chooseAndWrite("vstar", page.star, page.night)
        }
    }

    Basic.Popup {
        id: options
        objectName: "curveOptions"
        parent: adjust
        x: Math.min(0, page.width - 330 - adjust.mapToItem(page, 0, 0).x)
        y: adjust.height + 4
        width: 310
        padding: Theme.spaceM
        focus: true
        closePolicy: Basic.Popup.CloseOnEscape | Basic.Popup.CloseOnPressOutsideParent
        background: Rectangle { color: Theme.surfaceHigh; border.color: Theme.lineStrong; radius: Theme.radiusS }
        contentItem: ColumnLayout {
            spacing: Theme.spaceS
            AppText { Layout.fillWidth: true; text: qsTr("Line through the measurements"); font.pixelSize: Theme.textS }
            ComboBox {
                objectName: "curveMinutes"
                readonly property var steps: [0, 1, 2, 5, 10, 15]
                readonly property string tip: qsTr("Averages make a faint change easier to see. Too long an average hides a short one.")
                Layout.fillWidth: true
                implicitHeight: 34
                model: steps.map(function(one) { return one === 0 ? qsTr("No line, every measurement") : one === 1 ? qsTr("Average of 1 minute") : qsTr("Average of %1 minutes").arg(one) })
                Component.onCompleted: currentIndex = steps.indexOf(page.minutes)
                onModelChanged: Qt.callLater(function() { currentIndex = steps.indexOf(page.minutes) })
                Accessible.name: qsTr("Line through the measurements")
                Accessible.description: tip
                onActivated: function(row) { page.minutes = steps[row] }
            }
            CheckBox {
                objectName: "curveBars"
                readonly property string tip: qsTr("Shows how uncertain each value is.")
                Layout.fillWidth: true
                text: qsTr("Error bars")
                checked: page.errorBars
                Accessible.description: tip
                onToggled: page.errorBars = checked
            }
            CheckBox {
                objectName: "curveHide"
                readonly property string tip: qsTr("Takes the open circles out of the graph. Nothing is deleted.")
                Layout.fillWidth: true
                text: qsTr("Hide less reliable measurements")
                checked: page.hideWeak
                Accessible.description: tip
                onToggled: page.hideWeak = checked
            }
            AppText { Layout.fillWidth: true; Layout.topMargin: Theme.spaceS; text: qsTr("Less reliable when the signal is below"); font.pixelSize: Theme.textS }
            ComboBox {
                objectName: "curveSignal"
                readonly property var steps: [3, 5, 10, 20, 50]
                readonly property string tip: qsTr("The signal says how well the star stands out from the background. 10 is a good start.")
                Layout.fillWidth: true
                implicitHeight: 34
                model: steps
                Component.onCompleted: currentIndex = steps.indexOf(page.signalLimit)
                Accessible.name: qsTr("Less reliable when the signal is below")
                Accessible.description: tip
                onActivated: function(row) { page.signalLimit = steps[row] }
            }
            AppText { Layout.fillWidth: true; text: qsTr("Less reliable when the error is above"); font.pixelSize: Theme.textS }
            ComboBox {
                objectName: "curveError"
                readonly property var steps: [0.02, 0.05, 0.1, 0.2, 0]
                readonly property string tip: qsTr("The error is in magnitudes. These two limits also decide which measurements count for the sentence below the graph.")
                Layout.fillWidth: true
                implicitHeight: 34
                model: steps.map(function(one) { return one === 0 ? qsTr("No limit") : Number(one).toLocaleString(Qt.locale(), "f", 2) })
                Component.onCompleted: currentIndex = steps.indexOf(page.errorLimit)
                onModelChanged: Qt.callLater(function() { currentIndex = steps.indexOf(page.errorLimit) })
                Accessible.name: qsTr("Less reliable when the error is above")
                Accessible.description: tip
                onActivated: function(row) { page.errorLimit = steps[row] }
            }
        }
    }
}
