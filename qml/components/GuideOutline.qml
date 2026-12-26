import QtQuick
import Meridian

Rectangle {
    id: outline

    property Item target: null
    property bool shown: false
    readonly property string keepClear: "outlined"
    property bool inView: false

    function follow() {
        if (!shown || !target || !target.visible || !parent) { inView = false; return }
        var box = target.mapToItem(parent, 0, 0, target.width, target.height)
        var left = box.x - 4, top = box.y - 4, right = box.x + box.width + 4, bottom = box.y + box.height + 4
        for (var view = target.parent; view; view = view.parent) {
            if (view !== parent && !view.clip) continue
            var edge = view.mapToItem(parent, 0, 0, view.width, view.height)
            left = Math.max(left, edge.x)
            top = Math.max(top, edge.y)
            right = Math.min(right, edge.x + edge.width)
            bottom = Math.min(bottom, edge.y + edge.height)
            if (view === parent) break
        }
        inView = right - left > 8 && bottom - top > 8
        if (!inView) return
        x = left
        y = top
        width = right - left
        height = bottom - top
    }

    onTargetChanged: follow()
    onShownChanged: follow()

    objectName: "guideOutline"
    visible: shown && target !== null && inView
    enabled: false
    color: "transparent"
    radius: Theme.radiusS + 2
    border.width: 2
    border.color: Theme.accent
}
