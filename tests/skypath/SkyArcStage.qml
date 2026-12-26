import QtQuick
import Meridian

Rectangle {
    id: stage
    readonly property string words: arc.words
    color: Theme.surface

    QtObject {
        id: plan
        property var  selectedObj: chosen
        property int  nightOffset: 0
        property real latitude: testLat
        property real longitude: testLon
        property bool hasLocation: true
        property bool clockLocal: true
        property int  clockRevision: 0
        property var  viewSectors: testSectors
        property var  night: null
        property var  sectorNames: ["N", "NE", "E", "SE", "S", "SW", "W", "NW"]
        function sectorOf(az) { return Math.round((((az % 360) + 360) % 360) / 45) % 8 }
        function fmtTime(ms) { return testLonger + new Date(ms + testLon / 15 * 3600000).toISOString().substring(11, 16) }
        function clockSuffix() { return "" }
    }
    SkyArc {
        id: arc
        objectName: "arc"
        property int painted: 0
        plan: plan
        width: stage.width
        labelSize: testLabels
        onPainted: painted++
    }
    AppText { width: stage.width; anchors.top: arc.bottom; text: arc.words; font.pixelSize: Theme.textS }
}
