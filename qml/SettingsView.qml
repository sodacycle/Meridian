import QtQuick
import QtQuick.Controls
import Meridian

Item {
    id: settingsView

    // The settings object these controls read and write. Defaults to the live
    // app-wide settings (the viewer's own Settings tab edits them directly); the
    // Preferences window passes a draft instead so edits are only kept on Save.
    property var model: appSettings

    property string heading: qsTr("Settings")
    property bool   showHeading: true
    property bool   showReset: true

    readonly property color card:    Theme.surface
    readonly property color divider: Theme.line
    readonly property color primary: Theme.text
    readonly property color label:   Theme.text
    readonly property color muted:   Theme.textSoft

    palette.window:          Theme.background
    palette.windowText:      Theme.text
    palette.base:            Theme.surfaceTop
    palette.text:            Theme.text
    palette.button:          Theme.surfaceTop
    palette.buttonText:      Theme.text
    palette.mid:             Theme.lineStrong
    palette.highlight:       Theme.accent
    palette.highlightedText: Theme.accentInk
    palette.disabled.windowText: Theme.lineStrong
    palette.disabled.text:       Theme.lineStrong
    palette.disabled.buttonText: Theme.lineStrong

    implicitHeight: col.implicitHeight

    Rectangle { anchors.fill: parent; color: Theme.background }

    Column {
        id: col
        width: settingsView.width
        spacing: 16
        padding: 24

            Text {
                text: settingsView.heading; font.pixelSize: Theme.textXl; font.bold: true
                color: settingsView.primary; visible: settingsView.showHeading
            }

            Rectangle {
                width: parent.width - 48
                height: autoCol.height + 32
                color: settingsView.card; border.color: settingsView.divider; border.width: 1; radius: 6

                Column {
                    id: autoCol
                    anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
                    anchors.margins: 16
                    spacing: 10

                    Text { text: qsTr("Auto-Sort defaults"); font.pixelSize: Theme.textL; font.bold: true; color: settingsView.primary }
                    Text {
                        width: parent.width; wrapMode: Text.WordWrap
                        text: qsTr("The starting metrics and sensitivity used when you analyze frames in Check photos.")
                        color: settingsView.muted; font.pixelSize: Theme.textS
                    }

                    Text { text: qsTr("Metrics to weigh"); color: settingsView.label; font.pixelSize: Theme.textS }
                    CheckBox { text: qsTr("Star Count");        checked: settingsView.model.cullStarCount;  onToggled: settingsView.model.cullStarCount = checked;  font.pixelSize: Theme.textS }
                    CheckBox { text: qsTr("Star Brightness");   checked: settingsView.model.cullBrightness; onToggled: settingsView.model.cullBrightness = checked; font.pixelSize: Theme.textS }
                    CheckBox { text: qsTr("FWHM");              checked: settingsView.model.cullFwhm;       onToggled: settingsView.model.cullFwhm = checked;       font.pixelSize: Theme.textS }
                    CheckBox { text: qsTr("Star Eccentricity"); checked: settingsView.model.cullEcc;        onToggled: settingsView.model.cullEcc = checked;        font.pixelSize: Theme.textS }
                    CheckBox { text: qsTr("Background Noise");  checked: settingsView.model.cullNoise;      onToggled: settingsView.model.cullNoise = checked;      font.pixelSize: Theme.textS }

                    Rectangle { width: parent.width; height: 1; color: settingsView.divider }

                    Text { text: qsTr("Default sensitivity"); color: settingsView.label; font.pixelSize: Theme.textS }
                    Flow {
                        width: parent.width
                        spacing: 12
                        RadioButton { text: qsTr("Conservative"); checked: settingsView.model.cullSensitivity === "conservative"; onToggled: if (checked) settingsView.model.cullSensitivity = "conservative"; font.pixelSize: Theme.textS }
                        RadioButton { text: qsTr("Balanced");     checked: settingsView.model.cullSensitivity === "balanced";     onToggled: if (checked) settingsView.model.cullSensitivity = "balanced"; font.pixelSize: Theme.textS }
                        RadioButton { text: qsTr("Aggressive");   checked: settingsView.model.cullSensitivity === "aggressive";   onToggled: if (checked) settingsView.model.cullSensitivity = "aggressive"; font.pixelSize: Theme.textS }
                        RadioButton { text: qsTr("Custom");       checked: settingsView.model.cullSensitivity === "custom";       onToggled: if (checked) settingsView.model.cullSensitivity = "custom"; font.pixelSize: Theme.textS }
                    }
                    Text {
                        width: parent.width; wrapMode: Text.WordWrap
                        text: qsTr("Custom per-metric thresholds are edited in Check photos, at the Analyze step.")
                        color: settingsView.muted; font.pixelSize: Theme.textS
                        visible: settingsView.model.cullSensitivity === "custom"
                    }
                }
            }

            Rectangle {
                width: parent.width - 48
                height: stretchCol.height + 32
                color: settingsView.card; border.color: settingsView.divider; border.width: 1; radius: 6

                Column {
                    id: stretchCol
                    anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
                    anchors.margins: 16
                    spacing: 14

                    Text { text: qsTr("Image stretch limits"); font.pixelSize: Theme.textL; font.bold: true; color: settingsView.primary }
                    Text {
                        width: parent.width; wrapMode: Text.WordWrap
                        text: qsTr("The range of the Stretch, Clip, and Denoise sliders in the Photo viewer.")
                        color: settingsView.muted; font.pixelSize: Theme.textS
                    }

                    Column {
                        width: parent.width; spacing: 2
                        Row {
                            width: parent.width
                            Text { width: parent.width - v1.width; text: qsTr("Stretch (a) minimum"); color: settingsView.label; font.pixelSize: Theme.textS }
                            Text { id: v1; text: settingsView.model.stretchMin.toFixed(3); color: settingsView.primary; font.pixelSize: Theme.textS; font.family: Theme.fixedFont }
                        }
                        Slider { width: parent.width; from: 0.001; to: 0.5; stepSize: 0.001; value: settingsView.model.stretchMin; onMoved: settingsView.model.stretchMin = value }
                    }

                    Column {
                        width: parent.width; spacing: 2
                        Row {
                            width: parent.width
                            Text { width: parent.width - v2.width; text: qsTr("Stretch (a) maximum"); color: settingsView.label; font.pixelSize: Theme.textS }
                            Text { id: v2; text: settingsView.model.stretchMax.toFixed(2); color: settingsView.primary; font.pixelSize: Theme.textS; font.family: Theme.fixedFont }
                        }
                        Slider { width: parent.width; from: 0.5; to: 5.0; stepSize: 0.1; value: settingsView.model.stretchMax; onMoved: settingsView.model.stretchMax = value }
                    }

                    Column {
                        width: parent.width; spacing: 2
                        Row {
                            width: parent.width
                            Text { width: parent.width - v3.width; text: qsTr("Clip minimum (%)"); color: settingsView.label; font.pixelSize: Theme.textS }
                            Text { id: v3; text: settingsView.model.clipMin.toFixed(1); color: settingsView.primary; font.pixelSize: Theme.textS; font.family: Theme.fixedFont }
                        }
                        Slider { width: parent.width; from: 70.0; to: 99.0; stepSize: 0.5; value: settingsView.model.clipMin; onMoved: settingsView.model.clipMin = value }
                    }

                    Column {
                        width: parent.width; spacing: 2
                        Row {
                            width: parent.width
                            Text { width: parent.width - v4.width; text: qsTr("Clip maximum (%)"); color: settingsView.label; font.pixelSize: Theme.textS }
                            Text { id: v4; text: settingsView.model.clipMax.toFixed(1); color: settingsView.primary; font.pixelSize: Theme.textS; font.family: Theme.fixedFont }
                        }
                        Slider { width: parent.width; from: 95.0; to: 100.0; stepSize: 0.1; value: settingsView.model.clipMax; onMoved: settingsView.model.clipMax = value }
                    }

                    Column {
                        width: parent.width; spacing: 2
                        Row {
                            width: parent.width
                            Text { width: parent.width - v5.width; text: qsTr("Denoise maximum radius"); color: settingsView.label; font.pixelSize: Theme.textS }
                            Text { id: v5; text: settingsView.model.denoiseMax; color: settingsView.primary; font.pixelSize: Theme.textS; font.family: Theme.fixedFont }
                        }
                        Slider { width: parent.width; from: 1; to: 10; stepSize: 1; value: settingsView.model.denoiseMax; onMoved: settingsView.model.denoiseMax = Math.round(value) }
                    }
                }
            }

        AppButton {
            text: qsTr("Reset to defaults")
            visible: settingsView.showReset
            onClicked: settingsView.model.resetViewerDefaults()
        }
    }
}
