import QtQuick

QtObject {
    id: log

    readonly property int maximum: 500
    property var lines: []
    property string text: ""
    property string lastLine: ""

    function add(message) {
        lines.push(message)
        if (lines.length > maximum) lines.splice(0, lines.length - maximum)
        if (!settle.running) settle.start()
    }
    function clear() {
        lines = []
        text = ""
        lastLine = ""
    }

    property Timer settle: Timer {
        interval: 120
        onTriggered: {
            log.text = log.lines.join("\n")
            log.lastLine = log.lines.length > 0 ? log.lines[log.lines.length - 1] : ""
        }
    }
}
