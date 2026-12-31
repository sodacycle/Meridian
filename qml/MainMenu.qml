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
        readonly property string tip: menu && menu.tip !== undefined ? menu.tip : ""
        Accessible.role: Accessible.MenuItem
        Accessible.name: heading.text.replace(/&(.)/g, "$1")
        Accessible.description: tip
        Accessible.onPressAction: heading.triggered()
        font.pixelSize: Theme.textS
        padding: 6
        leftPadding: 12
        rightPadding: 12
        contentItem: Text {
            textFormat: Text.PlainText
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
        tip: qsTr("Bring photos in, add folders, stop what is running, settings and closing.")

        Action { text: qsTr("Copy and Sort Photos…"); property string tip: qsTr("Copy photos from your telescope, or sort the ones on this computer."); shortcut: "Ctrl+I"; onTriggered: mainMenu.shell.go("ready") }
        Action { text: qsTr("Add Folder…"); property string tip: mainMenu.shell.busy ? mainMenu.shell.waitTip : qsTr("Choose a folder with photos. Meridian only reads it."); shortcut: "Ctrl+O"; enabled: !mainMenu.shell.busy; onTriggered: mainMenu.shell.addFolder() }
        Action {
            text: qsTr("Look for New Photos")
            property string tip: scanner.directories.length === 0 ? qsTr("Add a folder first.") : mainMenu.shell.busy ? mainMenu.shell.waitTip : qsTr("Looks through the folders in your list for photos that were added or removed.")
            shortcut: "Ctrl+Shift+S"
            enabled: scanner.directories.length > 0 && !mainMenu.shell.busy
            onTriggered: scanner.scanDirectories()
        }
        Action {
            text: qsTr("Stop")
            property string tip: enabled ? qsTr("Stops everything Meridian is doing. What is already done stays.") : qsTr("Nothing is running now.")
            shortcut: "Ctrl+."
            objectName: "stopEverything"
            enabled: mainMenu.shell.working || objectPictures.reading || libraryPictures.reading
            onTriggered: mainMenu.shell.stopEverything()
        }
        AppMenuSeparator {}
        Action { text: qsTr("Settings…"); property string tip: qsTr("Language, clock, folders, updates and more."); shortcut: "Ctrl+,"; onTriggered: mainMenu.shell.go("settings") }
        Action { text: qsTr("Exit"); property string tip: qsTr("Closes Meridian. Jobs that are running are stopped."); shortcut: "Ctrl+Q"; onTriggered: Qt.quit() }
    }

    AppMenu {
        title: qsTr("&Go")
        tip: qsTr("Every section, with its keyboard shortcut.")

        Action { text: qsTr("Back"); property string tip: enabled ? qsTr("Goes back to the page you had open before.") : qsTr("There is no earlier page yet."); shortcut: "Alt+Left"; enabled: mainMenu.shell.canGoBack; onTriggered: mainMenu.shell.back() }
        Action { text: qsTr("Forward"); property string tip: enabled ? qsTr("Goes to the page you came back from.") : qsTr("Works after you have gone back."); shortcut: "Alt+Right"; enabled: mainMenu.shell.canGoForward; onTriggered: mainMenu.shell.forward() }
        AppMenuSeparator {}
        Action { text: qsTr("Get Ready"); property string tip: mainMenu.shell.tipFor("ready"); shortcut: "Ctrl+1"; onTriggered: mainMenu.shell.go("ready") }
        Action { text: qsTr("My Photos"); property string tip: mainMenu.shell.tipFor("photos"); shortcut: "Ctrl+2"; onTriggered: mainMenu.shell.go("photos") }
        Action { text: qsTr("Create"); property string tip: mainMenu.shell.tipFor("create");    shortcut: "Ctrl+3"; onTriggered: mainMenu.shell.go("create") }
        Action { text: qsTr("Tonight"); property string tip: mainMenu.shell.tipFor("tonight");   shortcut: "Ctrl+4"; onTriggered: mainMenu.shell.go("tonight") }
        Action { text: qsTr("Tools"); property string tip: mainMenu.shell.tipFor("tools");     shortcut: "Ctrl+5"; onTriggered: mainMenu.shell.go("tools") }
        AppMenuSeparator {}
        Action { text: qsTr("All Objects Tonight"); property string tip: mainMenu.shell.pageInfo("all").tip; shortcut: "Ctrl+P"; onTriggered: mainMenu.shell.go("all") }
        Action { text: qsTr("Sky Map"); property string tip: mainMenu.shell.pageInfo("sky").tip; shortcut: "Ctrl+Shift+P"; onTriggered: mainMenu.shell.go("sky") }
    }

    AppMenu {
        title: qsTr("&View")
        tip: qsTr("How much Meridian shows, and pages in their own window.")

        Action {
            text: qsTr("Show Advanced Tools")
            property string tip: qsTr("Shows or hides the extra pages, choices and numbers. The same as Advanced in the side menu.")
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
            property string tip: enabled ? qsTr("Moves this page to a second window. Close that window to bring it back.") : qsTr("The photo pages always stay in this window.")
            enabled: mainMenu.shell.viewerPages[mainMenu.shell.page] === undefined
            onTriggered: mainMenu.shell.popOut()
        }
        AppMenuSeparator {}
        AppMenu {
            title: qsTr("Photo Calendar")
            tip: qsTr("How many days the photo calendar shows at once.")
            ActionGroup { id: calendarViewGroup }
            Action {
                text: qsTr("Month")
                property string tip: qsTr("Opens the calendar with a whole month at once.")
                checkable: true
                ActionGroup.group: calendarViewGroup
                checked: mainMenu.shell.calendar.density === "Compact"
                onTriggered: { mainMenu.shell.calendar.density = "Compact"; mainMenu.shell.go("nights") }
            }
            Action {
                text: qsTr("Week")
                property string tip: qsTr("Opens the calendar with seven days, and more about each night.")
                checkable: true
                ActionGroup.group: calendarViewGroup
                checked: mainMenu.shell.calendar.density === "Normal"
                onTriggered: { mainMenu.shell.calendar.density = "Normal"; mainMenu.shell.go("nights") }
            }
            Action {
                text: qsTr("Three Days")
                property string tip: qsTr("Opens the calendar with three days, and everything about each night.")
                checkable: true
                ActionGroup.group: calendarViewGroup
                checked: mainMenu.shell.calendar.density === "Detailed"
                onTriggered: { mainMenu.shell.calendar.density = "Detailed"; mainMenu.shell.go("nights") }
            }
        }
    }

    AppMenu {
        title: qsTr("&Help")
        tip: qsTr("Explanations, privacy, updates and the version you have.")

        Action { text: qsTr("Meridian Help"); property string tip: qsTr("Explains every page."); shortcut: "F1"; onTriggered: mainMenu.shell.go("help") }
        Action { text: qsTr("Welcome Choices…"); property string tip: qsTr("Opens the first page again, where you say what you have. Your photos and settings stay."); onTriggered: window.openWelcome() }
        Action { text: qsTr("Access && Privacy…"); property string tip: qsTr("Shows what Meridian looks up on the internet, and what it does with your photos."); onTriggered: window.openPrivacy() }
        AppMenuSeparator {}
        Action { text: qsTr("Check for Updates…"); property string tip: qsTr("Looks on the internet for a newer version now. Nothing is changed until you say so."); onTriggered: mainMenu.shell.updateDialog.lookNow() }
        Action { text: qsTr("About Meridian…"); property string tip: qsTr("Shows the version you have, who made Meridian, and where its data comes from."); onTriggered: mainMenu.shell.aboutDialog.open() }
    }
}
