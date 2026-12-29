import QtQuick
import QtQuick.Controls
import Meridian

Rectangle {
    id: skyMap

    color: Theme.background

    property real latitude:  0.0
    property real longitude: 0.0
    property int  nightOffset: 0
    readonly property bool hasLocation: (latitude !== 0.0 || longitude !== 0.0)

    property real focusAltDeg: 90.0
    property real focusAzDeg:  0.0
    property real zoom:  1.0
    property bool showGrid: true
    property bool showLabels: true
    property var    chosen: null
    property string chosenNote: ""
    readonly property string selectedName: chosen ? chosen.name : ""
    onChosenChanged: rebuildObjects()

    property double nowMs: Date.now()
    property double displayMs: nowMs
    property bool   displayLive: false
    property var objects: []
    property var stars: []

    signal objectSelected(var entry)

    property string nightLabel: ""
    property var    sectorNames: []
    property var    secondsOf: function(name) { return 0 }
    property var    timeText: function(ms) { return "" }
    property var    typeText: function(type) { return type }
    property var    nameText: function(object) { return object.commonName || object.name }

    function resetView() {
        focusAltDeg = 90.0; focusAzDeg = 0.0; zoom = 1.0
        domeCanvas.requestPaint()
    }

    function rebuildObjects() {
        var list = []
        var model = plannerService.objects
        var n = model.entryCount()
        for (var i = 0; i <= n; i++) {
            var e = i < n ? model.entryAt(i) : skyMap.chosen
            if (!e || (i === n && list.some(function(o) { return o.name === e.name }))) continue
            var integ = skyMap.secondsOf(e.name)
            list.push({
                index: i, moving: i === n ? e : null, name: e.name, commonName: e.commonName, type: e.type,
                raHours: e.raHours, decDeg: e.decDeg, mag: e.mag,
                integ: integ, observed: integ > 0
            })
        }
        var observedTotal = 0
        for (var a = 0; a < list.length; a++) if (list[a].observed) observedTotal++
        var obsIdx = 0
        for (var b = 0; b < list.length; b++) {
            if (list[b].observed) {
                list[b].color = Qt.hsva(obsIdx / Math.max(1, observedTotal), 0.65, 0.95, 1.0)
                obsIdx++
            } else {
                list[b].color = null
            }
        }
        var bright = list.map(function(e, at) { return at }).sort(function(a, b) { return (list[a].mag || 99) - (list[b].mag || 99) })
        for (var r = 0; r < bright.length; r++) list[bright[r]].rank = r
        objects = list
        domeCanvas.requestPaint()
    }

    function loadStars() {
        if (stars.length > 0) return
        var raw = catalogService.brightStars()
        var arr = []
        for (var i = 0; i < raw.length; i++) {
            var s = raw[i]
            var decRad = s[1] * Math.PI / 180
            arr.push({ raDeg: s[0] * 15, sinDec: Math.sin(decRad), cosDec: Math.cos(decRad), mag: s[2] })
        }
        stars = arr
        domeCanvas.requestPaint()
    }

    onVisibleChanged: if (visible) { nowMs = Date.now(); rebuildObjects(); loadStars() }
    onLatitudeChanged:  domeCanvas.requestPaint()
    onLongitudeChanged: domeCanvas.requestPaint()
    onNightOffsetChanged: domeCanvas.requestPaint()
    onSelectedNameChanged: domeCanvas.requestPaint()

    Connections {
        target: plannerService.objects
        function onModelReset() { skyMap.rebuildObjects() }
    }

    Timer {
        interval: 30000; running: skyMap.visible; repeat: true
        onTriggered: { skyMap.nowMs = Date.now(); domeCanvas.requestPaint() }
    }

    Rectangle {
        id: headerBar
        anchors { top: parent.top; left: parent.left; right: parent.right }
        height: 52
        color: Theme.surfaceHigh

        Row {
            anchors { left: parent.left; leftMargin: 16; verticalCenter: parent.verticalCenter }
            visible: implicitWidth + mapButtons.implicitWidth + 48 < headerBar.width
            spacing: 12
            Text {
                textFormat: Text.PlainText
                anchors.verticalCenter: parent.verticalCenter
                text: skyMap.hasLocation
                      ? qsTr("Latitude %1°  ·  Longitude %2°").arg(skyMap.latitude.toFixed(4)).arg(skyMap.longitude.toFixed(4))
                      : qsTr("No location set")
                font.pixelSize: 13
                color: skyMap.hasLocation ? Theme.text : Theme.textSoft
            }
        }

        Row {
            id: mapButtons
            objectName: "skyButtons"
            anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
            spacing: 6
            Button { text: qsTr("Zoom In"); flat: true; implicitHeight: 28
                property string tip: qsTr("Shows a smaller part of the sky, larger. The mouse wheel does the same.")
                Accessible.description: tip
                onClicked: skyMap.zoom = Math.min(8.0, skyMap.zoom * 1.2) }
            Button { text: qsTr("Zoom Out"); flat: true; implicitHeight: 28
                property string tip: qsTr("Shows more of the sky at once. The mouse wheel does the same.")
                Accessible.description: tip
                onClicked: skyMap.zoom = Math.max(0.5, skyMap.zoom / 1.2) }
            Button { text: qsTr("Reset View"); flat: true; implicitHeight: 28
                property string tip: qsTr("Shows the whole sky again, with straight up in the middle.")
                Accessible.description: tip
                onClicked: skyMap.resetView() }
            Button { text: qsTr("Grid"); flat: true; implicitHeight: 28; checkable: true
                property string tip: checked ? qsTr("Hides the horizon and the lines for height and direction.") : qsTr("Shows the horizon and lines for height and direction.")
                Accessible.description: tip
                checked: skyMap.showGrid
                onToggled: skyMap.showGrid = checked }
            Button { text: qsTr("Labels"); flat: true; implicitHeight: 28; checkable: true
                property string tip: checked ? qsTr("Hides the names of objects and directions.") : qsTr("Shows the names of objects and directions.")
                Accessible.description: tip
                checked: skyMap.showLabels
                onToggled: skyMap.showLabels = checked }
        }
    }

    Item {
        id: domeArea
        objectName: "skyDome"
        anchors { top: headerBar.bottom; left: parent.left; right: featurePanel.left; bottom: parent.bottom }
        clip: true

        Canvas {
            id: domeCanvas
            anchors.fill: parent

            property var screenObjects: []
            property string tip: {
                var near = domeMouse.containsMouse ? domeCanvas.nearest(domeMouse.mouseX, domeMouse.mouseY) : null
                return near ? qsTr("%1. Click to choose it on the Tonight pages.").arg(near.label)
                            : qsTr("The sky above you: straight up is in the middle, the horizon is the outer line. Drag to turn it, scroll to zoom, click an object to choose it.")
            }
            Accessible.description: tip
            Accessible.role: Accessible.Graphic
            Accessible.name: qsTr("The sky above you")
            property bool interacting: false
            readonly property real scaleFactor:
                (Math.min(width, height) / 2 - 44) / (Math.PI / 2) * skyMap.zoom

            property real wfa: skyMap.focusAltDeg
            property real wfz: skyMap.focusAzDeg
            property real wz:  skyMap.zoom
            property bool wg:  skyMap.showGrid
            property bool wl:  skyMap.showLabels
            property var  wobj: skyMap.objects
            property var  wstars: skyMap.stars
            property double wnow: skyMap.nowMs
            onWfaChanged: requestPaint()
            onWfzChanged: requestPaint()
            onWzChanged:  requestPaint()
            onWgChanged:  requestPaint()
            onWlChanged:  requestPaint()
            onWobjChanged: requestPaint()
            onWstarsChanged: requestPaint()
            onWnowChanged: requestPaint()
            onWidthChanged:  requestPaint()
            onHeightChanged: requestPaint()

            function nearest(mx, my) {
                var best = null, bestD = 16 * 16
                for (var i = 0; i < screenObjects.length; i++) {
                    var s = screenObjects[i]
                    var dx = s.x - mx, dy = s.y - my
                    var d = dx * dx + dy * dy
                    if (d < bestD) { bestD = d; best = s }
                }
                return best
            }

            function selectAt(mx, my) {
                var best = nearest(mx, my)
                if (best) {
                    skyMap.objectSelected(best.name === skyMap.selectedName ? skyMap.chosen : plannerService.objects.entryAt(best.index))
                }
            }

            onPaint: {
                var ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                ctx.fillStyle = "#0b1020"
                ctx.fillRect(0, 0, width, height)
                screenObjects = []
                if (!skyMap.hasLocation) {
                    ctx.fillStyle = "rgba(255,255,255,0.6)"
                    ctx.font = "14px sans-serif"; ctx.textAlign = "center"
                    ctx.fillText(qsTr("No location set — choose one on the Best picks page."),
                                 width / 2, height / 2)
                    return
                }

                var DEG = Math.PI / 180, RAD = 180 / Math.PI
                var lat = skyMap.latitude
                var lon = skyMap.longitude
                var altFrac = Math.max(0, Math.min(1, skyMap.focusAltDeg / 90))
                var cx = width / 2
                var cy = height * (0.5 + (1 - altFrac) * (1 / 6))
                var scale = domeCanvas.scaleFactor
                var cMax = 1.74

                var pxPerDeg = scale * DEG
                var tickStep = 45
                if (skyMap.zoom > 1.2) {
                    var cand = [30, 15, 10, 5, 2, 1]
                    for (var ti = 0; ti < cand.length; ti++)
                        if (cand[ti] * pxPerDeg >= 34) tickStep = cand[ti]
                }

                var night = plannerService.nightFor(lat, lon, skyMap.nightOffset)
                var midnightMs = night.midnightMs
                var jdMid = plannerService.toJD(midnightMs)

                var tSet  = night.dark ? (night.sunsetMs - midnightMs) / 3600000 : -0.5
                var tRise = night.dark ? (night.sunriseMs - midnightMs) / 3600000 : 0.5

                var tNow = (skyMap.nowMs - midnightMs) / 3600000
                var withinNight = night.dark && tNow >= tSet && tNow <= tRise
                var tShow = withinNight ? tNow : (tSet + tRise) / 2
                var jdShow = jdMid + tShow / 24.0
                skyMap.displayMs = midnightMs + tShow * 3600000
                skyMap.displayLive = withinNight

                var latRad = lat * DEG, sinLat = Math.sin(latRad), cosLat = Math.cos(latRad)
                var lstDeg = plannerService.lst(jdShow, lon)

                var alt0 = skyMap.focusAltDeg * DEG
                var az0  = skyMap.focusAzDeg * DEG
                var sinA0 = Math.sin(alt0), cosA0 = Math.cos(alt0)

                function proj(altDeg, azDeg) {
                    var alt = altDeg * DEG, az = azDeg * DEG
                    var dAz = az - az0
                    var sa = Math.sin(alt), ca = Math.cos(alt)
                    var cosc = Math.max(-1, Math.min(1, sinA0 * sa + cosA0 * ca * Math.cos(dAz)))
                    var c = Math.acos(cosc)
                    var k = (c < 1e-6) ? 1 : c / Math.sin(c)
                    var X = k * ca * Math.sin(dAz)
                    var Y = k * (cosA0 * sa - sinA0 * ca * Math.cos(dAz))
                    return { x: cx + scale * X, y: cy - scale * Y, c: c }
                }

                function strokeSky(samples) {
                    ctx.beginPath()
                    var drawing = false
                    for (var i = 0; i < samples.length; i++) {
                        var p = proj(samples[i][0], samples[i][1])
                        if (p.c > cMax) { drawing = false; continue }
                        if (!drawing) { ctx.moveTo(p.x, p.y); drawing = true }
                        else ctx.lineTo(p.x, p.y)
                    }
                    ctx.stroke()
                }

                function drawPath(raHours, decDeg, strokeColor, lw) {
                    ctx.strokeStyle = strokeColor; ctx.lineWidth = lw; ctx.setLineDash([])
                    ctx.beginPath()
                    var drawing = false
                    var steps = 160
                    for (var s = 0; s <= steps; s++) {
                        var h = tSet + (tRise - tSet) * s / steps
                        var lstH = plannerService.lst(jdMid + h / 24.0, lon)
                        var palt = plannerService.altitudeDeg(raHours, decDeg, lat, lstH)
                        if (palt < 0) { drawing = false; continue }
                        var paz = plannerService.azimuthDeg(raHours, decDeg, lat, lstH)
                        var pp = proj(palt, paz)
                        if (pp.c > cMax) { drawing = false; continue }
                        if (!drawing) { ctx.moveTo(pp.x, pp.y); drawing = true }
                        else ctx.lineTo(pp.x, pp.y)
                    }
                    ctx.stroke()
                }

                function eqProj(raDeg, decDeg) {
                    var decRad = decDeg * DEG
                    var haRad = (lstDeg - raDeg) * DEG
                    var cosHa = Math.cos(haRad)
                    var sinDec = Math.sin(decRad), cosDec = Math.cos(decRad)
                    var sinAlt = Math.max(-1, Math.min(1, sinLat * sinDec + cosLat * cosDec * cosHa))
                    var altDeg = Math.asin(sinAlt) * RAD
                    var azDeg = Math.atan2(Math.sin(haRad), cosHa * sinLat - (sinDec / cosDec) * cosLat) * RAD + 180
                    var r = proj(altDeg, azDeg)
                    r.alt = altDeg
                    return r
                }

                function eqLabel(txt, x, y) {
                    ctx.lineWidth = 3; ctx.strokeStyle = "rgba(0,0,0,0.65)"
                    ctx.strokeText(txt, x, y)
                    ctx.fillText(txt, x, y)
                }

                if (skyMap.showGrid) {
                    ctx.setLineDash([2, 4])
                    for (var ringAlt = 15; ringAlt <= 75; ringAlt += 15) {
                        ctx.strokeStyle = "rgba(255,255,255,0.10)"; ctx.lineWidth = 0.5
                        var ring = []
                        for (var ra = 0; ra <= 360; ra += 3) ring.push([ringAlt, ra])
                        strokeSky(ring)
                    }
                    for (var spokeAz = 0; spokeAz < 360; spokeAz += tickStep) {
                        var meridian = (spokeAz === 0 || spokeAz === 180)
                        var cardSpoke = (spokeAz % 45 === 0)
                        ctx.setLineDash(meridian ? [] : [2, 4])
                        ctx.lineWidth = meridian ? 1.0 : (cardSpoke ? 0.6 : 0.4)
                        ctx.strokeStyle = meridian ? "rgba(255,255,255,0.22)"
                                                   : (cardSpoke ? "rgba(255,255,255,0.12)" : "rgba(255,255,255,0.07)")
                        var spoke = []
                        for (var sa2 = 0; sa2 <= 88; sa2 += 2) spoke.push([sa2, spokeAz])
                        strokeSky(spoke)
                    }
                    ctx.setLineDash([])
                }

                ctx.strokeStyle = "rgba(255,255,255,0.55)"
                ctx.lineWidth = 1.5; ctx.setLineDash([])
                var horizon = []
                for (var hz = 0; hz <= 360; hz += 2) horizon.push([0, hz])
                strokeSky(horizon)

                if (!domeCanvas.interacting && skyMap.stars.length > 0) {
                    ctx.fillStyle = "#ffffff"
                    var starScale = Math.min(1, scaleFactor * Math.PI / 2 / 300)
                    var faintest = 6.5 - Math.max(0, 1 - starScale) * 3.5
                    for (var si = 0; si < skyMap.stars.length; si++) {
                        var st = skyMap.stars[si]
                        if (st.mag > faintest) continue
                        var haRad = (lstDeg - st.raDeg) * DEG
                        var cosHa = Math.cos(haRad)
                        var sinAlt = sinLat * st.sinDec + cosLat * st.cosDec * cosHa
                        if (sinAlt < 0) continue
                        var altDeg = Math.asin(sinAlt) * RAD
                        var azDeg = Math.atan2(Math.sin(haRad),
                                               cosHa * sinLat - (st.sinDec / st.cosDec) * cosLat) * RAD + 180
                        var sp = proj(altDeg, azDeg)
                        if (sp.c > cMax) continue
                        var r = Math.max(0.4, (6.0 - st.mag) * 0.45 * starScale)
                        ctx.globalAlpha = Math.max(0.35, Math.min(1.0, (6.5 - st.mag) / 6.0))
                        ctx.beginPath(); ctx.arc(sp.x, sp.y, r, 0, 2 * Math.PI); ctx.fill()
                    }
                    ctx.globalAlpha = 1.0
                }

                if (skyMap.showGrid) {
                    var decStep = 30, raStepDeg = 30
                    if (skyMap.zoom > 4)      { decStep = 10; raStepDeg = 15 }
                    else if (skyMap.zoom > 2) { decStep = 15; raStepDeg = 15 }
                    var gridCol = "rgba(120,180,255,0.18)"
                    var eqCol   = "rgba(120,180,255,0.40)"
                    var labCol  = "rgba(160,205,255,0.90)"
                    var mgn = 13
                    ctx.font = "bold 10px sans-serif"; ctx.textBaseline = "middle"

                    for (var dc = -60; dc <= 80; dc += decStep) {
                        ctx.strokeStyle = (dc === 0) ? eqCol : gridCol
                        ctx.lineWidth = (dc === 0) ? 1.0 : 0.6
                        ctx.setLineDash((dc === 0) ? [] : [3, 4])
                        ctx.beginPath()
                        var drawing = false, lpt = null, rpt = null
                        for (var ra = 0; ra <= 360; ra += 3) {
                            var pp = eqProj(ra, dc)
                            if (pp.c > cMax) { drawing = false; continue }
                            if (!drawing) { ctx.moveTo(pp.x, pp.y); drawing = true } else ctx.lineTo(pp.x, pp.y)
                            if (pp.alt >= 0 && pp.x >= 0 && pp.x <= width && pp.y >= 0 && pp.y <= height) {
                                if (lpt === null || pp.x < lpt.x) lpt = pp
                                if (rpt === null || pp.x > rpt.x) rpt = pp
                            }
                        }
                        ctx.stroke()
                        var decLbl = (dc > 0 ? "+" : "") + dc + "°"
                        ctx.fillStyle = labCol
                        if (lpt) { ctx.textAlign = "left";  eqLabel(decLbl, Math.max(mgn, lpt.x), lpt.y) }
                        if (rpt && (!lpt || rpt.x - lpt.x > 40)) { ctx.textAlign = "right"; eqLabel(decLbl, Math.min(width - mgn, rpt.x), rpt.y) }
                    }

                    for (var raM = 0; raM < 360; raM += raStepDeg) {
                        ctx.strokeStyle = gridCol; ctx.lineWidth = 0.6; ctx.setLineDash([3, 4])
                        ctx.beginPath()
                        var drw = false, tpt = null, bpt = null
                        for (var dd = -60; dd <= 88; dd += 3) {
                            var qp = eqProj(raM, dd)
                            if (qp.c > cMax) { drw = false; continue }
                            if (!drw) { ctx.moveTo(qp.x, qp.y); drw = true } else ctx.lineTo(qp.x, qp.y)
                            if (qp.alt >= 0 && qp.x >= 0 && qp.x <= width && qp.y >= 0 && qp.y <= height) {
                                if (tpt === null || qp.y < tpt.y) tpt = qp
                                if (bpt === null || qp.y > bpt.y) bpt = qp
                            }
                        }
                        ctx.stroke()
                        var raLbl = (raM / 15) + "h"
                        ctx.fillStyle = labCol; ctx.textAlign = "center"
                        if (tpt) eqLabel(raLbl, tpt.x, Math.max(mgn, tpt.y))
                        if (bpt && (!tpt || bpt.y - tpt.y > 28)) eqLabel(raLbl, bpt.x, Math.min(height - mgn, bpt.y))
                    }
                    ctx.setLineDash([]); ctx.textBaseline = "alphabetic"
                }

                ctx.textAlign = "center"; ctx.textBaseline = "bottom"
                var cardNames = skyMap.sectorNames
                for (var az = 0; az < 360; az += tickStep) {
                    var cp = proj(0, az)
                    if (cp.c > cMax) continue
                    if (cp.x < 2 || cp.x > width - 2) continue
                    var up = proj(2, az)
                    var ux = up.x - cp.x, uy = up.y - cp.y
                    var ul = Math.max(1, Math.sqrt(ux * ux + uy * uy))
                    ux /= ul; uy /= ul
                    var card = (az % 45 === 0)
                    var tick = card ? 7 : 4
                    ctx.setLineDash([])
                    ctx.strokeStyle = "rgba(255,255,255,0.45)"; ctx.lineWidth = card ? 1.2 : 0.6
                    ctx.beginPath(); ctx.moveTo(cp.x, cp.y)
                    ctx.lineTo(cp.x + ux * tick, cp.y + uy * tick); ctx.stroke()
                    var lx = cp.x + ux * (tick + 2), ly = cp.y + uy * (tick + 2)
                    if (card) {
                        var nm = cardNames[Math.round(az / 45) % 8] || ""
                        ctx.font = (az % 90 === 0) ? "bold 14px sans-serif" : "bold 11px sans-serif"
                        ctx.fillStyle = (az % 90 === 0) ? "rgba(255,255,255,0.90)" : "rgba(255,255,255,0.70)"
                        ctx.fillText(nm, lx, ly)
                    } else {
                        ctx.font = "bold 9px sans-serif"; ctx.fillStyle = "rgba(255,255,255,0.65)"
                        ctx.fillText(az + "°", lx, ly)
                    }
                }
                ctx.textBaseline = "alphabetic"

                var lstNow = plannerService.lst(jdShow, lon)

                skyMap.objects.forEach(function(one) {
                    if (!one.moving) return
                    var place = plannerService.placeAt(one.moving, (jdShow - 2440587.5) * 86400000)
                    one.raHours = place.x
                    one.decDeg = place.y
                })

                var selDec = null, selRa = 0, selColor = "#ffd060"
                for (var pi = 0; pi < skyMap.objects.length; pi++) {
                    var po = skyMap.objects[pi]
                    if (po.name === skyMap.selectedName) {
                        selDec = po.decDeg; selRa = po.raHours
                        if (po.color) selColor = po.color.toString()
                        continue
                    }
                    if (po.observed) drawPath(po.raHours, po.decDeg, po.color.toString(), 1.4)
                }
                if (selDec !== null) drawPath(selRa, selDec, selColor, 2.8)

                var domeShare = Math.min(1, scaleFactor * Math.PI / 2 / 300)
                var shown = skyMap.objects.length * domeShare * domeShare
                for (var oi = 0; oi < skyMap.objects.length; oi++) {
                    var o = skyMap.objects[oi]
                    if (o.rank > shown && !o.observed && o.name !== skyMap.selectedName) continue
                    var alt = plannerService.altitudeDeg(o.raHours, o.decDeg, lat, lstNow)
                    if (alt < 0) continue
                    var azv = plannerService.azimuthDeg(o.raHours, o.decDeg, lat, lstNow)
                    var p = proj(alt, azv)
                    if (p.c > cMax) continue
                    if (p.x < -20 || p.x > width + 20 || p.y < -20 || p.y > height + 20) continue

                    var isSel = (o.name === skyMap.selectedName)
                    var dotR = o.observed ? (3 + Math.min(6, Math.sqrt(o.integ / 3600))) : Math.max(0.6, 1.3 * domeShare)
                    var oCol = o.color ? o.color.toString() : (isSel ? selColor : "rgba(255,255,255,0.45)")

                    ctx.fillStyle = o.observed ? oCol : "rgba(150,170,190,0.42)"
                    ctx.beginPath(); ctx.arc(p.x, p.y, dotR, 0, 2 * Math.PI); ctx.fill()

                    if (isSel) {
                        ctx.strokeStyle = oCol; ctx.lineWidth = 2
                        ctx.beginPath(); ctx.arc(p.x, p.y, dotR + 5, 0, 2 * Math.PI); ctx.stroke()
                    }

                    if (skyMap.showLabels && (o.observed || isSel)) {
                        ctx.fillStyle = isSel ? oCol : "rgba(255,255,255,0.85)"
                        ctx.font = isSel ? "bold 11px sans-serif" : "10px sans-serif"
                        ctx.textAlign = "left"
                        var nm = skyMap.nameText(o)
                        ctx.fillText(nm, p.x + dotR + 3, p.y + 3)
                    }

                    screenObjects.push({ x: p.x, y: p.y, name: o.name, index: o.index, label: skyMap.nameText(o) })
                }
            }

            MouseArea {
                id: domeMouse
                anchors.fill: parent
                hoverEnabled: true
                property real lastX: 0
                property real lastY: 0
                property bool dragging: false
                cursorShape: Qt.OpenHandCursor
                onPressed: function(mouse) { lastX = mouse.x; lastY = mouse.y; dragging = false }
                onPositionChanged: function(mouse) {
                    if (pressed) {
                        var dx = mouse.x - lastX, dy = mouse.y - lastY
                        if (Math.abs(dx) + Math.abs(dy) > 3) { dragging = true; domeCanvas.interacting = true }
                        var deg = (1.0 / domeCanvas.scaleFactor) * 180 / Math.PI
                        var fa = skyMap.focusAltDeg + dy * deg
                        skyMap.focusAltDeg = Math.max(0, Math.min(90, fa))
                        var fz = skyMap.focusAzDeg - dx * deg
                        skyMap.focusAzDeg = ((fz % 360) + 360) % 360
                        lastX = mouse.x; lastY = mouse.y
                    }
                }
                onReleased: function(mouse) {
                    domeCanvas.interacting = false
                    if (!dragging) domeCanvas.selectAt(mouse.x, mouse.y)
                    else domeCanvas.requestPaint()
                }
                onWheel: function(wheel) {
                    var f = wheel.angleDelta.y > 0 ? 1.15 : 0.87
                    skyMap.zoom = Math.max(0.5, Math.min(8.0, skyMap.zoom * f))
                    domeCanvas.interacting = true
                    zoomSettle.restart()
                    wheel.accepted = true
                }
            }

            Timer {
                id: zoomSettle
                interval: 180; repeat: false
                onTriggered: { domeCanvas.interacting = false; domeCanvas.requestPaint() }
            }
        }
    }

    Rectangle {
        id: featurePanel
        anchors { top: headerBar.bottom; right: parent.right; bottom: parent.bottom }
        width: Math.min(300, skyMap.width * 0.45)
        color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.04)

        Rectangle {
            anchors { top: parent.top; left: parent.left; bottom: parent.bottom }
            width: 1; color: Theme.line
        }

        property var selObj: {
            var name = skyMap.selectedName
            if (!name) return null
            var list = skyMap.objects
            for (var i = 0; i < list.length; i++) if (list[i].name === name) return list[i]
            return null
        }

        Flickable {
            anchors { fill: parent; leftMargin: 1 }
            contentWidth: width
            contentHeight: panelColumn.height + 40
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }

            Column {
                id: panelColumn
                x: 19; y: 20
                width: parent.width - 39
                spacing: 12

                Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.WordWrap
                       text: qsTr("%1, sunset to sunrise").arg(skyMap.nightLabel)
                       font.pixelSize: 12; font.bold: true; color: Theme.textSoft }
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    text: {
                        var time = skyMap.timeText(skyMap.displayMs)
                        var stars = skyMap.stars.length.toLocaleString(Qt.locale(), "f", 0)
                        return skyMap.displayLive ? qsTr("Live now, %1  ·  %2 stars").arg(time).arg(stars)
                                                  : qsTr("Middle of the night, %1  ·  %2 stars").arg(time).arg(stars)
                    }
                    wrapMode: Text.WordWrap
                    font.pixelSize: 13; color: Theme.text
                }
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    text: qsTr("Centre %1° high · direction %2° · %3×").arg(Math.round(skyMap.focusAltDeg)).arg(Math.round(skyMap.focusAzDeg)).arg(skyMap.zoom.toFixed(1))
                    property string tip: qsTr("The middle of the picture. 90° high is straight up. Direction 0° is north, 90° east, 180° south and 270° west. The last number is the zoom.")
                    Accessible.description: tip
                    wrapMode: Text.WordWrap
                    font.pixelSize: 12; color: Theme.textSoft
                }

                Rectangle { width: parent.width; height: 1; color: Theme.line }

                Text { text: qsTr("Selected Object"); font.pixelSize: 12; font.bold: true; color: Theme.textSoft }
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    text: featurePanel.selObj
                          ? skyMap.nameText(featurePanel.selObj)
                          : qsTr("Click an object on the dome")
                    font.pixelSize: 15; font.bold: true; color: Theme.text
                    wrapMode: Text.WordWrap
                }
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    visible: featurePanel.selObj !== null
                    text: featurePanel.selObj
                          ? skyMap.typeText(featurePanel.selObj.type) + "  ·  "
                            + (featurePanel.selObj.observed ? qsTr("%1 h photographed").arg((featurePanel.selObj.integ / 3600).toFixed(1)) : qsTr("not photographed yet"))
                          : ""
                    font.pixelSize: 13; color: Theme.textSoft
                    wrapMode: Text.WordWrap
                }
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    visible: skyMap.chosenNote !== ""
                    text: skyMap.chosenNote
                    font.pixelSize: 13; color: Theme.caution
                    wrapMode: Text.WordWrap
                }
                Text {
                    width: parent.width
                    visible: featurePanel.selObj !== null && skyMap.chosenNote === ""
                    text: qsTr("Its path across the sky is highlighted, and it is chosen on the other Tonight pages too.")
                    font.pixelSize: 12; color: Theme.textSoft
                    wrapMode: Text.WordWrap
                }

                Rectangle { width: parent.width; height: 1; color: Theme.line }

                Text { text: qsTr("Legend"); font.pixelSize: 12; font.bold: true; color: Theme.textSoft }
                Row {
                    spacing: 8
                    Rectangle { width: 8; height: 8; radius: 4; color: "white"; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("Star — brighter = larger"); font.pixelSize: 12; color: Theme.text
                           width: Math.min(implicitWidth, panelColumn.width - x); wrapMode: Text.WordWrap
                           anchors.verticalCenter: parent.verticalCenter }
                }
                Row {
                    spacing: 8
                    Rectangle { width: 7; height: 7; radius: 3.5; color: Qt.rgba(0.59, 0.67, 0.75, 0.6)
                                anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("Catalogue object, up now"); font.pixelSize: 12; color: Theme.text
                           width: Math.min(implicitWidth, panelColumn.width - x); wrapMode: Text.WordWrap
                           anchors.verticalCenter: parent.verticalCenter }
                }
                Row {
                    spacing: 8
                    Rectangle { width: 10; height: 10; radius: 5; color: Qt.hsva(0.55, 0.65, 0.95, 1)
                                anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("Imaged target — own colour + path"); font.pixelSize: 12; color: Theme.text
                           width: Math.min(implicitWidth, panelColumn.width - x); wrapMode: Text.WordWrap
                           anchors.verticalCenter: parent.verticalCenter }
                }
                Row {
                    spacing: 8
                    Rectangle { width: 12; height: 12; radius: 6; color: "transparent"
                                border.color: "#ffd060"; border.width: 2
                                anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("Selected object"); font.pixelSize: 12; color: Theme.text
                           width: Math.min(implicitWidth, panelColumn.width - x); wrapMode: Text.WordWrap
                           anchors.verticalCenter: parent.verticalCenter }
                }

                Rectangle { width: parent.width; height: 1; color: Theme.line }

                Text {
                    width: parent.width
                    text: qsTr("Drag to re-centre the sky · scroll to zoom · click an object to choose it. Stars and positions update live for your location.")
                    font.pixelSize: 12; color: Theme.textSoft
                    wrapMode: Text.WordWrap
                }
            }
        }
    }
}
