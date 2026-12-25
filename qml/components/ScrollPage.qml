import QtQuick
import Meridian

Flickable {
    id: page

    property real stepSize: 60

    function scrollBy(distance) {
        contentY = Math.max(0, Math.min(contentHeight - height, contentY + distance))
    }

    contentWidth: width
    clip: true
    boundsBehavior: Flickable.StopAtBounds

    Keys.onUpPressed: scrollBy(-stepSize)
    Keys.onDownPressed: scrollBy(stepSize)
    Keys.onPressed: function(event) {
        if (event.key === Qt.Key_PageUp)        scrollBy(-height * 0.9)
        else if (event.key === Qt.Key_PageDown) scrollBy(height * 0.9)
        else if (event.key === Qt.Key_Home)     scrollBy(-contentHeight)
        else if (event.key === Qt.Key_End)      scrollBy(contentHeight)
        else return
        event.accepted = true
    }
}
