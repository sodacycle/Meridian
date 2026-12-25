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

    property var watchObj:    skyCanvas.plan.selectedObj
    property int watchNight:  skyCanvas.plan.nightOffset
    property real watchLat:   skyCanvas.plan.latitude
    property real watchLon:   skyCanvas.plan.longitude
    property bool watchClock: skyCanvas.plan.clockLocal

    property real focusAz: 0
    property real zoom: 1.0
    property bool needCenter: true
    property real projScale: 100
    property var  viewSectors: skyCanvas.plan.viewSectors

    onWatchObjChanged:   { needCenter = true; Qt.callLater(requestPaint) }
    onWatchNightChanged: { needCenter = true; Qt.callLater(requestPaint) }
    onWatchLatChanged:   Qt.callLater(requestPaint)
    onWatchLonChanged:   Qt.callLater(requestPaint)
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

        var o = skyCanvas.plan.selectedObj
        if (!o || !skyCanvas.plan.hasLocation || height < 40) return

        var DEG = Math.PI / 180, RAD = 180 / Math.PI
        var lat = skyCanvas.plan.latitude
        var lon = skyCanvas.plan.longitude
        var bottomAxisH = 16
        var topMargin = 12
        var cx = width / 2
        var cy = height - bottomAxisH
        var scaleY = (cy - topMargin) / (Math.PI / 2)
        var band = azBand()
        var scaleX = Math.max(scaleY, band ? width / (band.span * DEG) : 0) * skyCanvas.zoom
        var cMax = 2.0
        projScale = scaleX

        var transitAz  = plannerService.azimuthDeg(0, o.decDeg, lat, 0)
        if (needCenter) {
            skyCanvas.focusAz = ((transitAz % 360) + 360) % 360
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
        function say(text) {
            ctx.fillStyle = Theme.textSoft.toString()
            ctx.font = "12px sans-serif"; ctx.textAlign = "center"
            ctx.fillText(text, cx, topMargin + 8)
        }
        if (viewSectors.indexOf(true) < 0) {
            say(qsTr("No directions are turned on in My view."))
            return
        }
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
        function drawPath(steps, altOf, azOf, color, lw) {
            ctx.strokeStyle = color; ctx.lineWidth = lw; ctx.setLineDash([])
            ctx.beginPath()
            var drawing = false, seen = false
            for (var n = 0; n <= steps; n++) {
                var palt = altOf(n), paz = azOf(n)
                if (palt < 0 || !shows(paz)) { drawing = false; continue }
                var pp = proj(palt, paz)
                if (pp.c > cMax) { drawing = false; continue }
                if (!drawing) { ctx.moveTo(pp.x, pp.y); drawing = true }
                else ctx.lineTo(pp.x, pp.y)
                seen = true
            }
            ctx.stroke()
            return seen
        }

        var night    = plannerService.nightFor(lat, lon, skyCanvas.plan.nightOffset)
        var jdMid    = plannerService.toJD(night.midnightMs)
        function clockAt(h) { return skyCanvas.plan.fmtTime(night.midnightMs + h * 3600000) }
        function altAt(h) {
            return plannerService.altitudeDeg(o.raHours, o.decDeg, lat,
                                              plannerService.lst(jdMid + h / 24.0, lon))
        }
        function azAt(h) {
            return plannerService.azimuthDeg(o.raHours, o.decDeg, lat,
                                             plannerService.lst(jdMid + h / 24.0, lon))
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

        ctx.fillStyle = Theme.textSoft.toString(); ctx.font = "9px sans-serif"; ctx.textAlign = "left"
        if (shows(skyCanvas.focusAz)) for (var labAlt = 15; labAlt <= 75; labAlt += 15) {
            var lp = proj(labAlt, skyCanvas.focusAz)
            ctx.fillText(labAlt + "°", cx + 3, lp.y + 3)
        }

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

        if (!night.dark) {
            say(qsTr("It does not get dark there that night."))
            return
        }
        var tSet  = (night.duskMs - night.midnightMs) / 3600000
        var tRise = (night.dawnMs - night.midnightMs) / 3600000

        var maxNightAlt = -999
        for (var nk = 0; nk <= 48; nk++) {
            var na = altAt(tSet + (tRise - tSet) * nk / 48)
            if (na > maxNightAlt) maxNightAlt = na
        }

        var name = names.titleFor(o.name, o.commonName)
        if (maxNightAlt < 0) {
            say(qsTr("%1 stays below the horizon that night.").arg(name))
            return
        }

        ctx.globalAlpha = 0.35
        drawPath(180, function(n) { return plannerService.altitudeDeg(0, o.decDeg, lat, n * 2) },
                 function(n) { return plannerService.azimuthDeg(0, o.decDeg, lat, n * 2) }, Theme.accent.toString(), 1.2)
        ctx.globalAlpha = 1
        var seen = drawPath(144, function(n) { return altAt(tSet + (tRise - tSet) * n / 144) },
                            function(n) { return azAt(tSet + (tRise - tSet) * n / 144) }, Theme.accent.toString(), 2.5)
        if (!seen) {
            say(qsTr("%1 is not in the directions you can see that night.").arg(name))
            return
        }

        var bestH = null, bestAlt = 0
        for (var b = 0; b <= 288; b++) {
            var bh = tSet + (tRise - tSet) * b / 288, balt = altAt(bh)
            if (balt > bestAlt && shows(azAt(bh))) { bestAlt = balt; bestH = bh }
        }
        if (bestH !== null) {
            var tp = proj(bestAlt, azAt(bestH))
            if (tp.c <= cMax) {
                ctx.fillStyle = Theme.accent.toString()
                ctx.beginPath(); ctx.arc(tp.x, tp.y, 4, 0, 2 * Math.PI); ctx.fill()
                ctx.fillStyle = Theme.text.toString(); ctx.font = "10px sans-serif"; ctx.textAlign = "center"
                ctx.fillText(bestAlt.toFixed(0) + "°  ·  " + clockAt(bestH), tp.x, Math.max(tp.y - 8, topMargin + 4))
            }
        }

        function marker(h, glyph) {
            var ma = altAt(h)
            if (ma < 0 || !shows(azAt(h)) || Math.abs(h - bestH) < 0.5) return
            var mp = proj(ma, azAt(h))
            if (mp.c > cMax) return
            ctx.fillStyle = Theme.text.toString()
            ctx.beginPath(); ctx.arc(mp.x, mp.y, 3, 0, 2 * Math.PI); ctx.fill()
            ctx.font = "10px sans-serif"; ctx.textAlign = "center"
            ctx.fillStyle = Theme.textSoft.toString()
            ctx.fillText(glyph + " " + clockAt(h), mp.x, mp.y - 6)
        }
        marker(tSet, "▲")
        marker(tRise, "▼")
    }

    MouseArea {
        anchors.fill: parent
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
