import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import Meridian

Basic.MenuBar {
    id: mainMenu

    required property var shell

    background: Rectangle { color: Theme.rail }

    delegate: Basic.MenuBarItem {
        id: heading
        font.pixelSize: Theme.textS
        padding: 6
        leftPadding: 12
        rightPadding: 12
        contentItem: Text {
            text: heading.text.replace(/&/g, "")
            font: heading.font
            color: Theme.text
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            color: heading.highlighted || heading.hovered ? Theme.surfaceTop : "transparent"
        }
    }

    AppMenu {
        title: qsTr("&File")

        Action { text: qsTr("Copy and Sort Photos…"); shortcut: "Ctrl+I"; onTriggered: mainMenu.shell.go("ready") }
        Action { text: qsTr("Add Folder…"); shortcut: "Ctrl+O"; enabled: !mainMenu.shell.busy; onTriggered: mainMenu.shell.addFolder() }
        Action {
            text: qsTr("Look for New Photos")
            shortcut: "Ctrl+Shift+S"
            enabled: scanner.directories.length > 0 && !mainMenu.shell.busy
            onTriggered: scanner.scanDirectories()
        }
        Action {
            text: qsTr("Stop")
            shortcut: "Ctrl+."
            enabled: mainMenu.shell.working
            onTriggered: mainMenu.shell.stopEverything()
        }
        AppMenuSeparator {}
        Action { text: qsTr("Settings…"); shortcut: "Ctrl+,"; onTriggered: mainMenu.shell.go("settings") }
        Action { text: qsTr("Exit"); shortcut: "Ctrl+Q"; onTriggered: Qt.quit() }
    }

    AppMenu {
        title: qsTr("&Go")

        Action { text: qsTr("Back"); shortcut: "Alt+Left"; enabled: mainMenu.shell.canGoBack; onTriggered: mainMenu.shell.back() }
        Action { text: qsTr("Forward"); shortcut: "Alt+Right"; enabled: mainMenu.shell.canGoForward; onTriggered: mainMenu.shell.forward() }
        AppMenuSeparator {}
        Action { text: qsTr("Get Ready"); shortcut: "Ctrl+1"; onTriggered: mainMenu.shell.go("ready") }
        Action { text: qsTr("My Photos"); shortcut: "Ctrl+2"; onTriggered: mainMenu.shell.go("photos") }
        Action { text: qsTr("Create");    shortcut: "Ctrl+3"; onTriggered: mainMenu.shell.go("create") }
        Action { text: qsTr("Tonight");   shortcut: "Ctrl+4"; onTriggered: mainMenu.shell.go("tonight") }
        Action { text: qsTr("Tools");     shortcut: "Ctrl+5"; onTriggered: mainMenu.shell.go("tools") }
        AppMenuSeparator {}
        Action { text: qsTr("All Objects Tonight"); shortcut: "Ctrl+P"; onTriggered: mainMenu.shell.go("all") }
        Action { text: qsTr("Sky Map"); shortcut: "Ctrl+Shift+P"; onTriggered: mainMenu.shell.go("sky") }
    }

    AppMenu {
        title: qsTr("&View")

        Action {
            text: qsTr("Show Advanced Tools")
            checkable: true
            checked: appSettings.advanced
            onTriggered: {
                var wanted = checked
                checked = Qt.binding(function() { return appSettings.advanced })
                mainMenu.shell.setAdvanced(wanted)
            }
        }
        Action {
            text: qsTr("Open This Page in Its Own Window")
            enabled: mainMenu.shell.viewerPages[mainMenu.shell.page] === undefined
            onTriggered: mainMenu.shell.popOut()
        }
        AppMenuSeparator {}
        AppMenu {
            title: qsTr("Photo Calendar")
            ActionGroup { id: calendarViewGroup }
            Action {
                text: qsTr("Month")
                checkable: true
                ActionGroup.group: calendarViewGroup
                checked: mainMenu.shell.calendar.density === "Compact"
                onTriggered: { mainMenu.shell.calendar.density = "Compact"; mainMenu.shell.go("nights") }
            }
            Action {
                text: qsTr("Week")
                checkable: true
                ActionGroup.group: calendarViewGroup
                checked: mainMenu.shell.calendar.density === "Normal"
                onTriggered: { mainMenu.shell.calendar.density = "Normal"; mainMenu.shell.go("nights") }
            }
            Action {
                text: qsTr("Three Days")
                checkable: true
                ActionGroup.group: calendarViewGroup
                checked: mainMenu.shell.calendar.density === "Detailed"
                onTriggered: { mainMenu.shell.calendar.density = "Detailed"; mainMenu.shell.go("nights") }
            }
        }
    }

    AppMenu {
        title: qsTr("&Help")

        Action { text: qsTr("Meridian Help"); shortcut: "F1"; onTriggered: mainMenu.shell.go("help") }
        Action { text: qsTr("Welcome Choices…"); onTriggered: window.openWelcome() }
        Action { text: qsTr("Access && Privacy…"); onTriggered: window.openPrivacy() }
        AppMenuSeparator {}
        Action { text: qsTr("Check for Updates…"); onTriggered: mainMenu.shell.updateDialog.lookNow() }
        Action { text: qsTr("About Meridian…"); onTriggered: mainMenu.shell.aboutDialog.open() }
    }
}
