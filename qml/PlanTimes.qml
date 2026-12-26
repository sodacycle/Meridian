import QtQuick
import QtQuick.Layouts
import Meridian

Column {
    id: times

    required property var plan
    readonly property string date: plan.currentNightDateStr
    readonly property var night: {
        plan.clockRevision; plan.latitude; plan.longitude; placeRevision
        return schedulerService.nightOf(date)
    }
    readonly property bool narrow: width < 760
    property int placeRevision: 0
    property int nameRevision: 0
    function titleOf(name) { nameRevision; plan.clockRevision; return schedulerService.titleOf(name) }
    property var known: ({})
    property int held: 0

    spacing: Theme.spaceS

    function keyOf(row) { return row.id ? "t" + row.id : "o" + row.object }

    function refresh(sorted) {
        var list = schedulerService.timesForDate(date)
        var timed = {}
        list.forEach(function(row) { timed[row.object] = true })
        schedulerService.plannedForDate(date).forEach(function(name) {
            if (!timed[name]) list.push({ id: 0, object: name, startMs: 0, endMs: 0, clashes: [], trimmed: false, outside: false })
        })
        var next = {}
        list.forEach(function(row) { next[keyOf(row)] = row })
        var merged = Object.assign({}, known, next)
        known = merged
        for (var i = rows.count - 1; i >= 0; i--)
            if (!next[rows.get(i).key]) rows.remove(i)
        list.forEach(function(row, place) {
            var key = keyOf(row), at = -1
            for (var j = 0; j < rows.count; j++) if (rows.get(j).key === key) { at = j; break }
            if (at < 0) rows.insert(Math.min(place, rows.count), { key: key })
            else if (sorted && at !== place) rows.move(at, place, 1)
        })
        known = next
    }

    function suggestion(name) {
        var entry = plan.selectedObj && plan.selectedObj.name === name ? plan.selectedObj : plannerService.entryNamed(name)
        return schedulerService.suggest(date, entry && entry.fromMs > 0 ? entry.fromMs : 0, entry && entry.untilMs > 0 ? entry.untilMs : 0)
    }
    function add(name) {
        var slot = suggestion(name)
        if (!slot.ok) return
        var id = schedulerService.addTime(date, name, slot.startMs, slot.endMs)
        if (id > 0) {
            refresh(true)
            for (var i = 0; i < rows.count; i++)
                if (rows.get(i).key === "t" + id) { list.itemAt(i).edit(); break }
        }
    }
    function lengthText(ms) { return plan.fmtHours(ms / 3600000) }

    onDateChanged: refresh(true)
    Component.onCompleted: refresh(true)

    ListModel { id: rows }

    Timer {
        id: order
        interval: 900
        onTriggered: times.held > 0 ? restart() : times.refresh(true)
    }
    Connections {
        target: schedulerService
        function onScheduleChanged() { times.refresh(false); order.restart() }
        function onNamesChanged() { times.nameRevision++ }
        function onPlaceChanged() { times.placeRevision++; times.refresh(true) }
    }
    Connections {
        target: times.plan
        function onClockRevisionChanged() { times.refresh(true) }
    }

    component Step: AppButton {
        id: step
        property int by: 1
        property bool counted: false
        width: 36
        implicitWidth: 36
        leftPadding: 0
        rightPadding: 0
        autoRepeat: true
        focusPolicy: Qt.NoFocus
        text: by < 0 ? "−" : "+"
        Accessible.name: by < 0 ? qsTr("One minute earlier") : qsTr("One minute later")
        tip: !enabled ? qsTr("The Sun does not set that night, so no times can be planned.") : by < 0 ? qsTr("Makes it a minute earlier. Hold it down to go on.") : qsTr("Makes it a minute later. Hold it down to go on.")
        onDownChanged: {
            if (down === counted) return
            counted = down
            times.held += down ? 1 : -1
        }
        Component.onDestruction: if (counted) times.held--
    }

    component TimeBox: Row {
        id: box
        property double ms: 0
        property string label: ""
        property string tip: ""
        signal stepped(int minutes)
        property bool warned: false
        signal typed(string text)
        signal dropped()
        readonly property string shown: { times.plan.clockRevision; return times.plan.fmtTime(ms) }
        function start() { field.forceActiveFocus(Qt.TabFocusReason); field.selectAll() }
        function restore() { field.text = shown }
        onShownChanged: restore()
        Component.onCompleted: restore()
        spacing: 2

        Step { by: -1; onClicked: box.stepped(by) }
        AppTextField {
            id: field
            width: 96
            leftPadding: 6
            rightPadding: 6
            horizontalAlignment: TextInput.AlignHCenter
            Accessible.name: box.label
            tip: box.enabled ? box.tip + " " + qsTr("Type a time, or use the up and down keys. Escape undoes what you typed.") : qsTr("The Sun does not set that night, so no times can be planned.")
            onEditingFinished: if (text !== box.shown) box.typed(text)
            onActiveFocusChanged: if (activeFocus) selectAll()
            Keys.onPressed: function(event) {
                var by = event.key === Qt.Key_Up ? 1 : event.key === Qt.Key_Down ? -1
                       : event.key === Qt.Key_PageUp ? 15 : event.key === Qt.Key_PageDown ? -15 : 0
                if (by !== 0) {
                    event.accepted = true
                    if (text !== box.shown) box.typed(text)
                    if (text === box.shown) box.stepped(by)
                } else if (event.key === Qt.Key_Escape && (text !== box.shown || box.warned)) {
                    event.accepted = true
                    box.restore()
                    box.dropped()
                }
            }
        }
        Step { by: 1; onClicked: box.stepped(by) }
    }

    SectionHeading { width: parent.width; text: qsTr("Times for %1", "%1 is a night, such as Tonight or Fri 5 Dec").arg(times.plan.nightLabel()) }

    AppText {
        objectName: "night-limits"
        width: parent.width
        soft: true
        text: {
            times.plan.clockRevision
            var night = times.night
            if (!night.open) return qsTr("The Sun does not set that night, so no times can be planned.")
            var from = times.plan.fmtTime(night.fromMs), until = times.plan.fmtTime(night.untilMs)
            var text = !night.placed ? qsTr("Set your place to plan by sunset and sunrise. Until then, times run from %1 to %2.").arg(from).arg(until)
                     : night.allDark ? qsTr("The Sun does not rise that day, so any time is fine.")
                     : qsTr("Sunset %1, sunrise %2. Times can only be planned between them.").arg(from).arg(until)
            return text + (night.clockChange ? " " + qsTr("The clocks change during this night.") : "")
        }
    }
    AppText {
        width: parent.width
        visible: times.night.open && rows.count > 0
        soft: true
        font.pixelSize: Theme.textS
        text: qsTr("Type a time or use the buttons. The up and down keys change it by a minute, Page Up and Page Down by 15.")
    }
    AppText {
        width: parent.width
        visible: rows.count === 0
        text: qsTr("Nothing is planned for this night yet.")
    }

    Repeater {
        id: list
        model: rows

        AppCard {
            id: card
            required property string key
            readonly property var row: times.known[key] || ({ id: 0, object: "", startMs: 0, endMs: 0, clashes: [], trimmed: false, outside: false })
            readonly property bool timed: row.id > 0
            readonly property bool clashing: row.clashes.length > 0
            readonly property string title: times.titleOf(row.object)
            property var refused: null
            property bool editsEnd: false

            objectName: "plan-" + key
            width: times.width
            height: body.implicitHeight + 2 * Theme.spaceS
            border.color: clashing || refused ? Theme.problem : Theme.line

            function edit() { startBox.start() }
            function put(start, end) {
                var answer = schedulerService.check(times.date, start, end)
                if (answer.ok) {
                    refused = null
                    schedulerService.changeTime(row.id, start, end)
                } else {
                    refused = { reason: answer.reason, startMs: answer.startMs, endMs: answer.endMs, typed: "" }
                }
                startBox.restore()
                endBox.restore()
            }
            function move(first, ms) {
                editsEnd = !first
                if (!first) { put(row.startMs, ms); return }
                var length = row.endMs - row.startMs
                put(ms, ms < row.endMs ? row.endMs : ms < times.night.untilMs ? Math.min(times.night.untilMs, ms + length) : ms + length)
            }
            function type(first, text) {
                editsEnd = !first
                var answer = schedulerService.read(times.date, text, first ? row.startMs : row.endMs, !times.plan.clockLocal)
                if (!first && answer.ok && answer.ms <= row.startMs)
                    answer = schedulerService.read(times.date, text, row.startMs + 24 * 3600000, !times.plan.clockLocal)
                if (answer.ok) { move(first, answer.ms); return }
                startBox.restore()
                endBox.restore()
                if (answer.reason !== "skipped") { refused = { reason: "text", startMs: 0, endMs: 0, typed: "" }; return }
                var near = schedulerService.check(times.date, first ? answer.ms : row.startMs, first ? Math.max(row.endMs, answer.ms + 60000) : answer.ms)
                refused = { reason: "skipped", startMs: near.startMs, endMs: near.endMs, typed: text }
            }
            readonly property string why: {
                times.plan.clockRevision
                if (!refused) return ""
                switch (refused.reason) {
                case "early":   return times.night.placed ? qsTr("The Sun is still up then. It sets at %1.").arg(times.plan.fmtTime(times.night.fromMs))
                                                          : qsTr("Times start at %1 until you set your place.").arg(times.plan.fmtTime(times.night.fromMs))
                case "late":    return times.night.placed ? qsTr("The Sun is up again by then. It rises at %1.").arg(times.plan.fmtTime(times.night.untilMs))
                                                          : qsTr("Times end at %1 until you set your place.").arg(times.plan.fmtTime(times.night.untilMs))
                case "order":   return qsTr("The end has to come after the start.")
                case "skipped": return qsTr("The clocks go forward that night, so %1 does not exist.").arg(refused.typed)
                case "noNight": return qsTr("The Sun does not set that night, so no times can be planned.")
                }
                return qsTr("Type a time such as %1.").arg(times.plan.fmtTime(row.startMs))
            }
            readonly property bool offers: refused !== null && refused.endMs > refused.startMs
                                           && (row.outside || refused.startMs !== row.startMs || refused.endMs !== row.endMs)

            Column {
                id: body
                x: Theme.spaceM
                y: Theme.spaceS
                width: parent.width - 2 * Theme.spaceM
                spacing: Theme.spaceXs

                GridLayout {
                    width: parent.width
                    columns: times.narrow ? 1 : 2
                    columnSpacing: Theme.spaceM
                    rowSpacing: Theme.spaceXs

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spaceS
                        Rectangle {
                            implicitWidth: 12; implicitHeight: 12; radius: 3
                            property string tip: qsTr("The colour of its bar in the calendar when it shows three days.")
                            Accessible.description: tip
                            color: times.plan.colorForObject(card.row.object)
                        }
                        Column {
                            Layout.fillWidth: true
                            AppText {
                                objectName: "title-" + card.key
                                width: parent.width
                                text: card.title
                                font.weight: Font.DemiBold
                                wrapMode: Text.NoWrap
                                elide: Text.ElideRight
                            }
                            AppText {
                                width: parent.width
                                visible: text !== ""
                                soft: true
                                font.pixelSize: Theme.textS
                                wrapMode: Text.NoWrap
                                elide: Text.ElideRight
                                text: { times.nameRevision; times.plan.clockRevision; return schedulerService.catalogNameOf(card.row.object) }
                            }
                        }
                    }
                    Flow {
                        Layout.fillWidth: times.narrow
                        Layout.preferredWidth: (card.timed ? startBox.width + dash.width + endBox.width + 2 * spacing : setButton.width)
                                               + length.width + removeButton.width + 2 * spacing + 1
                        spacing: Theme.spaceS
                        TimeBox {
                            id: startBox
                            objectName: "start-" + card.key
                            visible: card.timed
                            enabled: times.night.open
                            warned: card.refused !== null
                            onDropped: card.refused = null
                            ms: card.row.startMs
                            label: qsTr("Start time for %1").arg(card.title)
                            tip: qsTr("When to begin. The end stays where it is, unless you go past it.")
                            onStepped: function(minutes) { card.move(true, card.row.startMs + minutes * 60000) }
                            onTyped: function(text) { card.type(true, text) }
                        }
                        AppText {
                            id: dash
                            visible: card.timed
                            height: Theme.controlHeight
                            verticalAlignment: Text.AlignVCenter
                            text: "–"
                        }
                        TimeBox {
                            id: endBox
                            objectName: "end-" + card.key
                            visible: card.timed
                            enabled: times.night.open
                            warned: card.refused !== null
                            onDropped: card.refused = null
                            ms: card.row.endMs
                            label: qsTr("End time for %1").arg(card.title)
                            tip: qsTr("When to stop.")
                            onStepped: function(minutes) { card.move(false, card.row.endMs + minutes * 60000) }
                            onTyped: function(text) { card.type(false, text) }
                        }
                        AppText {
                            id: length
                            objectName: "length-" + card.key
                            property string tip: card.timed ? qsTr("How long this time lasts.") : qsTr("It is on the plan for this night, but without a time.")
                            Accessible.description: tip
                            width: card.timed ? Math.max(88, implicitWidth) : implicitWidth
                            height: Theme.controlHeight
                            verticalAlignment: Text.AlignVCenter
                            soft: true
                            wrapMode: Text.NoWrap
                            text: card.timed ? times.lengthText(card.row.endMs - card.row.startMs) : qsTr("No time yet")
                        }
                        AppButton {
                            id: setButton
                            objectName: "set-" + card.key
                            visible: !card.timed
                            enabled: times.night.open
                            text: qsTr("Set a time")
                            Accessible.name: qsTr("Set a time for %1").arg(card.title)
                            tip: enabled ? qsTr("Gives it a time on this night. You can change it afterwards.") : qsTr("The Sun does not set that night, so no times can be planned.")
                            onClicked: times.add(card.row.object)
                        }
                        AppButton {
                            id: removeButton
                            objectName: "remove-" + card.key
                            quiet: true
                            text: qsTr("Remove")
                            Accessible.name: card.timed ? qsTr("Remove this time") : qsTr("Remove from plan")
                            tip: card.timed ? qsTr("Takes this time off the plan. The object stays on this night.") : qsTr("Takes the object off this night.")
                            onClicked: card.timed ? schedulerService.removeTime(card.row.id) : schedulerService.toggleObject(times.date, card.row.object)
                        }
                    }
                }
                AppText {
                    width: parent.width
                    visible: card.clashing
                    color: Theme.problem
                    font.pixelSize: Theme.textS
                    text: "⚠ " + qsTr("Overlaps with %1.").arg(card.row.clashes.map(times.titleOf).join(", "))
                }
                AppText {
                    objectName: "note-" + card.key
                    width: parent.width
                    visible: card.timed && (card.row.trimmed || card.row.outside)
                    color: Theme.caution
                    font.pixelSize: Theme.textS
                    text: {
                        times.plan.clockRevision
                        if (!card.timed) return ""
                        if (card.row.outside) return times.night.open ? qsTr("This saved time is in daylight. Change it or remove it.") : qsTr("This saved time is in daylight.")
                        return qsTr("Saved as %1–%2, shortened to keep it out of daylight.")
                            .arg(times.plan.fmtTime(card.row.savedStartMs)).arg(times.plan.fmtTime(card.row.savedEndMs))
                    }
                }
                Flow {
                    width: parent.width
                    visible: card.refused !== null
                    spacing: Theme.spaceS
                    AppText {
                        objectName: "why-" + card.key
                        width: Math.min(implicitWidth, parent.width)
                        height: Math.max(implicitHeight, Theme.controlHeight)
                        verticalAlignment: Text.AlignVCenter
                        color: Theme.problem
                        text: card.why
                        Accessible.role: Accessible.AlertMessage
                        Accessible.name: text
                    }
                    AppButton {
                        objectName: "use-" + card.key
                        tip: qsTr("Uses the nearest time that is possible.")
                        visible: card.offers
                        text: {
                            times.plan.clockRevision
                            if (!card.offers || !card.refused) return ""
                            var from = times.plan.fmtTime(card.refused.startMs), until = times.plan.fmtTime(card.refused.endMs)
                            return qsTr("Use %1").arg(from + "–" + until)
                        }
                        onClicked: {
                            if (!card.refused) return
                            card.put(card.refused.startMs, card.refused.endMs)
                            if (card.editsEnd) endBox.start()
                            else startBox.start()
                        }
                    }
                }
            }
        }
    }

    AppButton {
        objectName: "add-time"
        tip: enabled ? qsTr("Puts the object you chose on this night and gives it a time. You can change it afterwards.") : qsTr("The Sun does not set that night, so no times can be planned.")
        visible: times.plan.selectedObj !== null
        enabled: times.night.open
        text: times.plan.selectedObj ? qsTr("Set a time for %1").arg(times.titleOf(times.plan.selectedObj.name)) : ""
        onClicked: times.add(times.plan.selectedObj.name)
    }
}
