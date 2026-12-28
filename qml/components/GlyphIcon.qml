import QtQuick
import Meridian

Canvas {
    id: icon

    property string name: ""
    property color tint: Theme.text

    implicitWidth: 28
    implicitHeight: 28
    onTintChanged: requestPaint()
    onNameChanged: requestPaint()
    onWidthChanged: requestPaint()

    onPaint: {
        var c = getContext("2d")
        c.reset()
        c.scale(width / 24, height / 24)
        c.strokeStyle = tint
        c.fillStyle = tint
        c.lineWidth = 1.7
        c.lineJoin = "round"
        c.lineCap = "round"

        function dot(x, y, r) { c.beginPath(); c.arc(x, y, r, 0, Math.PI * 2); c.fill() }
        function path(points, closed) {
            c.beginPath()
            c.moveTo(points[0], points[1])
            for (var i = 2; i < points.length; i += 2) c.lineTo(points[i], points[i + 1])
            if (closed) c.closePath()
            c.stroke()
        }

        function cloud(x, y, k) {
            c.beginPath()
            c.arc(x - 4.4 * k, y + 1.6 * k, 3.6 * k, 0.5 * Math.PI, 1.5 * Math.PI, false)
            c.arc(x + 0.2 * k, y - 1.4 * k, 4.6 * k, 1.1 * Math.PI, 1.85 * Math.PI, false)
            c.arc(x + 5.2 * k, y + 1.8 * k, 3.4 * k, 1.45 * Math.PI, 0.5 * Math.PI, false)
            c.closePath()
            c.stroke()
        }

        if (name === "tonight") {
            c.beginPath()
            c.arc(11, 13, 8, -0.35 * Math.PI, 1.02 * Math.PI, false)
            c.quadraticCurveTo(11.5, 15.5, 14.6, 5.9)
            c.stroke()
            dot(19, 5, 1.3); dot(5.5, 5.5, 1)
        } else if (name === "photos") {
            c.strokeRect(3, 5, 18, 14)
            path([4, 17.5, 9.5, 11.5, 13, 15, 16, 12.5, 20.5, 17], false)
            dot(16, 8.8, 1.3)
        } else if (name === "create") {
            path([12, 3, 20.5, 7.5, 12, 12, 3.5, 7.5], true)
            path([3.5, 12, 12, 16.5, 20.5, 12], false)
            path([3.5, 16.5, 12, 21, 20.5, 16.5], false)
        } else if (name === "ready") {
            path([3.5, 14, 3.5, 20.5, 20.5, 20.5, 20.5, 14], false)
            path([12, 3, 12, 15.5], false)
            path([7.5, 11, 12, 15.5, 16.5, 11], false)
        } else if (name === "back") {
            path([14.5, 5, 8, 12, 14.5, 19], false)
        } else if (name === "forward") {
            path([9.5, 5, 16, 12, 9.5, 19], false)
        } else if (name === "check") {
            c.lineWidth = 2.6
            path([5, 12.5, 10, 17.5, 19.5, 6.5], false)
        } else if (name === "warn") {
            c.lineWidth = 2.6
            path([12, 5, 12, 14], false)
            dot(12, 18.8, 1.6)
        } else if (name === "tools") {
            for (var r = 0; r < 3; r++) {
                var y = 6 + r * 6
                var k = [8, 16, 11][r]
                path([3, y, k - 2.4, y], false)
                path([k + 2.4, y, 21, y], false)
                c.beginPath(); c.arc(k, y, 2.4, 0, Math.PI * 2); c.stroke()
            }
        } else if (name === "telescope") {
            path([3, 11, 16, 4.5, 18.5, 9.5, 5.5, 15.5], true)
            path([18, 5.5, 20.5, 4.5], false)
            path([11, 14, 7, 21], false)
            path([12, 13.5, 16, 21], false)
        } else if (name === "place") {
            c.beginPath()
            c.arc(12, 9.5, 6, 0.86 * Math.PI, 0.14 * Math.PI, false)
            c.lineTo(12, 21.5)
            c.closePath()
            c.stroke()
            dot(12, 9.5, 1.9)
        } else if (name === "home") {
            path([3.5, 11.5, 12, 4, 20.5, 11.5], false)
            path([6, 10, 6, 20, 18, 20, 18, 10], false)
        } else if (name === "globe") {
            c.beginPath(); c.arc(12, 12, 8.5, 0, Math.PI * 2); c.stroke()
            path([3.5, 12, 20.5, 12], false)
            c.beginPath(); c.ellipse(8, 3.5, 8, 17); c.stroke()
        } else if (name === "folder") {
            path([3, 19, 3, 5.5, 9, 5.5, 11, 8, 21, 8, 21, 19], true)
        } else if (name === "settings") {
            c.beginPath(); c.arc(12, 12, 3, 0, Math.PI * 2); c.stroke()
            c.beginPath(); c.arc(12, 12, 6.7, 0, Math.PI * 2); c.stroke()
            for (var a = 0; a < 8; a++) {
                var t = a * Math.PI / 4
                path([12 + 6.7 * Math.cos(t), 12 + 6.7 * Math.sin(t),
                      12 + 9.3 * Math.cos(t), 12 + 9.3 * Math.sin(t)], false)
            }
        } else if (name === "clear" || name === "partly") {
            var sx = name === "clear" ? 12 : 9, sy = name === "clear" ? 12 : 9, sr = name === "clear" ? 4 : 3
            c.beginPath(); c.arc(sx, sy, sr, 0, Math.PI * 2); c.stroke()
            for (var q = 0; q < 8; q++) {
                if (name === "partly" && q < 3) continue
                var u = q * Math.PI / 4
                path([sx + (sr + 2.2) * Math.cos(u), sy + (sr + 2.2) * Math.sin(u),
                      sx + (sr + 4.4) * Math.cos(u), sy + (sr + 4.4) * Math.sin(u)], false)
            }
            if (name === "partly") cloud(13.5, 16, 0.72)
        } else if (name === "cloud") {
            cloud(12, 13, 1)
        } else if (name === "rain" || name === "snow" || name === "storm") {
            cloud(12, 9, 0.92)
            if (name === "rain") for (var d = 0; d < 3; d++) path([8.5 + d * 4, 17, 7 + d * 4, 21], false)
            if (name === "snow") for (var f = 0; f < 3; f++) dot(7.5 + f * 4.5, f === 1 ? 21 : 18.5, 1.3)
            if (name === "storm") path([13, 15, 10, 18.6, 14, 18.6, 11, 22.5], false)
        } else if (name === "fog") {
            path([4, 7, 20, 7], false); path([6, 12, 18, 12], false); path([4, 17, 20, 17], false)
        } else if (name === "drop") {
            c.beginPath()
            c.moveTo(12, 3)
            c.bezierCurveTo(14, 7, 18, 10.5, 18, 14.5)
            c.arc(12, 14.5, 6, 0, Math.PI, false)
            c.bezierCurveTo(6, 10.5, 10, 7, 12, 3)
            c.stroke()
        } else if (name === "wind") {
            c.beginPath(); c.moveTo(3, 9); c.lineTo(14, 9); c.arc(14, 6.4, 2.6, 0.5 * Math.PI, 1.1 * Math.PI, true); c.stroke()
            c.beginPath(); c.moveTo(3, 13.5); c.lineTo(18, 13.5); c.arc(18, 16.1, 2.6, 1.5 * Math.PI, 0.9 * Math.PI, false); c.stroke()
            path([3, 18, 11, 18], false)
        } else if (name === "sunset") {
            path([2.5, 17, 21.5, 17], false)
            path([7, 21, 17, 21], false)
            c.beginPath(); c.arc(12, 17, 4.6, Math.PI, 0, false); c.stroke()
            path([12, 6.5, 12, 9], false); path([4.6, 9.6, 6.4, 11.4], false); path([19.4, 9.6, 17.6, 11.4], false)
        } else if (name === "curve") {
            path([3.5, 3.5, 3.5, 20.5, 20.5, 20.5], false)
            c.beginPath(); c.moveTo(6, 8); c.bezierCurveTo(11, 8, 10, 16.5, 13, 16.5); c.bezierCurveTo(16, 16.5, 15, 8, 20.5, 8); c.stroke()
        } else if (name === "help") {
            c.beginPath(); c.arc(12, 12, 9, 0, Math.PI * 2); c.stroke()
            c.beginPath()
            c.arc(12, 9.6, 2.7, Math.PI, 2.3 * Math.PI, false)
            c.quadraticCurveTo(12, 12.6, 12, 13.8)
            c.stroke()
            dot(12, 16.8, 1.1)
        }
    }
}
