import QtQuick

Canvas {
    id: art

    property string kind: "cluster"
    property string seed: ""

    onKindChanged: requestPaint()
    onSeedChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    onVisibleChanged: if (visible) requestPaint()
    onPaint: {
        if (width < 2 || height < 2) return
        var c = getContext("2d")
        c.reset()

        var state = 7
        for (var i = 0; i < seed.length; i++) state = (state * 31 + seed.charCodeAt(i)) % 2147483647
        function rnd() { state = (state * 48271) % 2147483647; return state / 2147483647 }
        function spread() { return (rnd() + rnd() + rnd()) / 1.5 - 1 }
        function star(x, y, r, colour) {
            c.fillStyle = colour
            c.beginPath(); c.arc(x, y, r, 0, Math.PI * 2); c.fill()
        }
        function glow(x, y, r, red, green, blue, strength) {
            var g = c.createRadialGradient(x, y, 0, x, y, r)
            var rgb = red + "," + green + "," + blue
            g.addColorStop(0, "rgba(" + rgb + "," + strength + ")")
            g.addColorStop(0.45, "rgba(" + rgb + "," + strength * 0.42 + ")")
            g.addColorStop(1, "rgba(" + rgb + ",0)")
            c.fillStyle = g
            c.beginPath(); c.arc(x, y, r, 0, Math.PI * 2); c.fill()
        }

        c.fillStyle = "#0b1217"
        c.fillRect(0, 0, width, height)
        var n = Math.round(width * height / 900)
        for (var s = 0; s < n; s++)
            star(rnd() * width, rnd() * height, 0.4 + rnd() * 0.7, "rgba(214,226,236," + (0.2 + rnd() * 0.5) + ")")

        var cx = width / 2, cy = height / 2, size = height * 0.42

        if (kind === "galaxy") {
            c.save()
            c.translate(cx, cy)
            c.rotate(-0.6 + rnd() * 0.9)
            c.scale(1, 0.26 + rnd() * 0.24)
            glow(0, 0, size * 1.75, 128, 164, 206, 0.6)
            glow(0, 0, size * 0.75, 250, 222, 176, 0.95)
            c.restore()
        } else if (kind === "globular") {
            glow(cx, cy, size * 0.95, 246, 218, 170, 0.6)
            for (var g = 0; g < 330; g++) {
                var a = rnd() * Math.PI * 2, d = Math.pow(rnd(), 1.9) * size * 1.15
                star(cx + Math.cos(a) * d, cy + Math.sin(a) * d, 0.5 + rnd() * 0.8, "rgba(255,236,204," + (0.45 + rnd() * 0.5) + ")")
            }
        } else if (kind === "shell") {
            glow(cx, cy, size * 1.15, 92, 176, 178, 0.5)
            c.lineWidth = size * 0.17
            c.strokeStyle = "rgba(222,124,98,0.55)"
            c.beginPath(); c.arc(cx, cy, size * 0.72, 0, Math.PI * 2); c.stroke()
            c.lineWidth = size * 0.07
            c.strokeStyle = "rgba(164,226,216,0.8)"
            c.beginPath(); c.arc(cx, cy, size * 0.6, 0, Math.PI * 2); c.stroke()
            star(cx, cy, 1.6, "#ffffff")
        } else if (kind === "nebula") {
            for (var b = 0; b < 9; b++) {
                var warm = rnd() < 0.68
                glow(cx + spread() * size * 1.7, cy + spread() * size * 0.75, size * (0.5 + rnd() * 0.75),
                     warm ? 208 : 92, warm ? 92 : 150, warm ? 104 : 182, 0.42)
            }
            for (var m = 0; m < 7; m++)
                star(cx + spread() * size * 1.4, cy + spread() * size * 0.7, 0.9 + rnd() * 1.1, "#f3f7fb")
        } else if (kind === "planet" || kind === "moon") {
            var round = size * (kind === "moon" ? 0.9 : 0.55)
            glow(cx, cy, round * 1.7, 236, 214, 176, 0.35)
            var ball = c.createRadialGradient(cx - round * 0.4, cy - round * 0.4, round * 0.1, cx, cy, round)
            ball.addColorStop(0, kind === "moon" ? "#eef1f3" : "#f3d9ae")
            ball.addColorStop(1, kind === "moon" ? "#8c949a" : "#8e6a44")
            c.fillStyle = ball
            c.beginPath(); c.arc(cx, cy, round, 0, Math.PI * 2); c.fill()
        } else if (kind === "comet") {
            for (var q = 0; q < 26; q++)
                glow(cx - size * 0.9 + q * size * 0.11, cy + size * 0.35 - q * size * 0.045, size * (0.16 + q * 0.018), 128, 196, 206, 0.2 * (1 - q / 27))
            glow(cx - size * 0.9, cy + size * 0.35, size * 0.42, 196, 240, 226, 0.95)
        } else {
            for (var k = 0; k < 34; k++) {
                var x = cx + spread() * size * 1.7, y = cy + spread() * size, r = 0.8 + rnd() * rnd() * 2.3
                if (r > 1.5) glow(x, y, r * 5, 150, 194, 238, 0.5)
                star(x, y, r, rnd() < 0.16 ? "#ffd3a0" : "#dfeefc")
            }
        }
    }
}
