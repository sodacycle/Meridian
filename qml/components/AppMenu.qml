import QtQuick
import QtQuick.Controls.Basic as Basic
import Meridian

Basic.Menu {
    id: menu

    property string tip: ""

    padding: 5
    delegate: AppMenuItem {}

    function fitWidth() {
        var widest = 200
        for (var i = 0; i < count; i++) {
            var entry = itemAt(i)
            if (entry) widest = Math.max(widest, entry.implicitWidth)
        }
        contentWidth = widest
    }
    onAboutToShow: fitWidth()

    background: Rectangle {
        color: Theme.surfaceHigh
        border.color: Theme.lineStrong
        border.width: 1
        radius: Theme.radiusS
    }
}
