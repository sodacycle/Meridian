import QtQuick

QtObject {
    id: guide

    property var shell

    readonly property var pages: ["ready", "folders"]

    function goal(page) {
        return page === "ready" ? qsTr("At the end, your photos are on this computer, sorted by object and ready to combine.")
                                : qsTr("At the end, Meridian knows every place where you keep photos.")
    }
    function steps(page) { return page === "ready" ? ready() : page === "folders" ? folders() : [] }

    function ready() {
        var page = shell.readyPage
        var choose = qsTr("Choose"), copy = qsTr("Copy and sort")
        var telescope = page.fromTelescope, working = photoIntake.working
        var finished = page.finished && !working, failed = page.problem !== "" && !working
        var stopped = finished && page.result.cancelled === true
        var none = !photoIntake.looking && page.found.photos === 0
        var asking = !working && !page.finished
        return [
            { key: "source", part: choose, title: qsTr("Say where your photos are"), point: "readySource", when: asking,
              body: qsTr("Under 1, choose On my Seestar or Already on this computer.") },
            { key: "connect", part: choose, title: qsTr("Connect your Seestar"), point: "readyBanner", when: asking && telescope && !seestarService.hasMyWorks,
              body: qsTr("Plug it into this computer with its USB cable and switch it on. The box at the top changes when Meridian sees it.") },
            { key: "folder", part: choose, title: qsTr("Choose the folder"), point: "chooseFolder", when: asking, done: page.photosFolder !== "",
              body: telescope ? qsTr("Under 2, press the button and pick where your photos should go.")
                              : qsTr("Under 2, press the button and pick the folder that has your objects in it.") },
            { key: "jpegs", part: choose, title: qsTr("Decide about the JPEGs"), point: "readyJpegs", when: asking,
              body: qsTr("Under 3, choose what happens to the small preview pictures. Not sure? Keep them in their own folder.") },
            { key: "siril", part: choose, title: qsTr("Sort for Siril"), point: "sortForSiril", when: asking && appSettings.advanced,
              body: qsTr("Leave the tick at the end of 3 on, so that Siril and Meridian find each kind of photo.") },
            { key: "start", part: copy, title: none ? qsTr("Pick another folder") : qsTr("Start"), point: none ? "chooseFolder" : "startIntake", when: asking && !failed,
              body: none ? qsTr("No telescope photos were found there. Under 2, press Change… and pick another folder.")
                  : photoIntake.looking ? qsTr("Meridian is counting your photos. When it is ready, press the button at the bottom.")
                  : page.jpegs === "trash" ? qsTr("Press the button at the bottom. Meridian asks once more before any JPEG goes to the Trash.")
                  : telescope ? qsTr("Press Copy and sort at the bottom. Nothing on the telescope is changed.")
                              : qsTr("Press Sort my photos at the bottom. Nothing you have is overwritten.") },
            { key: "working", part: copy, title: qsTr("Let it work"), point: "readyProgress", when: working, busy: working,
              body: qsTr("The bar at the top shows how far it is. Stop, beside it, keeps everything done so far. You can use other pages meanwhile.") },
            { key: "failed", part: copy, title: qsTr("That did not work"), point: "readyBanner", when: failed, arrived: failed,
              body: qsTr("The box at the top says what went wrong. Put it right, then start again.") },
            { key: "stopped", part: copy, title: qsTr("You stopped it"), point: "sortMore", when: stopped && !failed, arrived: stopped && !failed,
              body: qsTr("What is done is safe. To carry on, press Sort more photos and start again.") },
            { key: "result", part: copy, title: qsTr("See the result"), point: "readyResult", when: finished && !failed && !stopped, arrived: finished && !failed && !stopped,
              body: page.result.waiting > 0 ? qsTr("The telescope is still saving some photos. Wait a minute, then press Sort more photos and start again.")
                  : page.result.duplicates > 0 ? qsTr("This box says what was done and where your photos are. Exact copies were set aside, and Meridian asks what to do with them.")
                  : qsTr("This box says what was done and where your photos are. Open folder shows them.") },
            { key: "end", part: copy, title: finished && !(page.result.waiting > 0) ? qsTr("Your photos are ready") : qsTr("What comes next"), next: "objects", when: !failed && !stopped,
              body: finished && !(page.result.waiting > 0) ? qsTr("They are sorted by object. Next, look at them under Objects.")
                             : qsTr("When your photos are sorted, you find them under Objects.") }
        ]
    }

    function folders() {
        var some = scanner.directories.length > 0, reading = scanner.running
        var none = shell.gallery.count === 0, first = 0
        return [
            { key: "add", title: qsTr("Add a folder"), point: "addFolder", done: some,
              body: qsTr("Press Add a folder at the top and pick one with photos in it. Folders inside it count too.") },
            { key: "reading", title: qsTr("Let Meridian read it"), point: "readingFolders", when: reading, busy: reading,
              body: qsTr("Your files are only read, not changed. Stop, beside the count at the top, ends it.") },
            { key: "new", title: qsTr("New photos later"), point: "lookForNew", when: some,
              body: qsTr("When you have put new photos in a folder, press Look for new at the top.") },
            { key: "remove", title: qsTr("Take one off the list"), point: "removeFolder-" + first, when: some,
              body: qsTr("Remove from list, beside a folder, only takes it off this list. The files stay where they are.") },
            { key: "end", title: none ? qsTr("No photos yet") : qsTr("Your folders are set"), next: none ? "ready" : "objects",
              body: none ? qsTr("There are no photos in your folders yet. Copy and sort brings them in from a Seestar.")
                         : qsTr("Next, look at your photos under Objects.") }
        ]
    }
}
