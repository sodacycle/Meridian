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
        { key: "Name", label: qsTr("Name"), width: 0 },
        { key: "Type", label: qsTr("What it is"), width: 150 },
        { key: "Mag",  label: qsTr("How easy"),   width: 126 }
    ] : advanced ? [
        { key: "Name",        label: qsTr("Name"),     width: 0   },
        { key: "Type",        label: qsTr("Type"),     width: 160 },
        { key: "Con",         label: qsTr("Con"),      width: 52  },
        { key: "Mag",         label: qsTr("Mag"),      width: 60  },
        { key: "Size",        label: qsTr("Size"),     width: 64  },
        { key: "Peak Alt",    label: qsTr("Highest"),  width: 84  },
        { key: "Window",      label: qsTr("Up for"),   width: 100  },
        { key: "UTC Visible", label: qsTr("Visible"), width: 156 }
    ] : [
        { key: "Name",     label: qsTr("Name"),           width: 0   },
        { key: "Type",     label: qsTr("What it is"),     width: 210 },
        { key: "",         label: qsTr("Best time"),      width: 110 },
        { key: "Peak Alt", label: qsTr("How high"),       width: 110 },
        { key: "Mag",      label: qsTr("How easy"),       width: 130 }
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
        NightPicker { plan: screen.plan }
    }

    EmptyState {
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom }
        visible: !screen.shell.hasLocation
        glyph: "place"
        title: qsTr("Where are you looking from?")
        body: qsTr("Meridian needs a place before it can tell what is up.")
        AppButton { text: qsTr("Set my location"); primary: true; onClicked: screen.shell.askLocation() }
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
            onTextChanged: screen.plan.searchText = text
        }
        ChipRow {
            choices: [ { label: qsTr("Everything"), value: "" }, { label: qsTr("Galaxies"), value: "galaxy" },
                       { label: qsTr("Nebulae"), value: "nebula" }, { label: qsTr("Star clusters"), value: "cluster" } ]
            value: screen.plan.kind
            onChosen: function(value) { screen.plan.kind = value }
        }
        ChipRow {
            visible: screen.advanced
            choices: [ { label: qsTr("Local time"), value: "local" }, { label: "UTC", value: "utc" } ]
            value: screen.plan.clockLocal ? "local" : "utc"
            onChosen: function(value) { screen.plan.clockLocal = value === "local" }
        }
        ChipRow {
            visible: screen.advanced
            choices: [ { label: qsTr("Whole sky"), value: "all" }, { label: qsTr("Only my view"), value: "view" } ]
            value: screen.plan.viewFilterEnabled ? "view" : "all"
            onChosen: function(value) { screen.plan.viewFilterEnabled = value === "view" }
        }
        ChipRow {
            visible: screen.advanced
            choices: [ { label: qsTr("Any time that night"), value: "any" }, { label: qsTr("Up all night"), value: "all" } ]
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
                x: Theme.spaceL
                height: 34
                Repeater {
                    model: screen.columns
                    Item {
                        id: head
                        required property var modelData
                        readonly property bool sorted: modelData.key !== "" && screen.plan.sortCol === modelData.key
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
                    screen.plan.selectedObj = plannerService.objects.entryAt(row)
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
