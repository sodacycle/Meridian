import QtQuick

QtObject {
    id: guide

    property var shell

    readonly property var pages: ["reports", "filetools", "activity", "settings"]

    function goal(page) {
        return page === "reports"   ? qsTr("At the end, you have a file with everything you photographed, to print or to open as a spreadsheet.")
             : page === "filetools" ? qsTr("At the end, your folders are tidy and ready for Siril.")
             : page === "activity"  ? qsTr("At the end, you know what Meridian has done to your files.")
                                    : qsTr("At the end, Meridian works the way you like.")
    }
    function steps(page) {
        return page === "reports" ? reports() : page === "filetools" ? filetools() : page === "activity" ? activity() : page === "settings" ? settings() : []
    }

    function reports() {
        var some = exportService.hasData
        return [
            { key: "empty", title: qsTr("First, add some photos"), point: "reportEmpty", next: "folders", when: !some, lead: true,
              body: qsTr("There is nothing to save yet. Add your photos under Folders.") },
            { key: "print", title: qsTr("A report to print"), point: "reportPage", when: some,
              body: qsTr("In the first box, press Save… and choose a place. The file opens in a web browser.") },
            { key: "objects", title: qsTr("A list of objects"), point: "reportObjects", when: some,
              body: qsTr("In the second box, Save… makes a spreadsheet with one line for each object.") },
            { key: "photos", title: qsTr("A list of photos"), point: "reportPhotos", when: some,
              body: qsTr("In the third box, Save… makes a spreadsheet with one line for each photo.") },
            { key: "end", title: qsTr("Where it is saved"), when: some,
              body: qsTr("After you save, the line at the bottom of the window says where the file is.") }
        ]
    }

    function filetools() {
        var some = scanner.directories.length > 0, working = organizer.running
        var sort = qsTr("Sort"), clean = qsTr("Clean up")
        return [
            { key: "folder", part: sort, title: qsTr("Add a folder first"), point: "toolsNoFolders", when: !some, lead: true,
              body: qsTr("Press Add a folder in the box at the top.") },
            { key: "know", part: sort, title: qsTr("Before you start"), when: some,
              body: qsTr("These tools move files in every folder in your list. If you have only one copy of a photo, copy it somewhere else first.") },
            { key: "working", part: sort, title: qsTr("Let it work"), point: "toolProgress", when: working, busy: working,
              body: qsTr("The box at the top shows what is being done. Stop, beside it, ends the job.") },
            { key: "siril", part: sort, title: qsTr("Sort for Siril"), point: "toolSiril", when: some,
              body: qsTr("In the Siril Prep box, Start moves photos into the folders Siril looks for.") },
            { key: "stacked", part: sort, title: qsTr("Finished stacks"), point: "toolStacked", when: some,
              body: qsTr("In the Organize stacked files box, Start moves finished stacks into a folder of their own.") },
            { key: "jpegs", part: clean, title: qsTr("Find the JPEGs"), point: "toolJpegs", when: some,
              body: qsTr("In the Find JPEGs box, Start only makes a list. Nothing goes to the Trash until you say so.") },
            { key: "empty", part: clean, title: qsTr("Remove empty folders"), point: "toolEmpty", when: some,
              body: qsTr("In the Remove empty folders box, Start takes away folders with nothing in them.") },
            { key: "end", part: clean, title: qsTr("See what was done"), next: "activity", when: some,
              body: qsTr("The Activity log lists everything these tools have done.") }
        ]
    }

    function activity() {
        return [
            { key: "read", title: qsTr("Read it"), point: "logText", body: qsTr("Every job writes here what it did. The newest line is at the bottom.") },
            { key: "clear", title: qsTr("Empty it"), point: "logClear", body: qsTr("Clear, at the top, empties this page. Your files are not touched.") },
            { key: "end", title: qsTr("Starts empty each time"), body: qsTr("The log covers the time since you opened Meridian.") }
        ]
    }

    function settings() {
        var look = qsTr("Look"), rest = qsTr("Internet and telescope")
        return [
            { key: "language", part: look, title: qsTr("Language"), point: "languagePicker",
              body: qsTr("Choose the language in the first list. Same as this computer is the usual choice.") },
            { key: "clock", part: look, title: qsTr("Clock"), point: "clockPicker",
              body: qsTr("Choose which clock the times follow. Automatic suits most people.") },
            { key: "advanced", part: look, title: qsTr("More pages"), point: "showAdvanced",
              body: qsTr("Tick Show advanced tools to get more pages and more numbers.") },
            { key: "photos", part: look, title: qsTr("How photos open"), point: "settingsPhotos",
              body: qsTr("In the Application box, choose how photos open when you click them.") },
            { key: "web", part: rest, title: qsTr("From the internet"), point: "settingsWeb",
              body: qsTr("In this box, choose what Meridian keeps from the internet and which pictures Best picks shows.") },
            { key: "updates", part: rest, title: qsTr("Updates"), point: "updatesPicker",
              body: qsTr("Choose which new versions Meridian tells you about. It always asks before it changes anything.") },
            { key: "seestar", part: rest, title: qsTr("Your Seestar"), point: "settingsSeestar",
              body: qsTr("In the last box before Photos, choose where photos go and what happens when a Seestar is connected.") },
            { key: "save", part: qsTr("Save"), title: qsTr("Keep your changes"), point: "settingsSave",
              body: qsTr("Press Save at the top. Cancel, beside it, leaves everything as it was.") }
        ]
    }
}
