pragma Singleton
import QtQuick

QtObject {
    property bool desktop: false
    readonly property SystemPalette sys: SystemPalette { colorGroup: SystemPalette.Active }

    readonly property color background:  desktop ? sys.window : "#0f1519"
    readonly property color rail:        desktop ? Qt.darker(sys.window, 1.08) : "#0a0f12"
    readonly property color surface:     desktop ? sys.base : "#182127"
    readonly property color surfaceHigh: desktop ? sys.button : "#222d35"
    readonly property color surfaceTop:  desktop ? Qt.darker(sys.button, 1.1) : "#2c3942"
    readonly property color line:        desktop ? sys.mid : "#2f3c45"
    readonly property color lineStrong:  desktop ? sys.placeholderText : "#6f818d"

    readonly property string fixedFont: Qt.platform.os === "windows" ? "Consolas" : Qt.platform.os === "osx" ? "Menlo" : "monospace"

    readonly property color text:        desktop ? sys.windowText : "#eef2f4"
    readonly property color textSoft:    desktop ? sys.placeholderText : "#b4c0c8"

    readonly property color accent:      desktop ? sys.highlight : "#f2b85c"
    readonly property color accentHigh:  desktop ? Qt.lighter(sys.highlight, 1.1) : "#ffcb7a"
    readonly property color accentLow:   desktop ? Qt.darker(sys.highlight, 1.1) : "#d99f42"
    readonly property color accentTint:  desktop ? Qt.tint(sys.base, Qt.rgba(sys.highlight.r, sys.highlight.g, sys.highlight.b, 0.22)) : "#33291a"
    readonly property color accentInk:    desktop ? sys.highlightedText : "#1b1406"
    readonly property color focus:       "#9fd4ff"
    readonly property bool  light:       desktop && sys.window.hslLightness > 0.5
    readonly property color good:        light ? "#1f7a3d" : "#8fd6a4"
    readonly property color caution:     light ? "#8a5a00" : "#ffd27d"
    readonly property color problem:     light ? "#b3261e" : "#ff9c8f"
    readonly property color goodTint:    Qt.tint(surface, Qt.rgba(good.r, good.g, good.b, 0.14))
    readonly property color cautionTint: Qt.tint(surface, Qt.rgba(caution.r, caution.g, caution.b, 0.14))
    readonly property color problemTint: Qt.tint(surface, Qt.rgba(problem.r, problem.g, problem.b, 0.14))

    readonly property int spaceXs: 4
    readonly property int spaceS:  8
    readonly property int spaceM:  16
    readonly property int spaceL:  24
    readonly property int spaceXl: 40

    readonly property int radiusS: 6
    readonly property int radiusM: 10

    readonly property int textS:  14
    readonly property int textM:  15
    readonly property int textL:  18
    readonly property int textXl: 26

    readonly property int controlHeight: 40
    readonly property int railWidth:     208
    readonly property int focusWidth:    2
    readonly property int quick:         120
}
