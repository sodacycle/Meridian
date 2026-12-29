import QtQuick
import QtQuick.Controls
import Meridian

Item {
    id: calendar
    required property var plan
    height: calTopBorder.height + calNav.height + calDayNames.height + calendar.plan.calGridAreaH + Theme.spaceM + times.height

    readonly property var place: [calendar.plan.latitude, calendar.plan.longitude]
    onPlaceChanged: schedulerService.setPlace(place[0], place[1])
    Component.onCompleted: {
        schedulerService.setPlace(place[0], place[1])
        schedulerService.setCatalog(catalogService)
    }
    property int nameRevision: 0
    function titleOf(name) { nameRevision; plan.clockRevision; return schedulerService.titleOf(name) }
    function fullTitleOf(name) {
        nameRevision; plan.clockRevision
        var other = schedulerService.catalogNameOf(name)
        return titleOf(name) + (other !== "" ? " (" + other + ")" : "")
    }
    property int placeRevision: 0
    Connections {
        target: schedulerService
        function onPlaceChanged() { calendar.placeRevision++ }
        function onNamesChanged() { calendar.nameRevision++ }
    }

    Rectangle {
        id: calTopBorder
        anchors { top: parent.top; left: parent.left; right: parent.right }
        height: 1; color: Theme.line
    }

    Row {
        id: calNav
        anchors { top: calTopBorder.bottom; left: parent.left; right: parent.right }
        height: 28
        Button {
            text: "‹"; flat: true; implicitWidth: 32; implicitHeight: 28
            Accessible.name: qsTr("Earlier")
            property string tip: qsTr("Goes one month, week or three days back. The night you chose stays chosen.")
            Accessible.description: tip
            onClicked: calendar.plan.planNavigate(-1)
        }
        Text {
            textFormat: Text.PlainText
            width: parent.width - 64 - calDensityCombo.width
            text: calendar.plan.planRangeLabel()
            font.pixelSize: 13; font.bold: true; color: Theme.text
            horizontalAlignment: Text.AlignHCenter
            anchors.verticalCenter: parent.verticalCenter
        }
        Button {
            text: "›"; flat: true; implicitWidth: 32; implicitHeight: 28
            Accessible.name: qsTr("Later")
            property string tip: qsTr("Goes one month, week or three days on. The night you chose stays chosen.")
            Accessible.description: tip
            onClicked: calendar.plan.planNavigate(1)
        }
        ComboBox {
            id: calDensityCombo
            objectName: "planDensity"
            model: [qsTr("Month"), qsTr("Week"), qsTr("3 days")]
            readonly property int wanted: ["Compact", "Normal", "Detailed"].indexOf(calendar.plan.calendarDensity)
            onWantedChanged: currentIndex = wanted
            onModelChanged: Qt.callLater(function() { calDensityCombo.currentIndex = calDensityCombo.wanted })
            Component.onCompleted: currentIndex = wanted
            font.pixelSize: 12; implicitWidth: 100; implicitHeight: 26
            anchors.verticalCenter: parent.verticalCenter
            property string tip: qsTr("How many days to show at once. With 3 days you can drag across a night to set times.")
            Accessible.description: tip
            onActivated: calendar.plan.calendarDensity = ["Compact", "Normal", "Detailed"][currentIndex]
        }
    }

    Row {
        id: calDayNames
        anchors { top: calNav.bottom; left: parent.left; right: parent.right }
        height: calendar.plan.calViewMode === "3day" ? 0 : 18
        visible: calendar.plan.calViewMode !== "3day"
        Repeater {
            model: calendar.plan.dayNames
            Text {
                textFormat: Text.PlainText
                width: calDayNames.width / 7
                text: modelData
                font.pixelSize: 12; font.bold: true; color: Theme.textSoft
                horizontalAlignment: Text.AlignHCenter
            }
        }
    }

    Item {
        id: calGrid
        objectName: "planGrid"
        anchors { top: calDayNames.bottom; left: parent.left; right: parent.right }
        height: calendar.plan.calGridAreaH
        clip: true

        readonly property real cellW: Math.max(1, (width - (calendar.plan.calColumns - 1) * 2) / calendar.plan.calColumns)
        readonly property real cellH: calendar.plan.calViewMode === "month"
                                      ? (calendar.plan.calRowUnit - 2) : (calendar.plan.calGridAreaH - 2)

        Grid {
            columns: calendar.plan.calColumns
            spacing: 2

            Repeater {
                model: calendar.plan.planCalendarDays

                delegate: Rectangle {
                    required property var modelData
                    property var dd: modelData
                    readonly property string dateStr: dd.dateStr

                    readonly property int daysFromToday: calendar.plan.daysFromTonight(dd.yy, dd.mm, dd.dd)
                    readonly property bool isSelected:   daysFromToday === calendar.plan.nightOffset
                    readonly property bool isToday:      daysFromToday === 0
                    readonly property bool isPast:       daysFromToday < 0
                    readonly property bool isSelectable: daysFromToday >= 0
                    property string tip: isPast ? qsTr("This night is over, so it cannot be planned.")
                                                   : isSelected ? qsTr("This is the night you are planning. Its times are in the list under the calendar.")
                                                   : qsTr("Click to plan this night. Its times appear in the list under the calendar.")
                    Accessible.description: tip

                    readonly property var wd: {
                        var _ = calendar.plan.weatherRevision
                        return weatherService.weatherForDate(dateStr)
                    }

                    width:  calGrid.cellW
                    height: calGrid.cellH
                    radius: 4
                    border.color: isSelected ? Theme.accent : Theme.line
                    border.width: isSelected ? 2 : 1
                    clip: true

                    color: isToday
                           ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.18)
                           : (cellMouse.containsMouse && isSelectable
                              ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.10)
                              : Theme.surface)

                    Item {
                        anchors { fill: parent; margins: 3 }
                        z: 1
                        opacity: dd.isOtherMonth ? 0.4 : (isPast ? 0.55 : 1.0)

                        Text {
                            textFormat: Text.PlainText
                            id: cellDayNum
                            anchors { top: parent.top; left: parent.left }
                            text: calendar.plan.calViewMode === "3day"
                                  ? (dd.weekdayName + " " + dd.dayNum) : dd.dayNum
                            font.pixelSize: 12
                            font.bold: isToday || isSelected
                            color: Theme.text
                        }

                        Row {
                            id: wxRow
                            anchors { top: parent.top; right: parent.right }
                            spacing: 4

                            WeatherStrip {
                                id: wxText
                                anchors.verticalCenter: parent.verticalCenter
                                weather: wd
                                humidity: calendar.plan.calViewMode === "month"
                                wind: calendar.plan.calViewMode !== "month"
                                sun: calendar.plan.calViewMode === "3day"
                                directions: calendar.plan.sectorNames
                                size: calendar.plan.calViewMode === "month" ? 10 : 12
                                room: calGrid.cellW - cellDayNum.implicitWidth - 34
                            }
                            MoonGlyph {
                                objectName: "moon-" + dateStr
                                width: calendar.plan.calViewMode === "month" ? 12 : 14
                                height: width
                                anchors.verticalCenter: parent.verticalCenter
                                age: weatherService.moonAge(new Date(dd.yy, dd.mm - 1, dd.dd, 23))
                                south: calendar.plan.latitude < 0
                            }
                        }

                        Item {
                            id: pillsArea
                            anchors {
                                top: wxRow.bottom; topMargin: 2
                                left: parent.left; right: parent.right
                                bottom: calendar.plan.calViewMode === "3day" ? timeline.top : parent.bottom
                                bottomMargin: calendar.plan.calViewMode === "3day" ? 4 : 0
                            }
                            clip: true

                        Column {
                            anchors { top: parent.top; left: parent.left; right: parent.right }
                            spacing: 2

                            Repeater {
                                model: {
                                    var _ = calendar.plan.scheduleRevision
                                    var objs = schedulerService.plannedForDate(dateStr)
                                    var cap = calendar.plan.calMaxObjs
                                    return objs.length > cap ? objs.slice(0, cap - 1) : objs
                                }
                                Rectangle {
                                    required property string modelData
                                    width: parent.width; height: 16; radius: 3
                                    readonly property bool objSelected: calendar.plan.selectedObj
                                        && calendar.plan.selectedObj.name === modelData
                                    color: objMouse.containsMouse ? Qt.lighter(Theme.accent, 1.2) : Theme.accent
                                    border.color: objSelected ? Theme.accentInk : "transparent"
                                    border.width: objSelected ? 1 : 0

                                    Text {
                                        textFormat: Text.PlainText
                                        anchors { fill: parent; leftMargin: 4; rightMargin: 3 }
                                        text: calendar.titleOf(parent.modelData)
                                        color: Theme.accentInk
                                        font.pixelSize: 11; font.bold: parent.objSelected
                                        elide: Text.ElideRight
                                        verticalAlignment: Text.AlignVCenter
                                    }

                                    property string tip: calendar.fullTitleOf(modelData) + "\n" + (objMouse.enabled ? qsTr("Planned for this night. Click to choose it.") : qsTr("Planned for this night."))
                                    Accessible.role: Accessible.Button
                                    Accessible.name: calendar.titleOf(modelData)
                                    Accessible.description: tip
                                    Accessible.onPressAction: if (objMouse.enabled) calendar.plan.selectScheduledObject(daysFromToday, modelData)

                                    MouseArea {
                                        id: objMouse
                                        anchors.fill: parent
                                        enabled: isSelectable && calendar.plan.calViewMode !== "month"
                                        hoverEnabled: true
                                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                        onClicked: calendar.plan.selectScheduledObject(daysFromToday, parent.modelData)
                                    }
                                }
                            }

                            Text {
                                textFormat: Text.PlainText
                                width: parent.width
                                text: {
                                    var _ = calendar.plan.scheduleRevision
                                    var count = schedulerService.plannedForDate(dateStr).length
                                    var extra = count > calendar.plan.calMaxObjs ? count - (calendar.plan.calMaxObjs - 1) : 0
                                    return extra > 0 ? qsTr("+%1 more").arg(extra) : ""
                                }
                                font.pixelSize: 12; font.italic: true
                                property string tip: qsTr("There is no room here for all of them. Choose this night to see every object under the calendar.")
                                Accessible.description: tip
                                color: Theme.textSoft
                                visible: text !== ""
                            }
                        }
                        }

                        Item {
                            id: timeline
                            visible: calendar.plan.calViewMode === "3day"
                            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                            height: parent.height / 3
                            clip: true
                            readonly property var night: {
                                calendar.plan.clockRevision; calendar.placeRevision
                                return schedulerService.nightOf(dateStr)
                            }
                            readonly property var blocks: {
                                calendar.plan.scheduleRevision; calendar.plan.clockRevision; calendar.placeRevision
                                return visible ? schedulerService.timesForDate(dateStr).filter(function(b) { return !b.outside }) : []
                            }
                            readonly property real span: Math.max(60000, night.untilMs - night.fromMs)
                            readonly property real quarter: 15 * 60000
                            readonly property int labelH: 12
                            readonly property int laneH: 16
                            readonly property int blockCount: blocks.length
                            function xOf(ms) { return (ms - night.fromMs) / span * width }
                            function near(ms) { return Math.max(night.fromMs, Math.min(night.untilMs, Math.round(ms / quarter) * quarter)) }
                            function msAt(x) { return near(night.fromMs + x / Math.max(1, width) * span) }

                            Repeater {
                                model: timeline.night.open ? [0, 0.25, 0.5, 0.75, 1] : []
                                delegate: Rectangle {
                                    required property real modelData
                                    x: Math.min(timeline.width - 1, modelData * timeline.width)
                                    y: timeline.labelH
                                    width: 1; height: timeline.height - timeline.labelH
                                    color: Theme.line; opacity: 0.4
                                }
                            }

                            Text {
                                textFormat: Text.PlainText
                                anchors { left: parent.left; top: parent.top }
                                visible: timeline.night.open
                                text: calendar.plan.fmtTime(timeline.night.fromMs)
                                property string tip: qsTr("Sunset. Times can be planned from here on.")
                                Accessible.description: tip
                                font.pixelSize: 11; color: Theme.textSoft
                            }
                            Text {
                                textFormat: Text.PlainText
                                anchors { horizontalCenter: parent.horizontalCenter; top: parent.top }
                                visible: timeline.night.open
                                text: calendar.plan.fmtTime(timeline.night.fromMs + timeline.span / 2)
                                property string tip: qsTr("The middle of the night.")
                                Accessible.description: tip
                                font.pixelSize: 11; color: Theme.textSoft
                            }
                            Text {
                                textFormat: Text.PlainText
                                anchors { right: parent.right; top: parent.top }
                                visible: timeline.night.open
                                text: calendar.plan.fmtTime(timeline.night.untilMs)
                                property string tip: qsTr("Sunrise. Times can be planned until here.")
                                Accessible.description: tip
                                font.pixelSize: 11; color: Theme.textSoft
                            }

                            MouseArea {
                                id: trackMouse
                                anchors { left: parent.left; right: parent.right
                                          top: parent.top; topMargin: timeline.labelH; bottom: parent.bottom }
                                enabled: isSelectable && timeline.night.open && calendar.plan.selectedObj !== null
                                property string tip: isPast ? qsTr("This night is over, so it cannot be planned.") : enabled ? qsTr("Drag across to give %1 a time. Everything here is between sunset and sunrise.").arg(calendar.titleOf(calendar.plan.selectedObj.name))
                                                   : timeline.night.open ? qsTr("Choose an object first, then drag across here to give it a time.") : qsTr("The Sun does not set that night, so no times can be planned.")
                                Accessible.description: tip
                                property real startMs: -1
                                property real curMs: -1
                                onPressed: function(mouse) { startMs = timeline.msAt(mouse.x); curMs = startMs }
                                onPositionChanged: function(mouse) { if (startMs >= 0) curMs = timeline.msAt(mouse.x) }
                                onCanceled: { startMs = -1; curMs = -1 }
                                onReleased: function(mouse) {
                                    var a = Math.min(startMs, curMs), b = Math.max(startMs, curMs), drawn = startMs >= 0
                                    startMs = -1; curMs = -1
                                    if (!drawn) return
                                    var plan = calendar.plan, service = schedulerService, day = daysFromToday, date = dateStr
                                    if (b > a && plan.selectedObj) service.addTime(date, plan.selectedObj.name, a, b)
                                    plan.nightOffset = day
                                }
                            }

                            Rectangle {
                                readonly property color baseCol: calendar.plan.selectedObj
                                    ? calendar.plan.colorForObject(calendar.plan.selectedObj.name) : Theme.accent
                                visible: trackMouse.startMs >= 0 && trackMouse.curMs !== trackMouse.startMs
                                x: timeline.xOf(Math.min(trackMouse.startMs, trackMouse.curMs))
                                width: Math.abs(timeline.xOf(trackMouse.curMs) - timeline.xOf(trackMouse.startMs))
                                y: timeline.labelH + 1 + timeline.blockCount * timeline.laneH
                                height: timeline.laneH - 2
                                radius: 3
                                color: Qt.rgba(baseCol.r, baseCol.g, baseCol.b, 0.5)
                                border.color: Theme.accent; border.width: 1
                            }

                            Repeater {
                                model: timeline.blocks
                                delegate: Rectangle {
                                    id: block
                                    required property var modelData
                                    required property int index
                                    property real from: modelData.startMs
                                    property real to:   modelData.endMs
                                    readonly property bool clashing: modelData.clashes.length > 0
                                    objectName: "block-" + dateStr + "-" + index

                                    function drag(edge, moved) {
                                        var first = modelData.startMs, last = modelData.endMs, night = timeline.night
                                        if (edge === "start")
                                            from = Math.min(Math.max(night.fromMs, to - timeline.quarter), timeline.near(first + moved))
                                        else if (edge === "end")
                                            to = Math.max(Math.min(night.untilMs, from + timeline.quarter), timeline.near(last + moved))
                                        else {
                                            from = Math.min(night.untilMs - (last - first), timeline.near(first + moved))
                                            to = from + last - first
                                        }
                                    }

                                    x: timeline.xOf(from)
                                    width: Math.max(6, timeline.xOf(to) - timeline.xOf(from))
                                    y: timeline.labelH + 1 + index * timeline.laneH
                                    height: timeline.laneH - 2
                                    radius: 3
                                    color: calendar.plan.colorForObject(modelData.object)
                                    border.color: clashing ? Theme.problem : Qt.darker(color, 1.4)
                                    border.width: clashing ? 2 : 1
                                    clip: true
                                    Text {
                                        textFormat: Text.PlainText
                                        anchors { fill: parent; leftMargin: 5; rightMargin: remove.visible ? 16 : 5 }
                                        text: (block.clashing ? "⚠ " : "") + calendar.titleOf(modelData.object) + " " + calendar.plan.fmtTime(block.from)
                                              + "–" + calendar.plan.fmtTime(block.to)
                                        color: "white"
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    AppMenu {
                                        id: blockMenu
                                        AppMenuItem {
                                            text: qsTr("Remove this time")
                                            tip: qsTr("Takes this time off the plan. The object stays on this night.")
                                            onTriggered: schedulerService.removeTime(modelData.id)
                                        }
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        acceptedButtons: Qt.RightButton
                                        onClicked: blockMenu.popup()
                                    }
                                    MouseArea {
                                        id: grip
                                        property string edge: ""
                                        property real   startedAt: 0
                                        anchors.fill: parent
                                        enabled: isSelectable
                                        hoverEnabled: true
                                        preventStealing: true
                                        function edgeAt(x) {
                                            var reach = Math.min(7, width / 4)
                                            return x < reach ? "start" : x > width - reach ? "end" : "all"
                                        }
                                        cursorShape: (edge !== "" ? edge : edgeAt(mouseX)) === "all" ? Qt.SizeAllCursor : Qt.SizeHorCursor
                                        onPressed: function(mouse) {
                                            edge = edgeAt(mouse.x)
                                            startedAt = mapToItem(timeline, mouse.x, 0).x
                                        }
                                        onPositionChanged: function(mouse) {
                                            if (edge === "") return
                                            var moved = mapToItem(timeline, mouse.x, 0).x - startedAt
                                            block.drag(edge, moved / Math.max(1, timeline.width) * timeline.span)
                                        }
                                        onReleased: {
                                            edge = ""
                                            var id = modelData.id, from = block.from, to = block.to
                                            var moved = from !== modelData.startMs || to !== modelData.endMs
                                            var plan = calendar.plan, service = schedulerService, day = daysFromToday
                                            if (moved) service.changeTime(id, from, to)
                                            plan.nightOffset = day
                                        }
                                        onCanceled: { edge = ""; block.from = modelData.startMs; block.to = modelData.endMs }
                                        property string tip: calendar.fullTitleOf(modelData.object) + "\n"
                                                      + (block.clashing ? qsTr("Overlaps with %1.").arg(modelData.clashes.map(calendar.titleOf).join(", ")) + "\n" : "")
                                                      + (enabled ? qsTr("Drag to move it, or drag an end to change the time. Right-click it for a menu.") : qsTr("This night is over."))
                                        Accessible.description: tip
                                    }
                                    Text {
                                        id: remove
                                        objectName: "remove-" + dateStr + "-" + block.index
                                        anchors { right: parent.right; rightMargin: 9; verticalCenter: parent.verticalCenter }
                                        visible: block.width > 44
                                        text: "×"
                                        color: "white"
                                        font.pixelSize: 13
                                        font.bold: true
                                        Accessible.role: Accessible.Button
                                        Accessible.name: qsTr("Remove this time")
                                        property string tip: qsTr("Takes this time off the plan. The object stays on this night.")
                                        Accessible.description: tip
                                        Accessible.onPressAction: schedulerService.removeTime(modelData.id)
                                        MouseArea {
                                            anchors { fill: parent; margins: -2 }
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: schedulerService.removeTime(modelData.id)
                                        }
                                    }
                                }
                            }

                            Text {
                                textFormat: Text.PlainText
                                anchors { left: parent.left; leftMargin: 4
                                          right: parent.right; rightMargin: 4
                                          top: parent.top; topMargin: timeline.labelH + 6 }
                                text: timeline.night.open ? qsTr("Select an object, then drag across to block a time slot") : qsTr("The Sun does not set that night.")
                                visible: !timeline.night.open || (!calendar.plan.selectedObj && timeline.blockCount === 0)
                                font.pixelSize: 11; color: Theme.textSoft
                                wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter
                            }
                        }

                    }

                    MouseArea {
                        id: cellMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: isSelectable
                        cursorShape: isSelectable ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: calendar.plan.nightOffset = daysFromToday
                    }
                }
            }
        }
    }

    PlanTimes {
        id: times
        anchors { top: calGrid.bottom; topMargin: Theme.spaceM; left: parent.left; right: parent.right }
        plan: calendar.plan
    }
}
