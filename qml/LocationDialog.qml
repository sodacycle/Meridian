import QtQuick
import Meridian

AppDialog {
    id: dialog

    required property var shell
    property bool searching: false

    title: qsTr("Where are you looking from?")
    onOpened: {
        latitudeField.text  = shell.hasLocation ? weatherService.latitude.toFixed(4)  : ""
        longitudeField.text = shell.hasLocation ? weatherService.longitude.toFixed(4) : ""
        latitudeField.forceActiveFocus()
    }

    function save() {
        if (!saveButton.enabled) return
        if (shell.setLocation(Number(latitudeField.text), Number(longitudeField.text)))
            dialog.close()
    }

    contentItem: Column {
        spacing: Theme.spaceM

        AppText {
            width: parent.width
            soft: true
            text: qsTr("Meridian can work it out from your device or internet connection, or you can type it in. A nearby town is close enough.")
        }
        AppButton {
            text: dialog.searching ? qsTr("Looking…") : qsTr("Find my location")
            enabled: !dialog.searching
            onClicked: {
                dialog.shell.findLocation()
                dialog.close()
            }
        }
        Row {
            spacing: Theme.spaceM
            Column {
                spacing: 4
                AppText { text: qsTr("Latitude"); font.pixelSize: Theme.textS }
                AppTextField {
                    id: latitudeField
                    placeholderText: qsTr("e.g. %1").arg("51.5")
                    Accessible.name: qsTr("Latitude")
                    validator: DoubleValidator { bottom: -90; top: 90; locale: "C"; notation: DoubleValidator.StandardNotation }
                    onAccepted: dialog.save()
                }
            }
            Column {
                spacing: 4
                AppText { text: qsTr("Longitude"); font.pixelSize: Theme.textS }
                AppTextField {
                    id: longitudeField
                    placeholderText: qsTr("e.g. %1").arg("-0.13")
                    Accessible.name: qsTr("Longitude")
                    validator: DoubleValidator { bottom: -180; top: 180; locale: "C"; notation: DoubleValidator.StandardNotation }
                    onAccepted: dialog.save()
                }
            }
        }
        AppText {
            width: parent.width
            soft: true
            font.pixelSize: Theme.textS
            text: qsTr("South and west are negative. Any map app shows these numbers for your town.")
        }
        Row {
            anchors.right: parent.right
            spacing: Theme.spaceS
            AppButton {
                text: qsTr("Cancel")
                quiet: true
                onClicked: dialog.close()
            }
            AppButton {
                id: saveButton
                text: qsTr("Use this place")
                primary: true
                enabled: latitudeField.acceptableInput && longitudeField.acceptableInput
                onClicked: dialog.save()
            }
        }
    }
}
