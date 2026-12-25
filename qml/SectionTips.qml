import QtQuick
import QtQuick.Layouts
import Meridian

Rectangle {
    id: tips

    property string section: ""
    property string page: ""
    property var reached: ({})

    signal pageWanted(string page)

    readonly property bool more: appSettings.advanced
    readonly property var steps: section === "ready" ? [
        { page: "ready",   title: qsTr("Copy and sort in one go"),
          body: qsTr("Answer the three questions and press the button. Every object gets its own folder, ready for stacking.") },
        { page: "ready",   title: qsTr("Your photos are safe"),
          body: qsTr("Nothing on the telescope is changed, and nothing you already have is overwritten. You can stop at any time and carry on later.") },
        { page: "folders", title: qsTr("Photos in other places"),
          body: qsTr("Folders lists every place Meridian looks for photos. You can add more, and they are only read.") }
    ] : section === "photos" ? [
        { page: "objects", title: qsTr("Your photos, by object"),
          body: qsTr("Click an object to choose it. Then look at its photos, or make one picture from them.") },
        { page: "nights",  title: qsTr("Night by night"),
          body: qsTr("The calendar shows what you photographed, with the weather and the Moon. Click a name to see its files.") },
        { page: "viewer",  title: qsTr("A closer look"),
          body: qsTr("In the photo viewer, the arrow keys step through the photos. Reject marks a weak one, so it is left out of the picture.") }
    ].concat(more ? [
        { page: "files",   title: qsTr("Every detail"),
          body: qsTr("All files lists what is stored in each photo. Click a heading to sort. Totals and Calibration frames add it all up.") }
    ] : []) : section === "create" ? [
        { page: "picture", title: qsTr("Many photos, one clear picture"),
          body: qsTr("Pick an object and press Continue to combining. Meridian lines its photos up on the stars, so faint detail comes through.") },
        { page: "blink",   title: qsTr("Spot the bad ones"),
          body: qsTr("Flip through plays the photos one after another, so clouds and trails jump out. Press X to leave a photo out.") }
    ].concat(more ? [
        { page: "check",   title: qsTr("Let Meridian find them"),
          body: qsTr("Check photos compares each photo with a good one and marks the weak ones. You decide what is left out.") },
        { page: "stack",   title: qsTr("Every choice for combining"),
          body: qsTr("Stacking starts with the usual settings, so you only need to change what you want to try.") }
    ] : []) : section === "tonight" ? [
        { page: "best",    title: qsTr("What to look at"),
          body: qsTr("These objects suit the place where you live. Click one to read about it and see the best time.") },
        { page: "moving",  title: qsTr("Planets and comets"),
          body: qsTr("They move from night to night, so they have a page of their own.") },
        { page: "plan",    title: qsTr("Plan your nights"),
          body: qsTr("Plan ahead is a calendar with the weather and the Moon. Add an object to a night and set its times to the minute.") }
    ].concat(more ? [
        { page: "view",    title: qsTr("Trees and houses in the way?"),
          body: qsTr("In My view, choose the directions you can see, and Meridian leaves out what is hidden.") }
    ] : []) : section === "tools" ? [
        { page: "reports", title: qsTr("Keep a record"),
          body: qsTr("Save a list of your objects or photos to print, share or open as a spreadsheet.") }
    ].concat(more ? [
        { page: "filetools", title: qsTr("Tidy your folders"),
          body: qsTr("File tools does one job at a time on every folder in your list. The Activity log shows what was done.") }
    ] : [
        { page: "", title: qsTr("There is more"),
          body: qsTr("Advanced, at the bottom of the menu, adds more pages and numbers. Turn it off again whenever you like.") }
    ]) : []

    readonly property bool shown: steps.length > 0 && appSettings.tipsSeen.indexOf(section) < 0
    readonly property int  at: Math.min(reached[section] || 0, steps.length - 1)
    readonly property var  step: shown && steps[at] ? steps[at] : null
    readonly property bool last: at === steps.length - 1
    readonly property bool elsewhere: step !== null && step.page !== "" && step.page !== page
    readonly property string pointsAt: !step ? "" : step.page === "" ? "advanced" : elsewhere ? step.page : ""

    function move(to) {
        var next = Object.assign({}, reached)
        next[section] = to
        reached = next
    }
    function follow() {
        if (!step || step.page === page) return
        for (var i = 0; i < steps.length; i++)
            if (steps[i].page === page) { move(i); return }
    }
    function next() {
        if (last) finish([section])
        else move(at + 1)
    }
    function finish(names) {
        appSettings.tipsSeen = appSettings.tipsSeen.concat(names.filter(function(name) { return appSettings.tipsSeen.indexOf(name) < 0 }))
    }

    onPageChanged: Qt.callLater(follow)

    Connections {
        target: appSettings
        function onTipsSeenChanged() { if (appSettings.tipsSeen.length === 0) tips.reached = ({}) }
    }

    visible: shown
    implicitHeight: shown ? lines.implicitHeight + 2 * Theme.spaceS : 0
    color: Theme.accentTint
    Accessible.role: Accessible.Grouping
    Accessible.name: step ? step.title + ". " + step.body : ""

    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.accentLow
    }

    GridLayout {
        id: lines
        readonly property bool narrow: tips.width - buttons.implicitWidth < 420
        readonly property bool stacked: narrow && title.implicitWidth + columnSpacing + buttons.implicitWidth > width
        anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter
                  leftMargin: Theme.spaceL; rightMargin: Theme.spaceL }
        columns: 2
        columnSpacing: Theme.spaceM
        rowSpacing: 2

        AppText {
            id: title
            Layout.row: 0
            Layout.column: 0
            Layout.columnSpan: lines.stacked ? 2 : 1
            Layout.fillWidth: true
            text: tips.step ? (tips.steps.length > 1 ? qsTr("%1 (%2 of %3)", "title of a tip, its number, and how many there are")
                                                       .arg(tips.step.title).arg(tips.at + 1).arg(tips.steps.length)
                                                     : tips.step.title) : ""
            color: Theme.accentHigh
            font.weight: Font.DemiBold
        }
        AppText {
            Layout.row: 1
            Layout.column: 0
            Layout.columnSpan: lines.narrow ? 2 : 1
            Layout.fillWidth: true
            text: tips.step ? tips.step.body : ""
            font.pixelSize: Theme.textS
        }
        RowLayout {
            id: buttons
            Layout.row: lines.stacked ? 2 : 0
            Layout.column: 1
            Layout.rowSpan: lines.narrow ? 1 : 2
            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
            spacing: Theme.spaceS
            AppButton {
                objectName: "tipsOff"
                quiet: true
                text: qsTr("No more tips")
                onClicked: tips.finish(["ready", "photos", "create", "tonight", "tools"])
            }
            AppButton {
                objectName: "tipsShow"
                visible: tips.elsewhere
                text: qsTr("Show me")
                onClicked: tips.pageWanted(tips.step.page)
            }
            AppButton {
                objectName: "tipsNext"
                text: tips.last ? qsTr("Got it") : qsTr("Next", "show the next tip")
                onClicked: tips.next()
            }
        }
    }
}
