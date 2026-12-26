import QtQuick
import Meridian

AppButton {
    id: control

    property var photos: function() { return [] }
    property string target: ""
    property string offTip: qsTr("Choose something with photos first.")

    tip: sirilService.opening ? qsTr("Stops getting the photos ready, and removes the copies made so far. Your own photos stay as they are.")
       : !enabled ? offTip
       : qsTr("Puts copies of these photos in a folder of their own and starts Siril with them. This can take a while. Your own photos stay as they are.")

    text: sirilService.opening ? qsTr("Copying %1 of %2… Stop").arg(sirilService.openDone).arg(sirilService.openTotal)
                               : qsTr("Open in Siril")
    onClicked: {
        if (sirilService.opening) sirilService.stopOpening()
        else sirilService.openFiles(control.photos(), control.target)
    }
}
