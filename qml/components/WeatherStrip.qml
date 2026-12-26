import QtQuick
import Meridian

Row {
    id: strip

    property var weather: null
    property bool humidity: false
    property bool wind: false
    property bool sun: false
    property var directions: []
    property real room: 100000
    property int size: 12
    property color tint: Theme.text

    readonly property int glyphSize: size + 3
    readonly property var all: {
        var w = weather
        if (!w || !w.valid) return []
        var parts = [ { glyph: weatherService.sky(w.weatherCode, w.avgCloud), text: Math.round(w.avgCloud) + "%",
                        tip: (w.avgCloud < 20 ? qsTr("Mostly clear: about %1% of the sky is covered by clouds that night.")
                            : w.avgCloud < 80 ? qsTr("Partly cloudy: about %1% of the sky is covered by clouds that night.")
                            : qsTr("Mostly cloudy: about %1% of the sky is covered by clouds that night.")).arg(Math.round(w.avgCloud)) } ]
        if (w.hasTemp) {
            var c = weatherService.celsius
            parts.push({ glyph: "", text: Math.round(c ? w.nightTemp : w.nightTemp * 9 / 5 + 32) + "°" + (c ? "C" : "F"), tip: qsTr("The average temperature during the night.") })
        }
        if (humidity && w.avgHumidity > 0) parts.push({ glyph: "drop", text: Math.round(w.avgHumidity) + "%", tip: qsTr("How damp the air is that night. Above about 85%, dew can form on the telescope.") })
        if (wind && w.windSpeed > 0)
            parts.push({ glyph: "wind", text: Math.round(w.windSpeed) + " km/h " + (directions[Math.round(w.windDir / 45) % 8] || ""), tip: qsTr("The average wind that night, and where it comes from. Strong wind shakes the telescope and blurs the stars.") })
        if (sun && w.sunset !== "" && w.sunrise !== "") parts.push({ glyph: "sunset", text: w.sunset + "–" + w.sunrise, tip: qsTr("When the Sun sets, and when it rises again.") })
        return parts
    }
    readonly property var parts: {
        var fitting = [], used = 0
        for (var i = 0; i < all.length; i++) {
            used += (all[i].glyph !== "" ? glyphSize + 3 : 0) + metrics.advanceWidth(all[i].text) + (i > 0 ? spacing : 0)
            if (used > room) break
            fitting.push(all[i])
        }
        return fitting
    }

    spacing: 8

    FontMetrics { id: metrics; font.pixelSize: strip.size }

    Repeater {
        model: strip.parts
        delegate: Row {
            id: part
            required property var modelData
            readonly property string tip: modelData.tip
            Accessible.role: Accessible.StaticText
            Accessible.name: modelData.text
            Accessible.description: tip
            spacing: 3
            GlyphIcon {
                visible: part.modelData.glyph !== ""
                width: strip.glyphSize
                height: strip.glyphSize
                anchors.verticalCenter: parent.verticalCenter
                name: part.modelData.glyph
                tint: strip.tint
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: part.modelData.text
                textFormat: Text.PlainText
                font.pixelSize: strip.size
                color: strip.tint
            }
        }
    }
}
