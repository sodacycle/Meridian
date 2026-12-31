import QtQuick
import Meridian

Item {
    id: overlay

    required property var glow
    property string protecting: ""
    property point middle: Qt.point(0.5, 0.5)

    readonly property var points: glow.points || []
    readonly property var areas: glow.areas || []
    readonly property real dot: Math.max(0.35, Math.min(1, Math.sqrt(width * height / Math.max(1, points.length)) / 30))
    property string kind: ""
    property var chosen: null
    property real nudgeX: 0
    property real nudgeY: 0
    property string awaited: ""
    property bool byMouse: false
    readonly property Item currentItem: {
        var at = place()
        return at < 0 ? null : kind === "area" ? areaItems.itemAt(at) : pointItems.itemAt(at)
    }
    property string tip: qsTr("Click empty sky to measure there too. With the keyboard, Tab goes from one to the next, the arrow keys move it, Delete removes it, Enter adds a point in the middle and Esc goes back to the controls.")

    signal finished()
    signal leaving()

    activeFocusOnTab: true
    Accessible.role: Accessible.Grouping
    Accessible.name: qsTr("Measuring points and protected areas")
    Accessible.description: tip

    function within(value) { return Math.max(0, Math.min(1, value)) }
    function place() {
        if (chosen === null) return -1
        var list = kind === "area" ? areas : points
        for (var i = 0; i < list.length; i++) if (list[i].id === chosen) return i
        return -1
    }
    function choose(what, id) {
        if (kind === what && chosen === id) return
        settle()
        kind = id === null ? "" : what
        chosen = id
    }
    function step(way) {
        var all = areas.map(function(a) { return { kind: "area", id: a.id } }).concat(points.map(function(p) { return { kind: "point", id: p.id } }))
        var at = -1
        for (var i = 0; i < all.length; i++) if (all[i].kind === kind && all[i].id === chosen) at = i
        var next = at < 0 ? (way > 0 ? 0 : all.length - 1) : at + way
        if (next < 0 || next >= all.length) { choose("", null); return false }
        choose(all[next].kind, all[next].id)
        return true
    }
    function settle() {
        patience.stop()
        var x = nudgeX, y = nudgeY, at = place()
        if (at >= 0 && (x !== 0 || y !== 0)) {
            if (kind === "area") glow.moveArea(chosen, x, y)
            else glow.movePoint(chosen, within(points[at].x + x), within(points[at].y + y))
        }
        nudgeX = 0
        nudgeY = 0
    }
    function nudge(x, y, fine) {
        if (place() < 0) return
        var far = fine ? 1 : 6
        nudgeX += x * far / width
        nudgeY += y * far / height
        patience.restart()
    }
    function drop() {
        var at = place()
        if (at < 0) return
        var what = kind, list = what === "area" ? areas : points, id = chosen
        var next = at + 1 < list.length ? list[at + 1].id : at > 0 ? list[at - 1].id : null
        patience.stop()
        nudgeX = 0
        nudgeY = 0
        if (what === "area") glow.removeArea(id)
        else glow.removePoint(id)
        kind = next === null ? "" : what
        chosen = next
    }
    function resize(by) {
        var at = place()
        if (kind !== "area" || at < 0) return
        settle()
        glow.resizeArea(chosen, Math.max(0.01, Math.min(1, sizeOf(areas[at]) * by)))
    }
    function middleOf(area) {
        if (area.x !== undefined && area.y !== undefined) return Qt.point(area.x, area.y)
        var x = 0, y = 0, line = area.outline || []
        for (var i = 0; i < line.length; i++) { x += line[i].x / line.length; y += line[i].y / line.length }
        return Qt.point(x, y)
    }
    function sizeOf(area) {
        if (area.r > 0) return area.r
        var most = 0, line = area.outline || [], m = middleOf(area)
        for (var i = 0; i < line.length; i++) most = Math.max(most, Math.hypot(line[i].x - m.x, (line[i].y - m.y) * height / width))
        return most
    }
    function addPoint(x, y) { awaited = "point"; glow.addPoint(within(x), within(y)); awaited = "" }
    function addCircle(x, y, r) { awaited = "area"; glow.addCircle(within(x), within(y), r); awaited = "" }
    function addOutline(line) { awaited = "area"; glow.addOutline(line); awaited = "" }

    onPointsChanged: if (awaited === "point" && points.length > 0) choose("point", points[points.length - 1].id)
    onAreasChanged: if (awaited === "area" && areas.length > 0) choose("area", areas[areas.length - 1].id)
    onProtectingChanged: takeKeys()
    Component.onCompleted: takeKeys()
    function takeKeys() {
        paper.trail = []
        if (protecting === "") return
        byMouse = true
        forceActiveFocus()
        byMouse = false
    }
    onVisibleChanged: if (!visible) choose("", null)
    onActiveFocusChanged: {
        if (!activeFocus) settle()
        else if (!byMouse && place() < 0) step(1)
    }

    Timer { id: patience; interval: 350; onTriggered: overlay.settle() }

    Keys.onShortcutOverride: function(event) {
        event.accepted = event.key === Qt.Key_Left || event.key === Qt.Key_Right || event.key === Qt.Key_Escape
    }
    Keys.onTabPressed: function(event) { event.accepted = step(event.modifiers & Qt.ShiftModifier ? -1 : 1) }
    Keys.onBacktabPressed: function(event) { event.accepted = step(-1) }
    Keys.onPressed: function(event) {
        var fine = (event.modifiers & Qt.ShiftModifier) !== 0
        event.accepted = true
        if (event.key === Qt.Key_Left) nudge(-1, 0, fine)
        else if (event.key === Qt.Key_Right) nudge(1, 0, fine)
        else if (event.key === Qt.Key_Up) nudge(0, -1, fine)
        else if (event.key === Qt.Key_Down) nudge(0, 1, fine)
        else if (event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace) drop()
        else if (event.key === Qt.Key_Plus || event.key === Qt.Key_Equal) resize(1.1)
        else if (event.key === Qt.Key_Minus) resize(1 / 1.1)
        else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            if (protecting === "") addPoint(middle.x, middle.y)
            else { addCircle(middle.x, middle.y, 0.12); finished() }
        } else if (event.key === Qt.Key_Escape) {
            if (protecting !== "") finished()
            else { choose("", null); leaving() }
        } else event.accepted = false
    }

    component Edge: Rectangle {
        property real x1: 0
        property real y1: 0
        property real x2: 0
        property real y2: 0
        readonly property real far: Math.hypot(x2 - x1, y2 - y1)
        x: (x1 + x2) / 2 - width / 2
        y: (y1 + y2) / 2 - height / 2
        width: far + height / 2
        height: 2
        rotation: Math.atan2(y2 - y1, x2 - x1) * 180 / Math.PI
        antialiasing: true
    }

    MouseArea {
        property point from
        anchors.fill: parent
        onPressed: function(mouse) {
            from = Qt.point(mouse.x, mouse.y)
            overlay.byMouse = true
            overlay.forceActiveFocus()
            overlay.byMouse = false
            overlay.choose("", null)
        }
        onClicked: function(mouse) {
            var moved = mapToItem(null, mouse.x, mouse.y), before = mapToItem(null, from.x, from.y)
            if (Math.hypot(moved.x - before.x, moved.y - before.y) < 6) overlay.addPoint(mouse.x / width, mouse.y / height)
        }
    }

    Repeater {
        id: areaItems
        model: overlay.areas.length
        Item {
            id: area
            required property int index
            readonly property var fact: overlay.areas[index] || ({ id: -1, kind: "circle", x: 0, y: 0, r: 0, outline: [], own: true })
            readonly property bool isChosen: overlay.kind === "area" && overlay.chosen === fact.id
            readonly property bool round: fact.kind !== "free"
            readonly property point mid: overlay.middleOf(fact)
            property real movedX: 0
            property real movedY: 0
            property real scaling: 1
            readonly property real cx: mid.x * overlay.width + movedX + (isChosen ? overlay.nudgeX * overlay.width : 0)
            readonly property real cy: mid.y * overlay.height + movedY + (isChosen ? overlay.nudgeY * overlay.height : 0)
            readonly property real reach: overlay.sizeOf(fact) * overlay.width * scaling
            readonly property var line: round ? [] : (fact.outline || []).map(function(p) {
                return Qt.point((p.x - mid.x) * overlay.width * scaling + width / 2, (p.y - mid.y) * overlay.height * scaling + height / 2)
            })
            readonly property real around: {
                var most = reach
                if (!round) for (var i = 0; i < (fact.outline || []).length; i++)
                    most = Math.max(most, Math.hypot((fact.outline[i].x - mid.x) * overlay.width, (fact.outline[i].y - mid.y) * overlay.height) * scaling)
                return most
            }
            readonly property color ink: isChosen ? Theme.focus : fact.own ? "#f2b85c" : "#8fd6a4"
            readonly property string about: qsTr("Not measured. Drag to move it, pull the edge to resize it, press Delete to remove it.")
            property string tip: grip.over || isChosen ? about : ""
            objectName: "glowArea-" + fact.id
            z: isChosen ? 1 : 0
            x: cx - width / 2
            y: cy - height / 2
            width: 2 * around + 20
            height: width
            Accessible.role: Accessible.Graphic
            Accessible.name: qsTr("Protected area")
            Accessible.description: about

            function spot(x, y) {
                var far = Math.hypot(x - width / 2, y - height / 2)
                if (round) return Math.abs(far - reach) <= (reach > 20 ? 9 : 4) ? "edge" : far < reach ? "inside" : ""
                var inside = false
                for (var i = 0, j = line.length - 1; i < line.length; j = i++) {
                    var a = line[j], b = line[i], dx = b.x - a.x, dy = b.y - a.y
                    var t = Math.max(0, Math.min(1, ((x - a.x) * dx + (y - a.y) * dy) / Math.max(1e-6, dx * dx + dy * dy)))
                    if (Math.hypot(x - a.x - t * dx, y - a.y - t * dy) <= 8) return "edge"
                    if ((a.y > y) !== (b.y > y) && x < dx * (y - a.y) / dy + a.x) inside = !inside
                }
                return inside ? "inside" : ""
            }

            Rectangle {
                anchors.centerIn: parent
                visible: area.round
                width: 2 * area.reach
                height: width
                radius: width / 2
                color: "#1a8fd6a4"
                border.color: "#a0000000"
                border.width: 4
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 1
                    radius: width / 2
                    color: "transparent"
                    border.color: area.ink
                    border.width: area.isChosen ? 3 : 2
                }
            }
            Repeater {
                model: area.line.length
                Edge {
                    required property int index
                    readonly property point a: area.line[index] || Qt.point(0, 0)
                    readonly property point b: area.line[(index + 1) % Math.max(1, area.line.length)] || Qt.point(0, 0)
                    x1: a.x; y1: a.y; x2: b.x; y2: b.y
                    height: area.isChosen ? 3 : 2
                    color: area.ink
                }
            }
            MouseArea {
                id: grip
                property string doing: ""
                property point from
                property real start: 1
                property string where: ""
                readonly property bool over: where !== ""
                anchors.fill: parent
                hoverEnabled: true
                preventStealing: true
                cursorShape: where === "edge" ? Qt.SizeFDiagCursor : where === "inside" ? Qt.SizeAllCursor : Qt.ArrowCursor
                onExited: where = ""
                onPressed: function(mouse) {
                    doing = area.spot(mouse.x, mouse.y)
                    if (doing === "") { mouse.accepted = false; return }
                    overlay.byMouse = true
                    overlay.forceActiveFocus()
                    overlay.byMouse = false
                    overlay.choose("area", area.fact.id)
                    from = mapToItem(overlay, mouse.x, mouse.y)
                    start = Math.max(1, Math.hypot(from.x - area.cx, from.y - area.cy))
                }
                onPositionChanged: function(mouse) {
                    if (!pressed) { where = area.spot(mouse.x, mouse.y); return }
                    var now = mapToItem(overlay, mouse.x, mouse.y)
                    if (doing === "inside") { area.movedX = now.x - from.x; area.movedY = now.y - from.y }
                    else area.scaling = Math.max(0.01 / Math.max(0.001, overlay.sizeOf(area.fact)), Math.hypot(now.x - area.cx, now.y - area.cy) / start)
                }
                onReleased: {
                    var x = area.movedX / overlay.width, y = area.movedY / overlay.height, r = Math.min(1, overlay.sizeOf(area.fact) * area.scaling), id = area.fact.id
                    var moved = Math.hypot(area.movedX, area.movedY) >= 3, sized = Math.abs(area.scaling - 1) > 0.005
                    area.movedX = 0; area.movedY = 0; area.scaling = 1
                    if (doing === "inside" && moved) overlay.glow.moveArea(id, x, y)
                    else if (doing === "edge" && sized) overlay.glow.resizeArea(id, r)
                    doing = ""
                }
                onCanceled: { area.movedX = 0; area.movedY = 0; area.scaling = 1; doing = "" }
            }
        }
    }

    Repeater {
        id: pointItems
        model: overlay.points.length
        Item {
            id: point
            required property int index
            readonly property var fact: overlay.points[index] || ({ id: -1, x: 0, y: 0, used: true, own: false })
            readonly property bool isChosen: overlay.kind === "point" && overlay.chosen === fact.id
            property real movedX: 0
            property real movedY: 0
            readonly property color ink: !fact.used ? "#ff9c8f" : fact.own ? "#f2b85c" : "#eef2f4"
            property string tip: fact.used ? qsTr("Measures the sky here. Drag to move it. Click or press Delete to remove it.")
                                           : qsTr("Not used, because this place is brighter than the sky around it. Click or press Delete to remove it.")
            objectName: "glowPoint-" + fact.id
            width: 20 * overlay.dot
            height: width
            x: overlay.within(fact.x + movedX + (isChosen ? overlay.nudgeX : 0)) * overlay.width - width / 2
            y: overlay.within(fact.y + movedY + (isChosen ? overlay.nudgeY : 0)) * overlay.height - height / 2
            Accessible.role: Accessible.Graphic
            Accessible.name: fact.used ? qsTr("Measuring point") : qsTr("Measuring point, not used")
            Accessible.description: tip

            Rectangle { anchors.centerIn: parent; visible: point.isChosen; width: 20; height: 20; radius: 10; color: "transparent"; border.color: Theme.focus; border.width: 2 }
            Rectangle {
                anchors.centerIn: parent
                width: 13 * overlay.dot; height: width; radius: width / 2
                color: "#a0000000"
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: overlay.dot < 0.7 ? 1 : 1.5
                    radius: width / 2
                    color: point.fact.own && point.fact.used ? point.ink : "transparent"
                    border.color: point.ink
                    border.width: overlay.dot < 0.7 ? 1 : 1.5
                }
            }
            Repeater {
                model: point.fact.used ? 0 : 2
                Rectangle {
                    required property int index
                    anchors.centerIn: parent
                    width: 16 * overlay.dot; height: overlay.dot < 0.7 ? 1 : 2
                    rotation: index ? 45 : -45
                    antialiasing: true
                    color: point.ink
                }
            }
            MouseArea {
                property point from
                property bool dragging: false
                anchors.fill: parent
                hoverEnabled: true
                preventStealing: true
                cursorShape: Qt.PointingHandCursor
                onPressed: function(mouse) {
                    overlay.byMouse = true
                    overlay.forceActiveFocus()
                    overlay.byMouse = false
                    overlay.choose("point", point.fact.id)
                    from = mapToItem(overlay, mouse.x, mouse.y)
                    dragging = false
                }
                onPositionChanged: function(mouse) {
                    if (!pressed) return
                    var now = mapToItem(overlay, mouse.x, mouse.y)
                    dragging = dragging || Math.hypot(now.x - from.x, now.y - from.y) >= 3
                    if (!dragging) return
                    point.movedX = (now.x - from.x) / overlay.width
                    point.movedY = (now.y - from.y) / overlay.height
                }
                onReleased: {
                    var id = point.fact.id, x = overlay.within(point.fact.x + point.movedX), y = overlay.within(point.fact.y + point.movedY), moved = dragging
                    point.movedX = 0
                    point.movedY = 0
                    dragging = false
                    if (moved) overlay.glow.movePoint(id, x, y)
                    else { overlay.choose("", null); overlay.glow.removePoint(id) }
                }
                onCanceled: { point.movedX = 0; point.movedY = 0; dragging = false }
            }
        }
    }

    Item {
        id: paper
        property var trail: []
        property real reach: 0
        property string tip: overlay.protecting === "free" ? qsTr("Draw around your object. Esc stops.") : qsTr("Press in the middle of your object and drag outward. Esc stops.")
        objectName: "glowPaper"
        anchors.fill: parent
        visible: overlay.protecting !== ""

        Rectangle {
            visible: overlay.protecting === "circle" && paper.trail.length > 0
            x: visible ? paper.trail[0].x - paper.reach : 0
            y: visible ? paper.trail[0].y - paper.reach : 0
            width: 2 * paper.reach
            height: width
            radius: width / 2
            color: "#1a8fd6a4"
            border.color: Theme.focus
            border.width: 2
        }
        Repeater {
            model: overlay.protecting === "free" ? Math.max(0, paper.trail.length - 1) : 0
            Edge {
                required property int index
                readonly property point a: paper.trail[index] || Qt.point(0, 0)
                readonly property point b: paper.trail[index + 1] || Qt.point(0, 0)
                x1: a.x; y1: a.y; x2: b.x; y2: b.y
                color: Theme.focus
            }
        }
        MouseArea {
            anchors.fill: parent
            preventStealing: true
            cursorShape: Qt.CrossCursor
            onPressed: function(mouse) { paper.reach = 0; paper.trail = [Qt.point(mouse.x, mouse.y)] }
            onPositionChanged: function(mouse) {
                if (!pressed || paper.trail.length === 0) return
                if (overlay.protecting === "circle") { paper.reach = Math.hypot(mouse.x - paper.trail[0].x, mouse.y - paper.trail[0].y); return }
                var last = paper.trail[paper.trail.length - 1]
                if (Math.hypot(mouse.x - last.x, mouse.y - last.y) >= 5) paper.trail = paper.trail.concat([Qt.point(mouse.x, mouse.y)])
            }
            onReleased: {
                var line = paper.trail, round = overlay.protecting === "circle", reach = paper.reach
                paper.trail = []
                if (line.length === 0) return
                if (round) {
                    overlay.addCircle(line[0].x / width, line[0].y / height, reach < 6 ? 0.08 : Math.min(1, reach / width))
                } else {
                    if (line.length < 4) return
                    var every = Math.max(1, Math.ceil(line.length / 60))
                    overlay.addOutline(line.filter(function(p, i) { return i % every === 0 }).map(function(p) {
                        return { x: overlay.within(p.x / width), y: overlay.within(p.y / height) }
                    }))
                }
                overlay.finished()
            }
            onCanceled: paper.trail = []
        }
    }
}
