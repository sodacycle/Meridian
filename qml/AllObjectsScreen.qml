import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Meridian

Item {
    id: screen

    required property var shell
    readonly property var plan: shell.plan
    readonly property bool advanced: appSettings.advanced

    readonly property bool compact: detail.shown || width < 760
    readonly property var columns: compact ? [
        { key: "Name", label: qsTr("Name"), width: 0, tip: qsTr("The everyday name if it has one, or else its name in a catalog.") },
        { key: "Type", label: qsTr("What it is"), width: 150, tip: qsTr("The kind of object.") },
        { key: "Mag",  label: qsTr("How easy"),   width: 126, tip: qsTr("How bright it is for a small telescope.") }
    ] : advanced ? [
        { key: "Name",        label: qsTr("Name"),     width: 0, tip: qsTr("The everyday name if it has one, or else its name in a catalog.") },
        { key: "Type",        label: qsTr("Type"),     width: 160, tip: qsTr("The kind of object.") },
        { key: "Con",         label: qsTr("Con"),      width: 52, tip: qsTr("The constellation it is in, in the usual three letters.") },
        { key: "Mag",         label: qsTr("Mag"),      width: 60, tip: qsTr("Magnitude: how bright it looks. A lower number is brighter.") },
        { key: "Size",        label: qsTr("Size"),     width: 64, tip: qsTr("How wide it looks in the sky. The full Moon is about 30' wide, which is half a degree.") },
        { key: "Peak Alt",    label: qsTr("Highest"),  width: 84, tip: qsTr("How high it climbs that night. 90° is straight up.") },
        { key: "Window",      label: qsTr("Up for"),   width: 100, tip: qsTr("How long it is high enough to photograph while it is dark.") },
        { key: "UTC Visible", label: qsTr("Visible"), width: 156, tip: qsTr("From when until when it is high enough to photograph while it is dark.") }
    ] : [
        { key: "Name",     label: qsTr("Name"),           width: 0, tip: qsTr("The everyday name if it has one, or else its name in a catalog.") },
        { key: "Type",     label: qsTr("What it is"),     width: 210, tip: qsTr("The kind of object.") },
        { key: "",         label: qsTr("Best time"),      width: 110, tip: qsTr("When it is at its highest. The air blurs it least then.") },
        { key: "Peak Alt", label: qsTr("How high"),       width: 110, tip: qsTr("How high it climbs that night. The higher, the clearer.") },
        { key: "Mag",      label: qsTr("How easy"),       width: 130, tip: qsTr("How bright it is for a small telescope.") }
    ]
    readonly property real fixedWidth: columns.reduce(function(sum, c) { return sum + c.width }, 0)

    ScreenHeader {
        id: header
        anchors { left: parent.left; right: parent.right; top: parent.top }
        title: qsTr("All objects")
        subtitle: {
            if (!screen.shell.hasLocation) return ""
            var night = screen.plan.night
            if (!night.dark) return qsTr("It does not get dark there that night")
            var hours = screen.plan.fmtTime(night.duskMs) + "–" + screen.plan.fmtTime(night.dawnMs) + screen.plan.clockSuffix()
            var count = list.count.toLocaleString(Qt.locale(), "f", 0)
            return screen.plan.viewFilterEnabled ? qsTr("%1 up between dusk and dawn (%2), in the directions you can see").arg(count).arg(hours)
                                                 : qsTr("%1 up between dusk and dawn (%2)").arg(count).arg(hours)
        }
        NightPicker { objectName: "allNight"; plan: screen.plan }
    }

    EmptyState {
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom }
        visible: !screen.shell.hasLocation
        glyph: "place"
        title: qsTr("Where are you looking from?")
        body: qsTr("Meridian needs a place before it can tell what is up.")
        AppButton { objectName: "setPlace"; text: qsTr("Set my location"); tip: qsTr("Let Meridian find your place, or type it in."); primary: true; onClicked: screen.shell.askLocation() }
    }

    Flow {
        id: filters
        anchors { left: parent.left; right: parent.right; top: header.bottom; leftMargin: Theme.spaceL; rightMargin: Theme.spaceL }
        visible: screen.shell.hasLocation
        spacing: Theme.spaceS

        AppTextField {
            objectName: "objectSearch"
            width: 220
            height: 34
            placeholderText: qsTr("Search by name")
            tip: qsTr("Type part of a name, such as Orion, or a number, such as M 31. The list follows as you type.")
            onTextChanged: screen.plan.searchText = text
        }
        ChipRow {
            choices: [ { label: qsTr("Everything"), tip: qsTr("Shows every kind of object."), value: "" }, { label: qsTr("Galaxies"), tip: qsTr("Only galaxies: huge groups of stars far outside our own."), value: "galaxy" },
                       { label: qsTr("Nebulae"), tip: qsTr("Only nebulae: glowing or dark clouds of gas and dust."), value: "nebula" }, { label: qsTr("Star clusters"), tip: qsTr("Only groups of stars that belong together."), value: "cluster" } ]
            value: screen.plan.kind
            onChosen: function(value) { screen.plan.kind = value }
        }
        ChipRow {
            visible: screen.advanced
            choices: [ { label: qsTr("Local time"), tip: qsTr("Shows times in the clock you chose in Settings."), value: "local" }, { label: "UTC", tip: qsTr("Shows times in world time, which is the same everywhere."), value: "utc" } ]
            value: screen.plan.clockLocal ? "local" : "utc"
            onChosen: function(value) { screen.plan.clockLocal = value === "local" }
        }
        ChipRow {
            visible: screen.advanced
            objectName: "moreFilters"
            choices: [ { label: qsTr("Whole sky"), tip: qsTr("Shows objects in every direction."), value: "all" }, { label: qsTr("Only my view"), tip: qsTr("Leaves out what trees and houses hide. You set that in My view."), value: "view" } ]
            value: screen.plan.viewFilterEnabled ? "view" : "all"
            onChosen: function(value) { screen.plan.viewFilterEnabled = value === "view" }
        }
        ChipRow {
            visible: screen.advanced
            choices: [ { label: qsTr("Any time that night"), tip: qsTr("Also shows objects that are up for only part of the night."), value: "any" }, { label: qsTr("Up all night"), tip: qsTr("Only objects you can photograph from dusk until dawn."), value: "all" } ]
            value: screen.plan.allNightOnly ? "all" : "any"
            onChosen: function(value) { screen.plan.allNightOnly = value === "all" }
        }
    }

    RowLayout {
        anchors { left: parent.left; right: parent.right; top: filters.bottom; bottom: parent.bottom; topMargin: Theme.spaceM }
        visible: screen.shell.hasLocation
        spacing: 0

        Item {
            id: table
            readonly property bool sharesSpace: detail.shown && screen.width >= screen.fixedWidth + 560
            readonly property real nameWidth: Math.max(170, width - Theme.spaceL * 2 - screen.fixedWidth)
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !detail.shown || sharesSpace

            Row {
                id: heads
                objectName: "listHeads"
                x: Theme.spaceL
                height: 34
                Repeater {
                    model: screen.columns
                    Item {
                        id: head
                        required property var modelData
                        readonly property bool sorted: modelData.key !== "" && screen.plan.sortCol === modelData.key
                        property string tip: modelData.key === "" ? modelData.tip : modelData.tip + " " + qsTr("Click to sort by it, and again to turn the order around.")
                        Accessible.description: tip
                        Accessible.role: modelData.key !== "" ? Accessible.Button : Accessible.StaticText
                        Accessible.name: modelData.label
                        Accessible.onPressAction: if (modelData.key !== "") screen.plan.headerClicked(modelData.key)
                        width: modelData.width || table.nameWidth
                        height: 34
                        AppText {
                            anchors { fill: parent; leftMargin: 8 }
                            verticalAlignment: Text.AlignVCenter
                            text: head.modelData.label + (head.sorted ? (screen.plan.sortAsc ? "  ▲" : "  ▼") : "")
                            color: head.sorted ? Theme.accentHigh : Theme.textSoft
                            font.pixelSize: Theme.textS
                            font.weight: Font.DemiBold
                            wrapMode: Text.NoWrap
                        }
                        MouseArea {
                            anchors.fill: parent
                            enabled: head.modelData.key !== ""
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: screen.plan.headerClicked(head.modelData.key)
                        }
                    }
                }
            }

            ListView {
                id: list
                objectName: "allObjects"
                anchors { left: parent.left; right: parent.right; top: heads.bottom; bottom: parent.bottom }
                clip: true
                activeFocusOnTab: true
                boundsBehavior: Flickable.StopAtBounds
                reuseItems: true
                model: plannerService.objects
                currentIndex: -1
                ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }

                function choose(row) {
                    currentIndex = row
                    screen.plan.choose(plannerService.objects.entryAt(row))
                }
                onActiveFocusChanged: if (activeFocus && currentIndex < 0) currentIndex = 0
                Keys.onReturnPressed: if (currentIndex >= 0) choose(currentIndex)
                Keys.onEnterPressed:  if (currentIndex >= 0) choose(currentIndex)
                Keys.onSpacePressed:  if (currentIndex >= 0) choose(currentIndex)

                delegate: Item {
                    id: row
                    required property int index
                    required property string name
                    required property string commonName
                    required property string type
                    required property string constellation
                    required property double mag
                    required property double sizeArcmin
                    required property double peakAlt
                    required property double windowH
                    required property bool allNight
                    required property double fromMs
                    required property double untilMs
                    required property double bestMs

                    readonly property bool chosen: screen.plan.selectedObj !== null && screen.plan.selectedObj.name === name
                    readonly property bool planned: {
                        screen.plan.scheduleRevision
                        return schedulerService.isScheduled(screen.plan.currentNightDateStr, name)
                    }
                    readonly property var cells: screen.compact
                        ? [names.kindTextFor(type), screen.plan.brightnessWord(mag)]
                        : screen.advanced
                        ? [names.typeText(type), constellation, screen.plan.fmtMag(mag), screen.plan.fmtSize(sizeArcmin), screen.plan.fmtAlt(peakAlt),
                           screen.plan.fmtWindow(allNight, windowH), screen.plan.fmtVisible(allNight, fromMs, untilMs)]
                        : [names.kindTextFor(type), screen.plan.fmtTime(bestMs),
                           peakAlt >= 60 ? qsTr("Very high") : peakAlt >= 35 ? qsTr("High") : qsTr("Low"), screen.plan.brightnessWord(mag)]

                    width: list.width
                    height: screen.advanced ? 36 : 52
                    Accessible.role: Accessible.ListItem
                    Accessible.name: (commonName !== "" ? commonName + ", " : "") + name + ", " + cells.join(", ")
                    Accessible.onPressAction: list.choose(index)
                    property string tip: planned ? qsTr("On your plan for this night, shown by the bar on the left. Click to read about it.") : qsTr("Click to read about it and add it to your plan.")
                    Accessible.description: tip

                    Rectangle {
                        anchors { fill: parent; leftMargin: Theme.spaceL; rightMargin: Theme.spaceL }
                        radius: Theme.radiusS
                        color: row.chosen ? Theme.accentTint : mouse.containsMouse ? Theme.surfaceHigh
                             : row.index % 2 === 0 ? Theme.surface : "transparent"
                        border.width: row.chosen || (list.activeFocus && row.ListView.isCurrentItem) ? 1 : 0
                        border.color: row.chosen ? Theme.accentLow : Theme.focus
                    }
                    Row {
                        x: Theme.spaceL
                        height: parent.height
                        Item {
                            width: table.nameWidth
                            height: parent.height
                            Rectangle {
                                x: 2
                                anchors.verticalCenter: parent.verticalCenter
                                width: 4
                                height: parent.height - 14
                                radius: 2
                                color: Theme.accent
                                visible: row.planned
                            }
                            Column {
                                anchors { left: parent.left; right: parent.right; margins: 10; verticalCenter: parent.verticalCenter }
                                AppText {
                                    width: parent.width
                                    text: names.titleFor(row.name, row.commonName)
                                          + (screen.advanced && row.commonName !== "" ? "  (" + row.name + ")" : "")
                                    wrapMode: Text.NoWrap
                                    elide: Text.ElideRight
                                    font.weight: Font.DemiBold
                                    font.pixelSize: screen.advanced ? Theme.textS : Theme.textM
                                    fontSizeMode: Text.HorizontalFit
                                    minimumPixelSize: 12
                                }
                                AppText {
                                    width: parent.width
                                    visible: !screen.advanced && row.commonName !== ""
                                    text: row.name
                                    soft: true
                                    font.pixelSize: 13
                                    wrapMode: Text.NoWrap
                                }
                            }
                        }
                        Repeater {
                            model: row.cells
                            AppText {
                                required property string modelData
                                required property int index
                                width: screen.columns[index + 1] ? screen.columns[index + 1].width : 0
                                height: row.height
                                leftPadding: 8
                                rightPadding: 6
                                verticalAlignment: Text.AlignVCenter
                                text: modelData
                                font.pixelSize: Theme.textS
                                fontSizeMode: Text.HorizontalFit
                                minimumPixelSize: 12
                                wrapMode: Text.NoWrap
                                elide: Text.ElideRight
                            }
                        }
                    }
                    MouseArea {
                        id: mouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: { list.forceActiveFocus(); list.choose(row.index) }
                    }
                }
            }
            AppText {
                anchors.centerIn: parent
                visible: list.count === 0
                soft: true
                text: screen.plan.searchText !== "" || screen.plan.kind !== "" ? qsTr("Nothing up that night matches.")
                                                                             : screen.plan.night.dark ? qsTr("Loading the list…") : qsTr("The Sun does not set there that night, so there is nothing to list.")
            }
        }

        ObjectDetail {
            id: detail
            objectName: "objectDetail"
            Layout.fillHeight: true
            Layout.fillWidth: shown && !table.sharesSpace
            Layout.preferredWidth: table.sharesSpace ? 380 : -1
            visible: shown
            planner: screen.plan
            shell: screen.shell
            onClosed: screen.plan.selectedObj = null
        }
    }

    TonightPicksModel { id: names }
}
