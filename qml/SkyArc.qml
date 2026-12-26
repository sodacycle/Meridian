import QtQuick
import Meridian

Canvas {
    id: skyCanvas
    required property var plan
    width: parent.width
    height: 240
    visible: !!skyCanvas.plan.selectedObj
    onVisibleChanged: if (visible) Qt.callLater(requestPaint)

    TonightPicksModel { id: names }

    readonly property var  watchObj:   skyCanvas.plan.selectedObj
    readonly property int  watchNight: skyCanvas.plan.nightOffset
    readonly property var  path: {
        skyCanvas.plan.night
        return visible && watchObj && skyCanvas.plan.hasLocation
            ? plannerService.skyPathFor(watchObj, skyCanvas.plan.latitude, skyCanvas.plan.longitude, viewSectors, watchNight) : null
    }
    property int labelSize: 11
    property var labels: []
    property var spots: []
    readonly property string tip: {
        var near = null, best = 12 * 12
        if (pointer.containsMouse) spots.forEach(function(spot) {
            var dx = spot.x - pointer.mouseX, dy = spot.y - pointer.mouseY
            if (dx * dx + dy * dy < best) { best = dx * dx + dy * dy; near = spot }
        })
        return near ? spotText(near)
             : qsTr("Its path across your sky, from the horizon at the bottom to straight up at the top. The line is thick while it is fully dark, thinner in twilight and faint in daylight. Drag to turn, scroll to zoom.")
    }
    Accessible.role: Accessible.Graphic
    Accessible.name: words
    Accessible.description: tip
    onLabelSizeChanged: Qt.callLater(requestPaint)
    onPathChanged:      Qt.callLater(requestPaint)
    property bool watchClock: skyCanvas.plan.clockLocal

    property real focusAz: 0
    property real zoom: 1.0
    property bool needCenter: true
    property real projScale: 100
    property var  viewSectors: skyCanvas.plan.viewSectors

    onWatchObjChanged:   { needCenter = true; Qt.callLater(requestPaint) }
    onWatchNightChanged: { needCenter = true; Qt.callLater(requestPaint) }
    onWatchClockChanged: Qt.callLater(requestPaint)
    property int watchRevision: skyCanvas.plan.clockRevision
    onWatchRevisionChanged: Qt.callLater(requestPaint)
    onWidthChanged:      Qt.callLater(requestPaint)
    onHeightChanged:     Qt.callLater(requestPaint)
    onFocusAzChanged:    Qt.callLater(requestPaint)
    onZoomChanged:       Qt.callLater(requestPaint)
    onViewSectorsChanged: { clampFocusAz(); Qt.callLater(requestPaint) }

    readonly property bool wholeSky: viewSectors.indexOf(false) < 0
    function shows(az) {
        return wholeSky || viewSectors[skyCanvas.plan.sectorOf(az)] === true
    }

    readonly property string words: {
        skyCanvas.plan.clockRevision
        if (!path || !watchObj) return ""
        if (!path.night.dark) return qsTr("It does not get dark there that night.")
        if (viewSectors.indexOf(true) < 0) return qsTr("No directions are turned on in My view.")
        var name = names.titleFor(watchObj.name, watchObj.commonName)
        if (!path.up) return qsTr("%1 stays below the horizon that night.").arg(name)
        if (!path.inView) return qsTr("%1 is not in the directions you can see that night.").arg(name)

        function first(ms) { return skyCanvas.plan.fmtTime(ms) }
        function last(ms)  { return skyCanvas.plan.fmtTime(ms) + skyCanvas.plan.clockSuffix() }
        var all = []
        all.push(!path.fullyDark ? qsTr("It never gets fully dark that night.")
               : path.darkAllDay ? qsTr("It stays fully dark all day.")
               : qsTr("Fully dark from %1 to %2.").arg(first(path.darkFromMs)).arg(last(path.darkUntilMs)))
        if (path.neverSets)       all.push(qsTr("%1 never sets that night.").arg(name))
        else if (path.upAllNight) all.push(qsTr("%1 is up all night.").arg(name))
        else if (path.riseMs > 0 && path.setMs > 0)
            all.push(path.riseMs < path.setMs
                     ? qsTr("%1 rises at %2 and sets at %3.").arg(name).arg(first(path.riseMs)).arg(last(path.setMs))
                     : qsTr("%1 sets at %2 and rises again at %3.").arg(name).arg(first(path.setMs)).arg(last(path.riseMs)))
        else if (path.riseMs > 0) all.push(qsTr("%1 rises at %2.").arg(name).arg(last(path.riseMs)))
        else if (path.setMs > 0)  all.push(qsTr("%1 sets at %2.").arg(name).arg(last(path.setMs)))
        if (path.fullyDark && !path.upInDark) all.push(qsTr("This object is up only in twilight, before or after full darkness."))
        else if (path.fullyDark && !path.inViewInDark) all.push(qsTr("During full darkness, this object is only in directions you turned off in My view."))
        return all.join(" ").replace(/。 /g, "。")
    }

    function markText(kind, time) {
        switch (kind) {
        case "dark":  return qsTr("Fully dark %1", "mark on the path, with a time").arg(time)
        case "light": return qsTr("Getting light %1", "mark on the path, with a time").arg(time)
        case "rise":  return qsTr("Rises %1", "mark on the path, with a time").arg(time)
        case "set":   return qsTr("Sets %1", "mark on the path, with a time").arg(time)
        case "dusk":  return qsTr("Dusk %1", "mark on the path, with a time").arg(time)
        case "dawn":  return qsTr("Dawn %1", "mark on the path, with a time").arg(time)
        }
        return time
    }

    function spotText(spot) {
        var time = skyCanvas.plan.fmtTime(spot.ms) + skyCanvas.plan.clockSuffix(), high = Math.round(spot.alt)
        switch (spot.kind) {
        case "best":  return qsTr("At its highest: %1° above the horizon at %2. The air blurs it least then.").arg(high).arg(time)
        case "dark":  return qsTr("From %1 it is fully dark. The object is %2° above the horizon then.").arg(time).arg(high)
        case "light": return qsTr("Full darkness ends at %1. The object is %2° above the horizon then.").arg(time).arg(high)
        case "rise":  return qsTr("It comes up here at %1.").arg(time)
        case "set":   return qsTr("It goes down here at %1.").arg(time)
        case "dusk":  return qsTr("Dusk, at %1: dark enough for bright objects. It is %2° above the horizon then.").arg(time).arg(high)
        case "dawn":  return qsTr("Dawn, at %1: too light from here on. It is %2° above the horizon then.").arg(time).arg(high)
        }
        return qsTr("%1° above the horizon at %2.").arg(high).arg(time)
    }

    function azBand() {
        var sel = []
        for (var i = 0; i < 8; i++) if (viewSectors[i] === true) sel.push(i * 45)
        if (sel.length === 0 || sel.length === 8) return null
        sel.sort(function(a, b) { return a - b })
        var maxGap = -1, gapStartIdx = 0
        for (var k = 0; k < sel.length; k++) {
            var next = (k + 1 < sel.length) ? sel[k + 1] : sel[0] + 360
            var gap = next - sel[k]
            if (gap > maxGap) { maxGap = gap; gapStartIdx = k }
        }
        var startAz = sel[(gapStartIdx + 1) % sel.length]
        var arcBetweenEnds = 360 - maxGap
        return { center: startAz + arcBetweenEnds / 2, span: arcBetweenEnds + 45 }
    }

    function clampFocusAz() {
        var band = azBand()
        if (!band) { focusAz = ((focusAz % 360) + 360) % 360; return }
        var halfViewDeg = (width / 2) / projScale * 180 / Math.PI
        var d = focusAz - band.center
        while (d >  180) d -= 360
        while (d < -180) d += 360
        var fa = band.center + d
        var lo = band.center - band.span / 2 + halfViewDeg
        var hi = band.center + band.span / 2 - halfViewDeg
        if (lo > hi) fa = band.center
        else if (fa < lo) fa = lo
        else if (fa > hi) fa = hi
        focusAz = fa
    }

    onPaint: {
        var ctx = getContext("2d")
        ctx.clearRect(0, 0, width, height)

        var path = skyCanvas.path
        labels = []
        spots = []
        if (!path || height < 40) return

        var DEG = Math.PI / 180, RAD = 180 / Math.PI
        var bottomAxisH = 16
        var topMargin = 12
        var cx = width / 2
        var cy = height - bottomAxisH
        var scaleY = (cy - topMargin) / (Math.PI / 2)
        var band = azBand()
        var scaleX = Math.max(scaleY, band ? width / (band.span * DEG) : 0) * skyCanvas.zoom
        var cMax = 2.0
        projScale = scaleX

        if (needCenter) {
            skyCanvas.focusAz = path.middleAz
            needCenter = false
            skyCanvas.clampFocusAz()
        }
        var az0 = skyCanvas.focusAz * DEG

        function proj(altDeg, azDeg) {
            var alt = altDeg * DEG, az = azDeg * DEG
            var dAz = az - az0
            var sa = Math.sin(alt), ca = Math.cos(alt)
            var cosc = Math.max(-1, Math.min(1, ca * Math.cos(dAz)))
            var c = Math.acos(cosc)
            var k = (c < 1e-6) ? 1 : c / Math.sin(c)
            return { x: cx + scaleX * k * ca * Math.sin(dAz), y: cy - scaleY * k * sa, c: c }
        }
        if (viewSectors.indexOf(true) < 0) return
        function strokeSky(samples) {
            ctx.beginPath()
            var drawing = false
            for (var i = 0; i < samples.length; i++) {
                var p = proj(samples[i][0], samples[i][1])
                if (p.c > cMax || !shows(samples[i][1])) { drawing = false; continue }
                if (!drawing) { ctx.moveTo(p.x, p.y); drawing = true }
                else ctx.lineTo(p.x, p.y)
            }
            ctx.stroke()
        }
        var line = []
        function drawPath(points, color, lw) {
            ctx.strokeStyle = color; ctx.lineWidth = lw; ctx.setLineDash([])
            ctx.beginPath()
            var drawing = false
            for (var n = 0; n < points.length; n++) {
                var pt = points[n]
                var pp = pt.y >= 0 && shows(pt.x) ? proj(pt.y, pt.x) : null
                if (!pp || pp.c > cMax) { drawing = false; continue }
                line.push(pp)
                if (!drawing) { ctx.moveTo(pp.x, pp.y); drawing = true }
                else ctx.lineTo(pp.x, pp.y)
            }
            ctx.stroke()
        }

        var pxPerDeg = scaleX * DEG
        var tickStep = 45
        if (skyCanvas.zoom > 1.2) {
            var cand = [30, 15, 10, 5, 2, 1]
            for (var ti = 0; ti < cand.length; ti++)
                if (cand[ti] * pxPerDeg >= 30) tickStep = cand[ti]
        }
        var halfSpanDeg = (width / 2) / scaleX * RAD + tickStep
        var azStart = Math.floor((skyCanvas.focusAz - halfSpanDeg) / tickStep) * tickStep

        ctx.setLineDash([2, 4])
        for (var ringAlt = 15; ringAlt <= 75; ringAlt += 15) {
            ctx.strokeStyle = Theme.line.toString(); ctx.lineWidth = 0.5
            var ring = []
            for (var ra = 0; ra <= 360; ra += 3) ring.push([ringAlt, ra])
            strokeSky(ring)
        }

        for (var spk = azStart; spk <= skyCanvas.focusAz + halfSpanDeg; spk += tickStep) {
            var spkMod = ((spk % 360) + 360) % 360
            if (!shows(spkMod)) continue
            var isCardSpoke = (spkMod % 45 === 0)
            var meridian = (spkMod === 0 || spkMod === 180)
            ctx.setLineDash(meridian ? [] : [2, 4])
            ctx.lineWidth = meridian ? 1.0 : (isCardSpoke ? 0.7 : 0.4)
            ctx.strokeStyle = Theme.line.toString()
            var spoke = []
            for (var sa2 = 0; sa2 <= 88; sa2 += 2) spoke.push([sa2, spk])
            strokeSky(spoke)
        }
        ctx.setLineDash([])

        ctx.strokeStyle = Theme.textSoft.toString(); ctx.lineWidth = 1.3
        var horizon = []
        for (var hz = 0; hz <= 360; hz += 2) horizon.push([0, hz])
        strokeSky(horizon)

        var cardNames = skyCanvas.plan.sectorNames
        ctx.textAlign = "center"
        for (var az = azStart; az <= skyCanvas.focusAz + halfSpanDeg; az += tickStep) {
            var azMod = ((az % 360) + 360) % 360
            if (!shows(azMod)) continue
            var cp = proj(0, az)
            if (cp.x < 2 || cp.x > width - 2) continue
            var card = (azMod % 45 === 0)
            ctx.setLineDash([])
            ctx.strokeStyle = Theme.line.toString(); ctx.lineWidth = card ? 1 : 0.5
            ctx.beginPath(); ctx.moveTo(cp.x, cy); ctx.lineTo(cp.x, cy - (card ? 6 : 3)); ctx.stroke()
            if (card) {
                var nm = cardNames[Math.round(azMod / 45) % 8]
                ctx.font = (azMod % 90 === 0) ? "bold 11px sans-serif" : "10px sans-serif"
                ctx.fillStyle = (azMod % 90 === 0) ? Theme.text.toString() : Theme.textSoft.toString()
                ctx.fillText(nm, cp.x, cy + 13)
            } else {
                ctx.font = "8px sans-serif"; ctx.fillStyle = Theme.textSoft.toString()
                ctx.fillText(azMod + "°", cp.x, cy + 12)
            }
        }

        var taken = [], shown = []
        function free(x, y, w, h) {
            if (x < 2 || y < 1 || x + w > width - 2 || y + h > cy - 1) return false
            for (var i = 0; i < taken.length; i++) {
                var t = taken[i]
                if (x < t.x + t.w + 3 && t.x < x + w + 3 && y < t.y + t.h + 1 && t.y < y + h + 1) return false
            }
            return true
        }
        function onLine(x, y, w, h) {
            return line.some(function(p) { return p.x > x - 2 && p.x < x + w + 2 && p.y > y && p.y < y + h })
        }
        function place(text, kind, spots, size, color) {
            ctx.font = size + "px sans-serif"
            var w = Math.ceil(ctx.measureText(text).width), h = Math.ceil(size * 1.25)
            var tries = kind === "height" ? 1 : 2
            for (var i = 0; i < spots.length * tries; i++) {
                var spot = spots[i % spots.length]
                var x = spot[0] - w * spot[2], y = spot[1] - h * spot[3]
                if (!free(x, y, w, h) || (i < spots.length && onLine(x, y, w, h))) continue
                taken.push({ x: x, y: y, w: w, h: h })
                shown.push({ kind: kind, text: text, x: x, y: y, w: w, h: h })
                ctx.textAlign = "left"
                ctx.lineJoin = "round"
                ctx.lineWidth = 3; ctx.strokeStyle = Theme.surface.toString()
                ctx.strokeText(text, x, y + size)
                ctx.fillStyle = color
                ctx.fillText(text, x, y + size)
                return
            }
        }

        if (path.night.dark && path.inView) {
            var accent = Theme.accent.toString(), marks = [], m
            ctx.globalAlpha = 0.35
            drawPath(path.wholeDay, accent, 1.2)
            ctx.globalAlpha = 0.75
            drawPath(path.evening, accent, 1.8)
            drawPath(path.morning, accent, 1.8)
            ctx.globalAlpha = 1
            drawPath(path.dark, accent, 3)

            for (var n = path.marks.length - 1; n >= 0; n--) {
                m = path.marks[n]
                var q = proj(m.alt, m.az)
                if (q.c > cMax || q.x < 3 || q.x > width - 3) continue
                var r = m.kind === "best" ? 4 : 3
                marks.unshift({ kind: m.kind, ms: m.ms, alt: m.alt, x: q.x, y: q.y, r: r })
                taken.push({ x: q.x - r, y: q.y - r, w: 2 * r, h: 2 * r })
                ctx.beginPath(); ctx.arc(q.x, q.y, r, 0, 2 * Math.PI)
                ctx.fillStyle = (m.kind === "best" ? Theme.accent : m.kind === "dusk" || m.kind === "dawn" ? Theme.surface : Theme.text).toString()
                ctx.fill()
                if (m.kind === "dusk" || m.kind === "dawn") {
                    ctx.lineWidth = 1.2; ctx.strokeStyle = Theme.textSoft.toString(); ctx.stroke()
                }
            }
            spots = marks
            for (var k = 0; k < marks.length; k++) {
                m = marks[k]
                var gap = m.r + 4, clock = skyCanvas.plan.fmtTime(m.ms)
                var above = [m.x, m.y - gap, 0.5, 1], below = [m.x, m.y + gap, 0.5, 0]
                var left = [m.x - gap, m.y, 1, 0.5], right = [m.x + gap, m.y, 0, 0.5]
                var upLeft = [m.x - 3, m.y - gap, 1, 1], upRight = [m.x + 3, m.y - gap, 0, 1]
                place(m.kind === "best" ? m.alt.toFixed(0) + "°  ·  " + clock : markText(m.kind, clock), m.kind,
                      m.kind === "best" ? [above, below, upLeft, upRight, left, right]
                      : m.x < cx ? [left, upLeft, right, below, above, upRight] : [right, upRight, left, below, above, upLeft],
                      labelSize, (m.kind === "best" ? Theme.text : Theme.textSoft).toString())
            }
        }

        if (shows(skyCanvas.focusAz)) for (var labAlt = 15; labAlt <= 75; labAlt += 15) {
            var lp = proj(labAlt, skyCanvas.focusAz)
            place(labAlt + "°", "height", [[cx + 3, lp.y, 0, 0.5]], 9, Theme.textSoft.toString())
        }
        labels = shown
    }

    MouseArea {
        id: pointer
        anchors.fill: parent
        hoverEnabled: true
        preventStealing: true
        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
        property real lastX: 0
        onPressed: function(m) { lastX = m.x }
        onPositionChanged: function(m) {
            if (!pressed) return
            var dDeg = (m.x - lastX) / skyCanvas.projScale * 180 / Math.PI
            skyCanvas.focusAz = skyCanvas.focusAz - dDeg
            skyCanvas.clampFocusAz()
            lastX = m.x
        }
        onWheel: function(wheel) {
            if (wheel.angleDelta.y !== 0) {
                var f = wheel.angleDelta.y > 0 ? 1.15 : 0.87
                skyCanvas.zoom = Math.max(1.0, Math.min(12.0, skyCanvas.zoom * f))
            } else if (wheel.angleDelta.x !== 0) {
                skyCanvas.focusAz = skyCanvas.focusAz + (wheel.angleDelta.x > 0 ? 6 : -6)
                skyCanvas.clampFocusAz()
            }
            wheel.accepted = true
        }

    }
}
