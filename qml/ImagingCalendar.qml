import QtQuick
import QtQuick.Controls
import QtCore
import Meridian

Rectangle {
    id: root
    height: col.height + 32
    color:        window.sysPal.base
    radius: Theme.radiusM

    signal nightChosen(string target, string date)

    property var anchorDate: { var d = new Date(); d.setHours(0, 0, 0, 0); return d }
    readonly property var usedLocale: localeFor(language.current)
    readonly property int firstDay: usedLocale.firstDayOfWeek % 7
    readonly property var dayNames: [0, 1, 2, 3, 4, 5, 6].map(function(i) { return dayName((firstDay + i) % 7) })
    property var calendarDays: []
    property string activeCatalogFilter: ""
    property string activeTargetFilter: ""

    property string density: "Compact"
    Settings {
        category: "calendar"
        property alias view: root.density
    }
    readonly property string viewMode: density === "Normal" ? "week"
                                       : (density === "Detailed" ? "3day" : "month")

    readonly property int  rowUnit: 80
    readonly property int  columns: viewMode === "3day" ? 3 : 7
    readonly property int  monthRows: weeksInMonth(anchorDate.getFullYear(), anchorDate.getMonth())
    readonly property real gridAreaH: monthRows * rowUnit
    readonly property real cellW: Math.max(1, (width - 32 - (columns - 1) * 2) / columns)
    readonly property real cellH: viewMode === "month" ? (rowUnit - 2) : (gridAreaH - 2)
    readonly property int  maxTargets: viewMode === "month" ? 2 : (viewMode === "week" ? 7 : 14)
    readonly property bool showDayExtras: viewMode !== "month"

    function pad2(n) { return (n < 10 ? "0" : "") + n }
    function dateStrOf(d) { return d.getFullYear() + "-" + pad2(d.getMonth() + 1) + "-" + pad2(d.getDate()) }
    function localeFor(code) { return Qt.locale() }
    function dayName(day) { return usedLocale.standaloneDayName(day, Locale.ShortFormat) }
    function fmtShort(d) { return d.toLocaleDateString(usedLocale, qsTr("MMM d", "date format: short month and day")) }
    function fmtRange(first, last) {
        return qsTr("%1 – %2, %3", "first day, last day, year").arg(fmtShort(first)).arg(fmtShort(last)).arg(last.getFullYear())
    }
    function firstColumn(year, month0) { return (new Date(year, month0, 1).getDay() - firstDay + 7) % 7 }

    function weeksInMonth(year, month0) {
        var dim = new Date(year, month0 + 1, 0).getDate()
        return Math.ceil((firstColumn(year, month0) + dim) / 7)
    }

    function startOfWeek(d) {
        var s = new Date(d.getFullYear(), d.getMonth(), d.getDate())
        s.setDate(s.getDate() - (s.getDay() - firstDay + 7) % 7)
        return s
    }

    function rangeLabel() {
        if (viewMode === "month")
            return qsTr("%1 %2", "month and year")
                   .arg(usedLocale.standaloneMonthName(anchorDate.getMonth(), Locale.LongFormat)).arg(anchorDate.getFullYear())
        if (viewMode === "week") {
            var s = startOfWeek(anchorDate)
            var e = new Date(s); e.setDate(s.getDate() + 6)
            return fmtRange(s, e)
        }
        var e2 = new Date(anchorDate); e2.setDate(anchorDate.getDate() + 2)
        return fmtRange(anchorDate, e2)
    }

    function navigate(dir) {
        var d = new Date(anchorDate)
        if (viewMode === "month")     { d.setDate(1); d.setMonth(d.getMonth() + dir) }
        else if (viewMode === "week") d.setDate(d.getDate() + dir * 7)
        else                          d.setDate(d.getDate() + dir * 3)
        anchorDate = d
        buildCalendar()
        fetchShown()
    }

    function fetchShown() {
        if (visible && calendarDays.length > 0)
            weatherService.fetchWeatherForDateRange(calendarDays[0].dateStr, calendarDays[calendarDays.length - 1].dateStr)
    }
    onVisibleChanged: fetchShown()
    onViewModeChanged: Qt.callLater(fetchShown)

    onDensityChanged: Qt.callLater(buildCalendar)
    onFirstDayChanged: Qt.callLater(buildCalendar)

    function matchesCatalog(targetName, catalog) {
        if (catalog === "") return true
        var t = targetName.toUpperCase().replace(/MOSAIC/g,"").replace(/PANEL/g,"").replace(/-/g," ").trim()
        if (catalog === "Messier")   return t.startsWith("M ")
        if (catalog === "NGC")       return t.startsWith("NGC")
        if (catalog === "IC")        return t.startsWith("IC")
        if (catalog === "Caldwell")  return t.startsWith("CALDWELL")
        if (catalog === "Sharpless") return t.startsWith("SH2") || t.startsWith("SH ")
        if (catalog === "Barnard")   return t.startsWith("BARNARD") || t.startsWith("B ")
        if (catalog === "LDN")       return t.startsWith("LDN")
        if (catalog === "LBN")       return t.startsWith("LBN")
        if (catalog === "Abell")     return t.startsWith("ABELL")
        if (catalog === "PGC")       return t.startsWith("PGC")
        if (catalog === "UGC")       return t.startsWith("UGC")
        if (catalog === "Other")     return !t.startsWith("M ") && !t.startsWith("NGC") &&
            !t.startsWith("IC") && !t.startsWith("CALDWELL") && !t.startsWith("SH") &&
            !t.startsWith("BARNARD") && !t.startsWith("B ") && !t.startsWith("LDN") &&
            !t.startsWith("LBN") && !t.startsWith("ABELL") && !t.startsWith("PGC") &&
            !t.startsWith("UGC")
        return true
    }

    function dayObject(d, isOther, sbd, ebd, gear) {
        var ds = dateStrOf(d)
        var sessions = sbd[ds] || {}
        var wd = weatherService.weatherForDate(ds)
        return {
            dayNumber:    d.getDate(),
            weekday:      d.getDay(),
            moonAge:      weatherService.moonAge(new Date(d.getFullYear(), d.getMonth(), d.getDate(), 23)),
            isOtherMonth: isOther,
            dateStr:      ds,
            sessions:     sessions,
            equipment:    Object.keys(ebd[ds] || {}),
            cameras:      gear[ds] ? Object.keys(gear[ds].cameras) : [],
            filters:      gear[ds] ? Object.keys(gear[ds].filters) : [],
            photos:       gear[ds] ? gear[ds].photos : 0,
            weather:      wd.valid ? wd : null
        }
    }

    property var nights: ({})
    property int nightsRevision: -1

    function buildCalendar() {
        if (nightsRevision !== metadataModel.revision) {
            nights = metadataModel.nightTotals()
            nightsRevision = metadataModel.revision
        }
        var sbd = {}
        var ebd = {}
        var gear = {}
        for (var dp in nights) {
            for (var tg in nights[dp]) {
                if (!matchesCatalog(tg, activeCatalogFilter) || (activeTargetFilter !== "" && tg !== activeTargetFilter)) continue
                var it = nights[dp][tg]
                if (!sbd[dp]) {
                    sbd[dp] = {}
                    ebd[dp] = {}
                    gear[dp] = { cameras: {}, filters: {}, photos: 0 }
                }
                sbd[dp][tg] = it.seconds
                gear[dp].photos += it.photos
                it.cameras.forEach(function(name) { gear[dp].cameras[name] = true })
                it.filters.forEach(function(name) { gear[dp].filters[name] = true })
                it.telescopes.forEach(function(name) { ebd[dp][name] = true })
            }
        }

        var days = []
        if (viewMode === "month") {
            var year = anchorDate.getFullYear()
            var month = anchorDate.getMonth()
            var firstDow = firstColumn(year, month)
            var dim = new Date(year, month + 1, 0).getDate()
            var prevDim = new Date(year, month, 0).getDate()
            for (var p = firstDow - 1; p >= 0; p--)
                days.push(dayObject(new Date(year, month - 1, prevDim - p), true, sbd, ebd, gear))
            for (var dn = 1; dn <= dim; dn++)
                days.push(dayObject(new Date(year, month, dn), false, sbd, ebd, gear))
            var rem = (7 - ((firstDow + dim) % 7)) % 7
            for (var n = 1; n <= rem; n++)
                days.push(dayObject(new Date(year, month + 1, n), true, sbd, ebd, gear))
        } else if (viewMode === "week") {
            var ws = startOfWeek(anchorDate)
            for (var w = 0; w < 7; w++)
                days.push(dayObject(new Date(ws.getFullYear(), ws.getMonth(), ws.getDate() + w), false, sbd, ebd, gear))
        } else {
            for (var t3 = 0; t3 < 3; t3++)
                days.push(dayObject(new Date(anchorDate.getFullYear(), anchorDate.getMonth(),
                                             anchorDate.getDate() + t3), false, sbd, ebd, gear))
        }
        calendarDays = days
    }

    function dayTotalMinutes(dd) {
        var total = 0
        for (var k in dd.sessions) total += dd.sessions[k]
        return Math.round(total / 60)
    }

    Column {
        id: col
        anchors.top:     parent.top
        anchors.left:    parent.left
        anchors.right:   parent.right
        anchors.margins: 16
        spacing: 10

        Row {
            width: parent.width; spacing: 8
            Text {
                textFormat: Text.PlainText
                text: root.activeTargetFilter !== "" ? root.activeTargetFilter : root.activeCatalogFilter === "Other" ? qsTr("Other", "catalog") : root.activeCatalogFilter !== "" ? root.activeCatalogFilter : qsTr("All objects"); font.pixelSize: Theme.textL; font.weight: Font.DemiBold
                color: window.sysPal.windowText
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - densityLabel.width - densityCombo.width - tempBtn.width - 32
            }
            Text {
                textFormat: Text.PlainText
                id: densityLabel; text: qsTr("View", "how much of the calendar to show")
                font.pixelSize: 12; color: window.sysPal.placeholderText
                anchors.verticalCenter: parent.verticalCenter
            }
            ComboBox {
                id: densityCombo
                objectName: "calendarView"
                model: [
                    { label: qsTr("Compact", "calendar view"),  value: "Compact" },
                    { label: qsTr("Normal", "calendar view"),   value: "Normal" },
                    { label: qsTr("Detailed", "calendar view"), value: "Detailed" }
                ]
                textRole: "label"
                valueRole: "value"
                currentIndex: (model, ["Compact", "Normal", "Detailed"].indexOf(root.density))
                font.pixelSize: 12; implicitWidth: 110; implicitHeight: 28
                anchors.verticalCenter: parent.verticalCenter
                property string tip: qsTr("Compact shows a month, Normal a week and Detailed three days. Fewer days show more about each night.")
                Accessible.description: tip
                onActivated: root.density = currentValue
            }
            Button {
                id: tempBtn; text: weatherService.celsius ? "°C / °F" : "°F / °C"
                font.pixelSize: 12; implicitWidth: 80; implicitHeight: 28
                anchors.verticalCenter: parent.verticalCenter
                Accessible.name: qsTr("Celsius or Fahrenheit")
                property string tip: weatherService.celsius ? qsTr("Temperatures are in Celsius. Click for Fahrenheit.") : qsTr("Temperatures are in Fahrenheit. Click for Celsius.")
                Accessible.description: tip
                onClicked: weatherService.toggleUnit()
            }
        }

        Row {
            objectName: "calendarMove"
            width: parent.width; spacing: 0
            Button {
                text: "<"; implicitWidth: 36; implicitHeight: 28
                Accessible.name: qsTr("Earlier")
                property string tip: qsTr("Goes one month, week or three days back.")
                Accessible.description: tip
                onClicked: root.navigate(-1)
            }
            Text {
                textFormat: Text.PlainText
                text: root.rangeLabel()
                color: window.sysPal.windowText; font.pixelSize: 15; font.bold: true
                width: parent.width - 72
                horizontalAlignment: Text.AlignHCenter
                anchors.verticalCenter: parent.verticalCenter
            }
            Button {
                text: ">"; implicitWidth: 36; implicitHeight: 28
                Accessible.name: qsTr("Later")
                property string tip: qsTr("Goes one month, week or three days on.")
                Accessible.description: tip
                onClicked: root.navigate(1)
            }
        }

        Text {
            text: qsTr("Scan your folders to fill the imaging calendar.")
            color: window.sysPal.placeholderText; font.pixelSize: 13
            visible: metadataModel.totalCount === 0
            width: parent.width
        }

        Row {
            spacing: 2
            visible: root.viewMode !== "3day"
            Repeater {
                model: dayNames
                Rectangle {
                    width: root.cellW; height: 26
                    color: window.sysPal.alternateBase; radius: 3
                    Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: modelData
                        color: window.sysPal.windowText; font.pixelSize: 12; font.bold: true }
                }
            }
        }

        Item {
            objectName: "calendarDays"
            width: parent.width; height: root.gridAreaH

            Grid {
                columns: root.columns; spacing: 2
                Repeater {
                    model: calendarDays
                    delegate: Rectangle {
                        required property var modelData
                        property var dd: modelData
                        property bool hasSessions: Object.keys(dd.sessions).length > 0
                        property string tip: hasSessions ? qsTr("You photographed this night. Each bar is one object. Click a bar to see its files.") : qsTr("No photos from this night in your folders.")
                        Accessible.description: tip
                        width: root.cellW; height: root.cellH
                        color: window.sysPal.base
                        border.color: hasSessions ? window.sysPal.highlight : window.sysPal.mid
                        border.width: hasSessions ? 2 : 1
                        radius: 4
                        opacity: dd.isOtherMonth ? 0.4 : 1.0; clip: true
                        Column {
                            anchors.fill: parent; anchors.margins: 4; spacing: 2
                            Row {
                                spacing: 6
                                Text {
                                    textFormat: Text.PlainText
                                    id: dayLabel
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: root.viewMode === "month" ? dd.dayNumber : root.dayName(dd.weekday) + " " + dd.dayNumber
                                    color: window.sysPal.windowText
                                    font.pixelSize: 12; font.bold: true
                                }
                                MoonGlyph {
                                    anchors.verticalCenter: parent.verticalCenter
                                    age: dd.moonAge
                                    south: weatherService.latitude < 0
                                    rim: window.sysPal.placeholderText
                                }
                                WeatherStrip {
                                    anchors.verticalCenter: parent.verticalCenter
                                    weather: hasSessions ? dd.weather : null
                                    humidity: true
                                    size: 11
                                    room: root.cellW - dayLabel.implicitWidth - 36
                                    tint: window.sysPal.windowText
                                }
                            }
                            Repeater {
                                model: Object.keys(dd.sessions).slice(0, root.maxTargets)
                                delegate: Rectangle {
                                    required property string modelData
                                    property string tgt: modelData
                                    property string tip: qsTr("You photographed this for %1 minutes. Click to see the files of this night.").arg(Math.round(dd.sessions[tgt] / 60))
                                    Accessible.description: tip
                                    Accessible.role: Accessible.Button
                                    Accessible.name: tgt
                                    Accessible.onPressAction: root.nightChosen(tgt, dd.dateStr)
                                    width: parent.width; height: 17
                                    color: window.sysPal.highlight; radius: 3
                                    Text {
                                        textFormat: Text.PlainText
                                        anchors.fill: parent; anchors.margins: 2
                                        text: tgt + " – " + Math.round(dd.sessions[tgt]/60) + "m"
                                        color: window.sysPal.highlightedText
                                        font.pixelSize: 11; elide: Text.ElideRight
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    MouseArea {
                                        anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                        onClicked: root.nightChosen(tgt, dd.dateStr)
                                    }
                                }
                            }
                            Text {
                                textFormat: Text.PlainText
                                visible: root.showDayExtras && hasSessions
                                width: parent.width
                                property string tip: qsTr("How long you photographed that night, all objects together, and how many photos that made.")
                                Accessible.description: tip
                                text: "Σ " + qsTr("%1m total").arg(root.dayTotalMinutes(dd)) + "  ·  "
                                      + (dd.photos === 1 ? qsTr("%1 photo") : qsTr("%1 photos")).arg(dd.photos)
                                color: window.sysPal.windowText
                                font.pixelSize: 11; elide: Text.ElideRight
                            }
                            Row {
                                visible: root.showDayExtras && hasSessions && (dd.equipment || []).length > 0
                                property string tip: qsTr("The telescope used that night.")
                                Accessible.description: tip
                                width: parent.width; spacing: 4
                                GlyphIcon { name: "telescope"; width: 13; height: 13; tint: window.sysPal.placeholderText; anchors.verticalCenter: parent.verticalCenter }
                                Text {
                                    textFormat: Text.PlainText
                                    width: parent.width - 17
                                    text: (dd.equipment || []).join(", ")
                                    color: window.sysPal.placeholderText
                                    font.pixelSize: 11; elide: Text.ElideRight
                                }
                            }
                            Row {
                                visible: root.showDayExtras && hasSessions && dd.cameras.length > 0
                                property string tip: qsTr("The camera used that night.")
                                Accessible.description: tip
                                width: parent.width; spacing: 4
                                GlyphIcon { name: "photos"; width: 13; height: 13; tint: window.sysPal.placeholderText; anchors.verticalCenter: parent.verticalCenter }
                                Text {
                                    textFormat: Text.PlainText
                                    width: parent.width - 17
                                    text: dd.cameras.join(", ")
                                    color: window.sysPal.placeholderText
                                    font.pixelSize: 11; elide: Text.ElideRight
                                }
                            }
                            Text {
                                textFormat: Text.PlainText
                                visible: root.showDayExtras && hasSessions && dd.filters.length > 0
                                property string tip: qsTr("A filter lets only some colours of light through.")
                                Accessible.description: tip
                                width: parent.width
                                text: (dd.filters.length === 1 ? qsTr("Filter: %1") : qsTr("Filters: %1")).arg(dd.filters.join(", "))
                                color: window.sysPal.placeholderText
                                font.pixelSize: 11; elide: Text.ElideRight
                            }
                        }
                    }
                }
            }
        }
        Item { width: 1; height: 4 }
    }
    Connections {
        target: weatherService
        function onWeatherUpdated() { buildCalendar() }
        function onLocationChanged() { fetchShown() }
    }
    Connections {
        target: worldClock
        function onChanged() { root.nightsRevision = -1; buildCalendar() }
    }
}
