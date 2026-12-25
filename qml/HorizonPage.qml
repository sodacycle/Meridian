import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Meridian

AppPage {
    id: page
    required property var shell
    readonly property var plan: shell.plan

    title: qsTr("My view")
    subtitle: qsTr("What you can see from where you stand")
    scrolls: true
    maximumWidth: 900
    spacing: Theme.spaceS

    readonly property string place: plan.latitude + "," + plan.longitude
    function usePlace() { lightPollutionService.setPlace(plan.latitude, plan.longitude) }
    onPlaceChanged: usePlace()
    Component.onCompleted: usePlace()

    ToolRow {
        width: parent.width
        glyph: "place"
        title: qsTr("Location")
        body: page.shell.hasLocation ? page.plan.latitude.toFixed(4) + "°, " + page.plan.longitude.toFixed(4) + "°" + (appSettings.locationPinned ? "" : "   " + locationService.status) : qsTr("Not set")
        AppButton { text: qsTr("Find it"); enabled: !locationService.searching; onClicked: page.shell.findLocation() }
        AppButton { text: qsTr("Change…"); onClicked: page.shell.askLocation() }
    }
    ToolRow {
        width: parent.width
        glyph: "tonight"
        title: qsTr("Directions you can see")
        body: qsTr("Turn off the ones blocked by trees or buildings.")
        AppButton {
            text: qsTr("Reset")
            enabled: page.plan.viewAreaActive
            onClicked: { page.plan.viewSectors = [true, true, true, true, true, true, true, true]; page.plan.viewMinAlt = 15 }
        }
        below: [
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: page.plan.sectorNames
                    Button {
                        required property int index
                        required property string modelData
                        text: modelData
                        width: 48
                        checkable: true
                        checked: page.plan.viewSectors[index] === true
                        onClicked: { page.plan.toggleSector(index); checked = Qt.binding(function() { return page.plan.viewSectors[index] === true }) }
                    }
                }
            },
            Flow {
                Layout.fillWidth: true
                spacing: Theme.spaceS
                AppText { text: qsTr("Lowest height you can see"); font.pixelSize: Theme.textS }
                SpinBox {
                    from: 0
                    to: 90
                    value: Math.round(page.plan.viewMinAlt)
                    onValueModified: page.plan.viewMinAlt = value
                }
                AppText { text: qsTr("degrees above the horizon"); soft: true; font.pixelSize: Theme.textS }
            },
            CheckBox {
                text: qsTr("Only show objects I can see from here")
                checked: page.plan.viewFilterEnabled
                onToggled: page.plan.viewFilterEnabled = checked
            }
        ]
    }
    ToolRow {
        width: parent.width
        glyph: "globe"
        title: qsTr("Light pollution")
        body: !page.shell.hasLocation ? qsTr("Set your location first.")
              : lightPollutionService.available
                ? qsTr("Bortle %1 of 9, %2.").arg(lightPollutionService.bortleClass).arg(lightPollutionService.bortleLabel) + " "
                  + (lightPollutionService.estimated ? qsTr("Estimated from a satellite picture of the lights around you. If it looks wrong, choose what fits better.")
                                                     : qsTr("This is your own choice for this place."))
                : qsTr("Choose what fits this place best. Meridian remembers it for each place.")
        AppButton {
            objectName: "forgetSky"
            text: qsTr("Use the estimate")
            enabled: lightPollutionService.available && !lightPollutionService.estimated
            onClicked: lightPollutionService.choose(0)
        }
        below: [
            Row {
                spacing: 4
                Repeater {
                    model: 9
                    Rectangle {
                        required property int index
                        readonly property bool on: lightPollutionService.available && index < lightPollutionService.bortleClass
                        width: 26; height: 26; radius: 13
                        color: on ? page.plan.bortleColor(lightPollutionService.bortleClass) : "transparent"
                        border.color: on ? color : Theme.line
                        AppText { anchors.centerIn: parent; text: index + 1; font.pixelSize: 13; color: parent.on ? "white" : Theme.textSoft }
                    }
                }
            },
            GridLayout {
                Layout.fillWidth: true
                enabled: page.shell.hasLocation
                columns: page.width >= 640 ? 2 : 1
                columnSpacing: Theme.spaceS
                rowSpacing: Theme.spaceS
                Repeater {
                    model: lightPollutionService.labels
                    Choice {
                        required property int index
                        required property string modelData
                        objectName: "sky-" + (index + 1)
                        Layout.fillHeight: false
                        text: (index + 1) + "  " + modelData
                        checked: lightPollutionService.bortleClass === index + 1
                        onClicked: {
                            lightPollutionService.choose(index + 1)
                            checked = Qt.binding(function() { return lightPollutionService.bortleClass === index + 1 })
                        }
                    }
                }
            },
            AppText {
                Layout.fillWidth: true
                text: qsTr("Not sure? If you see the Milky Way clearly on a night without the Moon, choose 4 or less. If you see only the brightest stars, choose 8 or 9.")
                soft: true
                font.pixelSize: Theme.textS
            }
        ]
    }
}
