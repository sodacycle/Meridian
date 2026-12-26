import QtQuick
import Meridian

Canvas {
    id: moon

    property real age: 0
    property bool south: false
    property color rim: Theme.textSoft
    readonly property int lit: Math.round(50 * (1 - Math.cos(2 * Math.PI * age)))
    readonly property string phase: lit <= 2 ? qsTr("New Moon") : lit >= 98 ? qsTr("Full Moon") : age < 0.5 ? qsTr("Growing Moon") : qsTr("Shrinking Moon")
    readonly property string tip: qsTr("%1, %2% lit. The darker the Moon, the better for faint objects.").arg(phase).arg(lit)

    Accessible.role: Accessible.Graphic
    Accessible.name: phase
    Accessible.description: tip

    implicitWidth: 14
    implicitHeight: 14
    onAgeChanged: requestPaint()
    onSouthChanged: requestPaint()
    onRimChanged: requestPaint()
    onWidthChanged: requestPaint()

    onPaint: {
        var c = getContext("2d")
        c.reset()
        c.translate(width / 2, height / 2)
        if ((age > 0.5) !== south) c.scale(-1, 1)
        var r = Math.min(width, height) / 2 - 1
        var edge = Math.cos(2 * Math.PI * (age > 0.5 ? 1 - age : age))

        c.fillStyle = "#26313a"
        c.beginPath(); c.arc(0, 0, r, 0, Math.PI * 2); c.fill()
        c.fillStyle = "#f3e3b3"
        c.beginPath()
        for (var a = -90; a <= 90; a += 10) c.lineTo(r * Math.cos(a * Math.PI / 180), r * Math.sin(a * Math.PI / 180))
        for (var b = 90; b >= -90; b -= 10) c.lineTo(edge * r * Math.cos(b * Math.PI / 180), r * Math.sin(b * Math.PI / 180))
        c.closePath(); c.fill()
        c.strokeStyle = rim
        c.lineWidth = 1
        c.beginPath(); c.arc(0, 0, r, 0, Math.PI * 2); c.stroke()
    }
}
