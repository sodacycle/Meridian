import QtQuick
import Meridian

AppButton {
    id: control

    property var photos: function() { return [] }
    property string target: ""

    text: sirilService.opening ? qsTr("Copying %1 of %2… Stop").arg(sirilService.openDone).arg(sirilService.openTotal)
                               : qsTr("Open in Siril")
    onClicked: {
        if (sirilService.opening) sirilService.stopOpening()
        else sirilService.openFiles(control.photos(), control.target)
    }
}
