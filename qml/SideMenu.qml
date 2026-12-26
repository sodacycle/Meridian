import QtQuick
import QtQuick.Controls
import Meridian

Rectangle {
    id: menu

    required property var shell

    color: Theme.rail

    Row {
        id: history
        x: Theme.spaceS
        y: Theme.spaceS
        spacing: 2
        MenuButton {
            width: 44
            glyph: "back"
            label: qsTr("Back")
            tip: enabled ? qsTr("Goes back to the page you had open before. Keyboard: Alt and the left arrow.") : qsTr("There is no earlier page yet.")
            showLabel: false
            enabled: menu.shell.canGoBack
            onClicked: menu.shell.back()
        }
        MenuButton {
            width: 44
            glyph: "forward"
            label: qsTr("Forward")
            tip: enabled ? qsTr("Goes to the page you came back from. Keyboard: Alt and the right arrow.") : qsTr("Works after you have gone back.")
            showLabel: false
            enabled: menu.shell.canGoForward
            onClicked: menu.shell.forward()
        }
    }

    Flickable {
        anchors { left: parent.left; right: parent.right; top: history.bottom; topMargin: Theme.spaceS; bottom: bottomPart.top }
        contentWidth: width
        contentHeight: sections.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }

        Column {
            id: sections
            width: parent.width
            Accessible.role: Accessible.PageTabList
            Accessible.name: qsTr("Pages")

            Repeater {
                model: menu.shell.sections
                Column {
                    id: group
                    required property var modelData
                    readonly property bool open: menu.shell.section === modelData.key
                    width: sections.width

                    MenuButton {
                        objectName: "menu-" + group.modelData.key
                        width: parent.width
                        height: 46
                        glyph: group.modelData.glyph
                        label: group.modelData.label
                        tip: group.modelData.tip
                        strong: true
                        opened: group.open
                        onClicked: menu.shell.go(menu.shell.firstPage(group.modelData.key))
                    }
                    Repeater {
                        model: group.open ? menu.shell.pagesIn(group.modelData.key) : []
                        MenuButton {
                            required property var modelData
                            objectName: "page-" + modelData.key
                            width: group.width
                            height: 32
                            label: modelData.label
                            tip: modelData.tip
                            current: menu.shell.page === modelData.key
                            pointedAt: menu.shell.tips.pointsAt === modelData.key
                            onClicked: menu.shell.go(modelData.key)
                        }
                    }
                    Item { width: 1; height: group.open ? Theme.spaceS : 0 }
                }
            }
        }
    }

    Column {
        id: bottomPart
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; bottomMargin: Theme.spaceS }

        Rectangle { width: parent.width; height: 1; color: Theme.line }
        AdvancedSwitch {
            objectName: "advancedSwitch"
            x: Theme.spaceS
            width: parent.width - 2 * Theme.spaceS
            checked: appSettings.advanced
            pointedAt: menu.shell.tips.pointsAt === "advanced"
            onToggled: {
                var wanted = checked
                checked = Qt.binding(function() { return appSettings.advanced })
                menu.shell.setAdvanced(wanted)
            }
        }
        MenuButton {
            objectName: "menu-settings"
            width: parent.width
            height: 38
            glyph: "settings"
            label: qsTr("Settings")
            tip: qsTr("Language, clock, folders, updates and more.")
            opened: menu.shell.page === "settings"
            onClicked: menu.shell.go("settings")
        }
        MenuButton {
            objectName: "menu-help"
            width: parent.width
            height: 38
            glyph: "help"
            label: qsTr("Help")
            tip: qsTr("Explains every page.")
            opened: menu.shell.page === "help"
            onClicked: menu.shell.go("help")
        }
    }
}
