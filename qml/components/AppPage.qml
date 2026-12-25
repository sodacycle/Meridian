import QtQuick
import QtQuick.Controls
import Meridian

Item {
    id: page

    property alias title: header.title
    property alias subtitle: header.subtitle
    property alias actions: header.actions
    property bool scrolls: false
    property real maximumWidth: 100000
    property real spacing: Theme.spaceM
    default property alias content: column.data
    property alias area: fill.data
    readonly property real innerWidth: column.width
    readonly property real innerHeight: fill.height

    ScreenHeader {
        id: header
        anchors { left: parent.left; right: parent.right; top: parent.top }
    }

    Item {
        id: fill
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom
                  leftMargin: Theme.spaceL; rightMargin: Theme.spaceL; bottomMargin: Theme.spaceM }
        visible: !page.scrolls
    }

    ScrollPage {
        id: flick
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom }
        visible: page.scrolls
        contentHeight: column.height + Theme.spaceL
        ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }

        Column {
            id: column
            x: Theme.spaceL
            width: Math.min(page.maximumWidth, flick.width - 2 * Theme.spaceL)
            spacing: page.spacing
        }
    }
}
