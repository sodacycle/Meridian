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
                textFormat: Text.PlainText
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
                    CheckBox { text: qsTr("Star Count"); property string tip: qsTr("Counts the stars in each photo. Clouds and haze hide stars."); Accessible.description: tip;        checked: settingsView.model.cullStarCount;  onToggled: settingsView.model.cullStarCount = checked;  font.pixelSize: Theme.textS }
                    CheckBox { text: qsTr("Star Brightness"); property string tip: qsTr("Compares how bright the stars are. Thin clouds make them dimmer."); Accessible.description: tip;   checked: settingsView.model.cullBrightness; onToggled: settingsView.model.cullBrightness = checked; font.pixelSize: Theme.textS }
                    CheckBox { text: qsTr("FWHM"); property string tip: qsTr("Measures how wide the stars are. Wide stars mean a blurry photo."); Accessible.description: tip;              checked: settingsView.model.cullFwhm;       onToggled: settingsView.model.cullFwhm = checked;       font.pixelSize: Theme.textS }
                    CheckBox { text: qsTr("Star Eccentricity"); property string tip: qsTr("Measures how round the stars are. Long stars mean the telescope moved."); Accessible.description: tip; checked: settingsView.model.cullEcc;        onToggled: settingsView.model.cullEcc = checked;        font.pixelSize: Theme.textS }
                    CheckBox { text: qsTr("Background Noise"); property string tip: qsTr("Measures the grain in the dark parts. Moonlight and haze make more of it."); Accessible.description: tip;  checked: settingsView.model.cullNoise;      onToggled: settingsView.model.cullNoise = checked;      font.pixelSize: Theme.textS }

                    Rectangle { width: parent.width; height: 1; color: settingsView.divider }

                    Text { text: qsTr("Default sensitivity"); color: settingsView.label; font.pixelSize: Theme.textS }
                    Flow {
                        width: parent.width
                        spacing: 12
                        RadioButton { text: qsTr("Conservative"); property string tip: qsTr("Marks only photos that are clearly bad."); Accessible.description: tip; checked: settingsView.model.cullSensitivity === "conservative"; onToggled: if (checked) settingsView.model.cullSensitivity = "conservative"; font.pixelSize: Theme.textS }
                        RadioButton { text: qsTr("Balanced"); property string tip: qsTr("Marks photos that are clearly weaker than the good one. The usual choice."); Accessible.description: tip;     checked: settingsView.model.cullSensitivity === "balanced";     onToggled: if (checked) settingsView.model.cullSensitivity = "balanced"; font.pixelSize: Theme.textS }
                        RadioButton { text: qsTr("Aggressive"); property string tip: qsTr("Marks every photo that is a little weaker, so fewer but better ones are left."); Accessible.description: tip;   checked: settingsView.model.cullSensitivity === "aggressive";   onToggled: if (checked) settingsView.model.cullSensitivity = "aggressive"; font.pixelSize: Theme.textS }
                        RadioButton { text: qsTr("Custom"); property string tip: qsTr("You set the limit for each measure yourself in Check photos."); Accessible.description: tip;       checked: settingsView.model.cullSensitivity === "custom";       onToggled: if (checked) settingsView.model.cullSensitivity = "custom"; font.pixelSize: Theme.textS }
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
                            Text { textFormat: Text.PlainText; id: v1; property string tip: qsTr("The lowest value of the Stretch slider in the photo viewer."); Accessible.description: tip; text: settingsView.model.stretchMin.toFixed(3); color: settingsView.primary; font.pixelSize: Theme.textS; font.family: Theme.fixedFont }
                        }
                        Slider { width: parent.width; from: 0.001; to: 0.5; stepSize: 0.001; value: settingsView.model.stretchMin; onMoved: settingsView.model.stretchMin = value; property string tip: qsTr("The strongest brightening the Stretch slider can give. Lower shows fainter things, with more grain."); Accessible.description: tip }
                    }

                    Column {
                        width: parent.width; spacing: 2
                        Row {
                            width: parent.width
                            Text { width: parent.width - v2.width; text: qsTr("Stretch (a) maximum"); color: settingsView.label; font.pixelSize: Theme.textS }
                            Text { textFormat: Text.PlainText; id: v2; property string tip: qsTr("The highest value of the Stretch slider in the photo viewer."); Accessible.description: tip; text: settingsView.model.stretchMax.toFixed(2); color: settingsView.primary; font.pixelSize: Theme.textS; font.family: Theme.fixedFont }
                        }
                        Slider { width: parent.width; from: 0.5; to: 5.0; stepSize: 0.1; value: settingsView.model.stretchMax; onMoved: settingsView.model.stretchMax = value; property string tip: qsTr("The gentlest brightening the Stretch slider can give."); Accessible.description: tip }
                    }

                    Column {
                        width: parent.width; spacing: 2
                        Row {
                            width: parent.width
                            Text { width: parent.width - v3.width; text: qsTr("Clip minimum (%)"); color: settingsView.label; font.pixelSize: Theme.textS }
                            Text { textFormat: Text.PlainText; id: v3; property string tip: qsTr("The lowest value of the Clip slider in the photo viewer."); Accessible.description: tip; text: settingsView.model.clipMin.toFixed(1); color: settingsView.primary; font.pixelSize: Theme.textS; font.family: Theme.fixedFont }
                        }
                        Slider { width: parent.width; from: 70.0; to: 99.0; stepSize: 0.5; value: settingsView.model.clipMin; onMoved: settingsView.model.clipMin = value; property string tip: qsTr("The lowest value the Clip slider can reach. Lower turns more of the bright parts white."); Accessible.description: tip }
                    }

                    Column {
                        width: parent.width; spacing: 2
                        Row {
                            width: parent.width
                            Text { width: parent.width - v4.width; text: qsTr("Clip maximum (%)"); color: settingsView.label; font.pixelSize: Theme.textS }
                            Text { textFormat: Text.PlainText; id: v4; property string tip: qsTr("The highest value of the Clip slider in the photo viewer."); Accessible.description: tip; text: settingsView.model.clipMax.toFixed(1); color: settingsView.primary; font.pixelSize: Theme.textS; font.family: Theme.fixedFont }
                        }
                        Slider { width: parent.width; from: 95.0; to: 100.0; stepSize: 0.1; value: settingsView.model.clipMax; onMoved: settingsView.model.clipMax = value; property string tip: qsTr("The highest value the Clip slider can reach. 100 keeps every bright part."); Accessible.description: tip }
                    }

                    Column {
                        width: parent.width; spacing: 2
                        Row {
                            width: parent.width
                            Text { width: parent.width - v5.width; text: qsTr("Denoise maximum radius"); color: settingsView.label; font.pixelSize: Theme.textS }
                            Text { textFormat: Text.PlainText; id: v5; property string tip: qsTr("The highest value of the Denoise slider in the photo viewer."); Accessible.description: tip; text: settingsView.model.denoiseMax; color: settingsView.primary; font.pixelSize: Theme.textS; font.family: Theme.fixedFont }
                        }
                        Slider { width: parent.width; from: 1; to: 10; stepSize: 1; value: settingsView.model.denoiseMax; onMoved: settingsView.model.denoiseMax = Math.round(value); property string tip: qsTr("The strongest smoothing the Denoise slider can give. High values blur fine detail."); Accessible.description: tip }
                    }
                }
            }

        AppButton {
            text: qsTr("Reset to defaults")
            tip: qsTr("Puts the choices on this page back as they were at first, at once.")
            visible: settingsView.showReset
            onClicked: settingsView.model.resetViewerDefaults()
        }
    }
}
