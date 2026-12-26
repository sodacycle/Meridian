import QtQuick
import QtQuick.Controls
import QtCore
import Meridian

Item {
    id: plan


    property real latitude:  0.0
    property real longitude: 0.0
    readonly property bool hasLocation: (latitude !== 0.0 || longitude !== 0.0)

    property int nightOffset: 0
    property var selectedObj: null

    property bool clockLocal: true
    property int  clockRevision: 0
    property bool allNightOnly: false
    readonly property var night: plannerService.night
    onAllNightOnlyChanged: plannerService.objects.setAllNightOnly(allNightOnly)

    property var  viewSectors: [true, true, true, true, true, true, true, true]
    property real viewMinAlt:  15
    readonly property var  sectorNames: [qsTr("N", "compass"), qsTr("NE", "compass"), qsTr("E", "compass"), qsTr("SE", "compass"),
                                         qsTr("S", "compass"), qsTr("SW", "compass"), qsTr("W", "compass"), qsTr("NW", "compass")]
    readonly property bool viewAreaActive: viewSectors.indexOf(false) >= 0 || viewMinAlt > 15

    property bool viewFilterEnabled: false

    function toggleSector(i) {
        var a = viewSectors.slice()
        a[i] = !a[i]
        viewSectors = a
    }

    function applyViewFilter() {
        plannerService.setViewFilter(viewSectors, viewMinAlt, viewFilterEnabled)
    }
    onViewFilterEnabledChanged: applyViewFilter()
    onViewSectorsChanged:       if (viewFilterEnabled) applyViewFilter()
    onViewMinAltChanged:        if (viewFilterEnabled) applyViewFilter()
    property int weatherRevision: 0
    property int scheduleRevision: 0

    property string sortCol:    "Mag"
    property bool   sortAsc:    true
    property string searchText: ""

    onSearchTextChanged: plannerService.objects.setFilter(searchText)

    property var    wikiData:    null
    property bool   wikiLoading: false
    property string wikiError:   ""

    property string lookedUp: ""
    onSelectedObjChanged: {
        if (selectedObj && selectedObj.name === lookedUp) return
        lookedUp    = selectedObj ? selectedObj.name : ""
        wikiData    = null
        wikiLoading = false
        wikiError   = ""
        if (selectedObj) {
            wikiLoading = true
            wikiService.lookup(selectedObj.name)
        }
    }

    function applySort() {
        plannerService.objects.sortBy(plan.sortCol, plan.sortAsc)
    }
    function headerClicked(col) {
        if (plan.sortCol === col) {
            plan.sortAsc = !plan.sortAsc
        } else {
            plan.sortCol = col
            plan.sortAsc = (col === "Name" || col === "Type" || col === "Con" || col === "Mag")
        }
        plan.applySort()
    }



    function detailedStartAz() {
        var sx = 0, sy = 0, n = 0
        for (var i = 0; i < 8; i++) {
            if (viewSectors[i] === true) {
                var a = i * 45 * Math.PI / 180
                sx += Math.cos(a); sy += Math.sin(a); n++
            }
        }
        if (n === 0 || Math.sqrt(sx * sx + sy * sy) < 1e-6) return 0
        var az = Math.atan2(sy, sx) * 180 / Math.PI
        return ((az % 360) + 360) % 360
    }


    property var tonightDate: today()
    readonly property string currentNightDateStr: planDateStr(nightDate(nightOffset))

    function today() {
        var parts = hasLocation
            ? worldClock.day(plannerService.nightFor(latitude, longitude, 0).midnightMs - 6 * 3600000).split("-") : []
        if (parts.length === 3) return new Date(Number(parts[0]), Number(parts[1]) - 1, Number(parts[2]))
        var d = new Date()
        return new Date(d.getFullYear(), d.getMonth(), d.getDate())
    }
    function nightDate(offset) {
        return new Date(tonightDate.getFullYear(), tonightDate.getMonth(), tonightDate.getDate() + offset)
    }
    function daysFromTonight(year, month, day) {
        return Math.round((Date.UTC(year, month - 1, day)
                           - Date.UTC(tonightDate.getFullYear(), tonightDate.getMonth(), tonightDate.getDate())) / 86400000)
    }
    function recompute() {
        worldClock.setPlace(latitude, longitude)
        var date = today()
        if (planDateStr(date) !== planDateStr(tonightDate)) tonightDate = date
        plannerService.compute(latitude, longitude, nightOffset)
    }
    function choose(entry) {
        selectedObj = entry && entry.name !== "" ? plannerService.entryFor(entry) : null
    }

    readonly property string selectedNote: {
        plannerService.night; clockRevision
        var why = selectedObj ? plannerService.whyNotUp(selectedObj) : ""
        if (why === "") return ""
        if (why === "bright") return qsTr("It does not get dark there that night.")
        var title = schedulerService.titleOf(selectedObj.name)
        return why === "view" ? qsTr("%1 is not in the part of the sky you chose in My view that night.").arg(title)
                              : qsTr("%1 does not get high enough to photograph that night.").arg(title)
    }

    property var planAnchor: nightDate(0)

    property string calendarDensity: "Compact"
    property Settings kept: Settings {
        category: "planner"
        property alias view: plan.calendarDensity
    }
    readonly property string calViewMode: calendarDensity === "Normal" ? "week"
                                          : (calendarDensity === "Detailed" ? "3day" : "month")
    readonly property int  calColumns:   calViewMode === "3day" ? 3 : 7
    readonly property int  calRowUnit:   70
    readonly property int  calMonthRows: weeksInMonth(planAnchor.getFullYear(), planAnchor.getMonth() + 1)
    readonly property real calGridAreaH: calMonthRows * calRowUnit
    readonly property int  calMaxObjs:   calViewMode === "month" ? 2 : (calViewMode === "week" ? 7 : 12)

    readonly property int firstDay: { clockRevision; return Qt.locale().firstDayOfWeek % 7 }
    readonly property var dayNames: { clockRevision; return [0, 1, 2, 3, 4, 5, 6].map(function(i) { return dayName((firstDay + i) % 7) }) }
    function dayName(day) { return Qt.locale().standaloneDayName(day, Locale.ShortFormat) }
    function shortDate(d) { return d.toLocaleDateString(Qt.locale(), qsTr("d MMM", "date format: day and short month")) }

    function localMidnightUTC() {
        return new Date(plannerService.nightFor(latitude, longitude, nightOffset).midnightMs)
    }

    function nightLabel() {
        clockRevision
        if (nightOffset === 0) return qsTr("Tonight")
        if (nightOffset === 1) return qsTr("Tomorrow")
        return nightDate(nightOffset).toLocaleDateString(Qt.locale(), qsTr("ddd d MMM", "date format: short weekday, day and short month"))
    }

    function daysInMonth(year, month) {
        return new Date(year, month, 0).getDate()
    }

    function firstWeekdayOfMonth(year, month) {
        return (new Date(year, month - 1, 1).getDay() - firstDay + 7) % 7
    }

    function weeksInMonth(year, month) {
        return Math.ceil((firstWeekdayOfMonth(year, month) + daysInMonth(year, month)) / 7)
    }

    function pad2(n) { return (n < 10 ? "0" : "") + n }
    function planDateStr(d) { return d.getFullYear() + "-" + pad2(d.getMonth() + 1) + "-" + pad2(d.getDate()) }
    function startOfWeek(d) {
        var s = new Date(d.getFullYear(), d.getMonth(), d.getDate())
        s.setDate(s.getDate() - (s.getDay() - firstDay + 7) % 7)
        return s
    }

    function planRangeLabel() {
        clockRevision
        var a = planAnchor
        if (calViewMode === "month") return a.toLocaleDateString(Qt.locale(), qsTr("MMMM yyyy", "date format: month and year"))
        if (calViewMode === "week") {
            var s = startOfWeek(a); var e = new Date(s); e.setDate(s.getDate() + 6)
            return shortDate(s) + " – " + shortDate(e)
        }
        var e2 = new Date(a); e2.setDate(a.getDate() + 2)
        return shortDate(a) + " – " + shortDate(e2)
    }

    function planNavigate(dir) {
        var d = new Date(planAnchor)
        if (calViewMode === "month")     { d.setDate(1); d.setMonth(d.getMonth() + dir) }
        else if (calViewMode === "week") d.setDate(d.getDate() + dir * 7)
        else                             d.setDate(d.getDate() + dir * 3)
        plan.planAnchor = d
    }

    function selectScheduledObject(dayOffset, name) {
        plan.nightOffset = dayOffset
        var entry = plannerService.entryNamed(name)
        if (entry.name !== "") plan.selectedObj = entry
    }

    function colorForObject(name) {
        var hash = 0
        for (var i = 0; i < name.length; i++) hash = (hash * 31 + name.charCodeAt(i)) % 360
        return Qt.hsva(hash / 360.0, 0.55, 0.85, 1.0)
    }

    function planDay(d, isOther) {
        return { dayNum: d.getDate(), weekdayName: dayName(d.getDay()),
                 yy: d.getFullYear(), mm: d.getMonth() + 1, dd: d.getDate(),
                 isOtherMonth: isOther, dateStr: planDateStr(d) }
    }

    readonly property var planCalendarDays: {
        clockRevision
        var mode = calViewMode
        var a = planAnchor
        var days = []
        if (mode === "month") {
            var year = a.getFullYear(), month = a.getMonth()
            var firstDow = firstWeekdayOfMonth(year, month + 1)
            var dim = new Date(year, month + 1, 0).getDate()
            var prevDim = new Date(year, month, 0).getDate()
            for (var p = firstDow - 1; p >= 0; p--) days.push(planDay(new Date(year, month - 1, prevDim - p), true))
            for (var dn = 1; dn <= dim; dn++) days.push(planDay(new Date(year, month, dn), false))
            var rem = (7 - ((firstDow + dim) % 7)) % 7
            for (var n = 1; n <= rem; n++) days.push(planDay(new Date(year, month + 1, n), true))
        } else if (mode === "week") {
            var ws = startOfWeek(a)
            for (var w = 0; w < 7; w++) days.push(planDay(new Date(ws.getFullYear(), ws.getMonth(), ws.getDate() + w), false))
        } else {
            for (var t3 = 0; t3 < 3; t3++) days.push(planDay(new Date(a.getFullYear(), a.getMonth(), a.getDate() + t3), false))
        }
        return days
    }

    function fmtMag(mag)  { return (mag === undefined || mag === null || mag >= 99.0) ? "—" : mag.toFixed(1) }
    function fmtSize(sz)  {
        if (!sz || sz <= 0) return "—"
        return sz >= 60 ? (sz / 60).toFixed(1) + "°" : sz.toFixed(1) + "'"
    }
    function fmtAlt(a)    { return a.toFixed(1) + "°" }
    function fmtHours(hours) {
        var total = Math.round(hours * 60), h = Math.floor(total / 60), m = total % 60
        return h === 0 ? qsTr("%1m", "minutes").arg(m) : m === 0 ? qsTr("%1h", "hours").arg(h) : qsTr("%1h %2m", "hours and minutes").arg(h).arg(m)
    }
    function fmtWindow(allNight, hours) {
        return allNight ? qsTr("All night") : hours > 0 ? fmtHours(hours) : "—"
    }
    function fmtTime(ms) {
        clockRevision
        return worldClock.time(ms, !clockLocal)
    }
    function clockSuffix() {
        clockRevision
        return !clockLocal ? " UTC" : worldClock.estimated ? " (" + worldClock.label + ")" : ""
    }
    function fmtVisible(allNight, fromMs, untilMs) {
        return allNight ? qsTr("All night") : fromMs > 0 ? fmtTime(fromMs) + "–" + fmtTime(untilMs) : "—"
    }
    function secondsOf(name) {
        return [name].concat(catalogService.otherNames(name)).reduce(function(sum, one) {
            return sum + targetSummaryModel.integrationSecondsForTarget(one)
        }, 0)
    }

    function recommendedSessionHours(type) {
        if (!type) return { min: 2, max: 5 }
        var t = type.toLowerCase()
        if (t.indexOf("dark nebula")       >= 0) return { min: 2, max:  5 }
        if (t.indexOf("supernova remnant") >= 0) return { min: 5, max: 12 }
        if (t.indexOf("emission nebula")   >= 0) return { min: 4, max: 10 }
        if (t.indexOf("reflection nebula") >= 0) return { min: 3, max:  6 }
        if (t.indexOf("planetary nebula")  >= 0) return { min: 2, max:  4 }
        if (t.indexOf("galaxy")            >= 0) return { min: 4, max:  8 }
        if (t.indexOf("globular cluster")  >= 0) return { min: 2, max:  4 }
        if (t.indexOf("open cluster")      >= 0) return { min: 1, max:  3 }
        if (t.indexOf("nebula")            >= 0) return { min: 3, max:  7 }
        return { min: 2, max: 5 }
    }

    function fmtTotalTime(seconds) {
        if (seconds <= 0) return qsTr("None recorded")
        return fmtHours(seconds / 3600)
    }

    function obsProgressColor(observedSeconds, type) {
        if (observedSeconds <= 0) return Theme.textSoft
        var recMin = recommendedSessionHours(type).min * 3600
        var ratio  = observedSeconds / recMin
        if (ratio >= 1.0) return Theme.good
        if (ratio >= 0.5) return Theme.caution
        return Theme.problem
    }

    function sectorOf(az) {
        return Math.round((((az % 360) + 360) % 360) / 45) % 8
    }

    function azInSweep(az) {
        return viewSectors[sectorOf(az)] === true
    }

    function inView(az, alt) {
        return alt >= viewMinAlt && azInSweep(az)
    }

    function bortleColor(b) {
        if (b <= 0) return Theme.line
        if (b <= 2) return "#1565C0"
        if (b <= 4) return "#2e7d32"
        if (b <= 6) return "#F9A825"
        if (b <= 8) return "#E64A19"
        return "#B71C1C"
    }

    function recommendedWindow(fromMs, bestMs, untilMs) {
        if (!(bestMs > 0)) return qsTr("Not up that night")
        return fmtTime(Math.max(fromMs, bestMs - 3600000)) + " – " + fmtTime(Math.min(untilMs, bestMs + 3600000)) + clockSuffix()
    }

    function fmtRA(raH) {
        var h = Math.floor(raH), m = Math.floor((raH - h) * 60)
        return h + "h " + (m < 10 ? "0" : "") + m + "m"
    }
    function fmtDec(decD) {
        var neg = decD < 0, abs = Math.abs(decD)
        var d = Math.floor(abs), m = Math.floor((abs - d) * 60)
        return (neg ? "−" : "+") + d + "° " + (m < 10 ? "0" : "") + m + "'"
    }
    function fmtTemp(celsius) {
        if (!weatherService.celsius) return (celsius * 9 / 5 + 32).toFixed(0) + "°F"
        return celsius.toFixed(0) + "°C"
    }

    onNightOffsetChanged: { plan.planAnchor = nightDate(nightOffset); recompute() }
    onLatitudeChanged:  recompute()
    onLongitudeChanged: recompute()

    Timer {
        interval: 300000
        repeat: true
        running: true
        onTriggered: {
            var before = plan.night.midnightMs
            var now = plannerService.nightFor(plan.latitude, plan.longitude, plan.nightOffset).midnightMs
            if (plan.hasLocation && Math.abs(now - before) > 3600000) plan.recompute()
        }
    }
    Connections {
        target: worldClock
        function onChanged() { plan.clockRevision++ }
    }
    Connections {
        target: language
        function onChanged() { plan.clockRevision++ }
    }

    Component.onCompleted: {
        latitude  = weatherService.latitude
        longitude = weatherService.longitude
        plan.applySort()
        plan.recompute()
        if (latitude !== 0.0 || longitude !== 0.0) {
            var now = new Date()
            weatherService.fetchWeather(now.getFullYear(), now.getMonth() + 1)
        }
    }

    Connections {
        target: weatherService
        function onLocationChanged() {
            plan.latitude  = weatherService.latitude
            plan.longitude = weatherService.longitude
            var now = new Date()
            weatherService.fetchWeather(now.getFullYear(), now.getMonth() + 1)
        }
        function onWeatherUpdated() { plan.weatherRevision++ }
    }

    Connections {
        target: schedulerService
        function onScheduleChanged() { plan.scheduleRevision++ }
    }

    Connections {
        target: plannerService
        function onReadyChanged() {
            if (plannerService.ready)
                plan.applySort()
        }
        function onNightChanged() { if (plan.selectedObj) plan.choose(plan.selectedObj) }
    }

    Connections {
        target: wikiService
        function onInfoboxReady(data, objectName) {
            if (plan.selectedObj && plan.selectedObj.name === objectName) {
                plan.wikiData    = data
                plan.wikiLoading = false
                plan.wikiError   = ""
            }
        }
        function onLookupFailed(objectName, error) {
            if (plan.selectedObj && plan.selectedObj.name === objectName) {
                plan.wikiData    = null
                plan.wikiLoading = false
                plan.wikiError   = error
            }
        }
    }

    readonly property bool selectedPlanned: {
        scheduleRevision
        return selectedObj !== null && schedulerService.isScheduled(currentNightDateStr, selectedObj.name)
    }
    function togglePlanned() {
        if (selectedObj !== null) schedulerService.toggleObject(currentNightDateStr, selectedObj.name)
    }

    property string kind: ""
    onKindChanged: plannerService.objects.setKind(kind)

    function brightnessWord(mag) {
        return mag >= 99 ? qsTr("Not known") : mag < 8 ? qsTr("Easy to see") : mag < 11 ? qsTr("Needs patience") : qsTr("Very faint")
    }
}
