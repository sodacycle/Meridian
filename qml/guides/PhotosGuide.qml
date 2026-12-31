import QtQuick

QtObject {
    id: guide

    property var shell

    readonly property var pages: ["objects", "nights", "lightcurves", "viewer", "files", "totals", "calibration", "paths"]
    readonly property var viewer: shell && shell.viewerManager.hasFile ? shell.viewerManager.reusedViewer : null

    readonly property bool combined: viewer !== null && (viewer.filePath === stackingService.resultPath || viewer.filePath === sirilService.resultPath
                                                         || /^(mosaic_)?stacked_/i.test(viewer.filePath.split("/").pop()))

    function goal(page) {
        return page === "objects" ? qsTr("At the end, you can open the photos of any object and start a picture from them.")
             : page === "nights"  ? qsTr("At the end, you can find any night and open the photos you took then.")
             : page === "lightcurves" ? qsTr("At the end, you can read how the brightness of a star changed, and how sure that is.")
             : page === "viewer" && combined ? qsTr("At the end, your picture is finished and saved, ready to share.")
             : page === "viewer"  ? qsTr("At the end, you have looked closely at a photo, left it out if it is weak, or saved it as a picture to share.")
             : page === "files"   ? qsTr("At the end, you can find and open any single photo.")
             : page === "totals"  ? qsTr("At the end, you know how long you have photographed each object.")
             : page === "calibration" ? qsTr("At the end, you know which darks, flats and bias frames you have and how to use them.")
                                      : qsTr("At the end, you know which of your objects stand well in the sky tonight.")
    }

    function steps(page) {
        if (page === "lightcurves") return curves()
        if (shell.gallery.count === 0 && !(page === "viewer" && viewer)) return nothingYet()
        return page === "objects" ? objects() : page === "nights" ? nights() : page === "viewer" ? photo()
             : page === "files" ? files() : page === "totals" ? totals() : page === "calibration" ? calibration() : paths()
    }

    function nothingYet() {
        return [
            { key: "reading", title: qsTr("Reading your photos"), busy: scanner.running, when: scanner.running, lead: true,
              body: qsTr("Meridian is reading your folders. The first time takes longest. Stop, at the bottom of the window, ends it at any time.") },
            { key: "empty", title: qsTr("First, bring in some photos"), next: "ready", when: !scanner.running, lead: true,
              body: qsTr("There are no photos here yet. Copy and sort brings them from your telescope or from a folder. If yours are sorted already, add their folder in Folders.") }
        ]
    }

    function objects() {
        if (shell.gallery.count === 0) return nothingYet()
        var chosen = shell.currentTarget !== ""
        var choose = qsTr("Choose an object"), more = qsTr("More on this page")
        return [
            { key: "choose", part: choose, title: qsTr("Choose an object"), point: "photoGrid", done: chosen,
              body: qsTr("Every card is one object you photographed. Click a card to choose it.") },
            { key: "sort", part: choose, title: qsTr("Put them in another order"), point: "objectSort", when: shell.gallery.count > 1,
              body: qsTr("At the top, Sort puts the newest objects first, or those with the most photos, those that are best tonight, and more.") },
            { key: "look", part: choose, title: qsTr("Look at its photos"), point: "lookAtPhotos", when: chosen,
              body: qsTr("At the bottom, press Look at the photos. They open one by one in the Photo viewer, where you can leave out weak ones.") },
            { key: "picture", part: choose, title: qsTr("Turn them into one picture"), point: "makeOnePicture", when: chosen,
              body: qsTr("At the bottom, press Make one picture. The photos are lined up on their stars and combined, so faint detail comes through.") },
            { key: "card", part: more, title: qsTr("The picture on the card"), point: "photoGrid", when: appSettings.advanced,
              body: qsTr("Meridian picks a finished picture of the object if there is one. To pick another, open it in the Photo viewer and press Use as object's picture. Automatic picture undoes that.") },
            { key: "seestar", part: more, title: qsTr("Your Seestar is connected"), point: "seestarBar",
              body: qsTr("Copy and sort brings its new photos to this computer. Show its photos only shows them.") },
            { key: "new", part: more, title: qsTr("Newer photos"), point: "lookForNew",
              body: qsTr("At the top, Look for new reads your folders again. Your files are not changed.") },
            { key: "end", part: more, title: qsTr("That is this page"), next: "picture",
              body: qsTr("You know where your photos are and how to open them. Next, make a picture from them.") }
        ]
    }

    function nights() {
        var days = shell.calendar
        var some = days.calendarDays.some(function(day) { return Object.keys(day.sessions).length > 0 })
        var filtered = days.activeTargetFilter !== "" || days.activeCatalogFilter !== ""
        var read = qsTr("Read the calendar"), open = qsTr("Open a night")
        return [
            { key: "filter", part: read, title: qsTr("Not everything is shown"), point: "calendarShowAll", when: filtered,
              body: qsTr("The calendar shows only a part of your objects now. At the top, press Show all objects.") },
            { key: "move", part: read, title: some ? qsTr("Go through the months") : qsTr("No photos in this period"), point: "calendarMove",
              body: some ? qsTr("The arrows beside the date go to earlier and later nights.")
                         : qsTr("You took no photos on these days. Use the left arrow to go back to earlier nights.") },
            { key: "read", part: read, title: qsTr("Read a day"), point: "calendarDays",
              body: qsTr("A coloured frame marks a night with photos. Each bar is one object, with the minutes you spent on it. Photos taken after midnight belong to the evening before.") },
            { key: "sky", part: read, title: qsTr("Moon and weather"), point: "calendarDays",
              body: qsTr("The small Moon shows how full it was. Nights with photos also show the clouds, the temperature and the damp in the air, if Meridian could get the weather.") },
            { key: "view", part: open, title: qsTr("See more of each night"), point: "calendarView",
              body: qsTr("View, at the top right, changes how much you see: Compact a month, Normal a week, Detailed three days.") },
            { key: "open", part: open, title: qsTr("Open a night"), point: "calendarDays", when: some,
              body: qsTr("Click the name of an object. All files opens with just the photos of that night. Click a photo there to see it.") },
            { key: "end", part: open, title: qsTr("That is the calendar"), next: "objects",
              body: qsTr("You can find any night and its photos here. To see all photos of one object, go to Objects.") }
        ]
    }

    function curves() {
        if (!lightCurves.hasStars) {
            return [
                { key: "reading", title: qsTr("Reading your measurements"), busy: lightCurves.reading, when: lightCurves.reading, lead: true,
                  body: qsTr("Meridian is reading the files with your measurements. This does not change them.") },
                { key: "empty", title: qsTr("First, measure a star"), point: "curvesCopy", next: "ready", when: !lightCurves.reading, lead: true,
                  body: qsTr("In the Seestar app, choose Stargazing, then Photometry, and press Start Logging. Afterwards, Copy and sort brings the measurements here with your photos.") }
            ]
        }
        var read = qsTr("Read the graph"), sure = qsTr("How sure is it?"), more = qsTr("More tools")
        return [
            { key: "choose", part: read, title: qsTr("Choose a star"), point: "curveStars",
              body: qsTr("On the left are the stars you measured, the newest first. Click one to see its graph.") },
            { key: "night", part: read, title: qsTr("All nights or one"), point: "curveNight",
              body: qsTr("You measured this star on several nights, and each has its own colour. At the top right, choose one night to see it larger.") },
            { key: "graph", part: read, title: qsTr("Brighter is up"), point: "curveGraph",
              body: qsTr("Every dot is one measurement, and time runs from left to right. When the line goes up, the star became brighter. When it goes down, it became fainter.") },
            { key: "magnitude", part: read, title: qsTr("What the numbers mean"), point: "curveGraph",
              body: qsTr("The numbers on the left are magnitudes. A smaller number is a brighter star: 7 is brighter than 8. Rest the mouse on a dot to see its time and magnitude.") },
            { key: "sentence", part: sure, title: qsTr("The same in words"), point: "curveSentence",
              body: qsTr("Under the graph, Meridian says what changed and by how much. It only speaks of a change that is clearly larger than the measuring error.") },
            { key: "weak", part: sure, title: qsTr("Open circles"), point: "curveGraph",
              body: qsTr("An open circle is a less reliable measurement. Rest the mouse on it to see why. The line leaves these out.") },
            { key: "clouds", part: sure, title: qsTr("Is it really the star?"), point: "curveGraph",
              body: qsTr("Clouds and haze can look like a change. If other stars from the same time dip as well, it was probably the sky. Measure the star again on a clear night.") }
        ].concat(appSettings.advanced ? [
            { key: "views", part: more, title: qsTr("Look more closely"), point: "curveView",
              body: qsTr("This list shows the graph, a table, or how far the star moved on the photos. Adjust, beside it, sets the averages and what counts as less reliable.") },
            { key: "save", part: more, title: qsTr("Save it"), point: "curveSave",
              body: qsTr("Save keeps the graph as a picture, or the numbers for a spreadsheet or for VStar, a free program for variable stars.") }
        ] : [], [
            { key: "end", part: appSettings.advanced ? more : sure, title: qsTr("That is a light curve"), next: "ready",
              body: qsTr("When you have measured the star again, Copy and sort adds the new night to its graph.") }
        ])
    }

    function photo() {
        if (!viewer) {
            return [
                { key: "pick", title: qsTr("Pick an object first"), next: "objects", lead: true,
                  body: qsTr("The Photo viewer shows the photos of one object. Choose the object in Objects and press Look at the photos.") }
            ]
        }
        var saving = pictureService.saving
        var saved = pictureService.savedPath !== "" && !saving
        var look = qsTr("Look at it"), finish = combined ? qsTr("Finish it") : look, save = qsTr("Save it")
        var panel = viewer.glowPanel, removing = combined && panel !== null && panel.on
        var mode = panel !== null ? panel.glow.mode : "off"
        var sort = combined ? save : qsTr("Leave out weak ones")
        return [
            { key: "step", part: finish, title: qsTr("Step through the photos"), point: "viewerStep", when: !combined && viewer.fileCount > 1,
              body: qsTr("At the top right, press Next or Prev, or use the arrow keys.") },
            { key: "finish", part: finish, title: qsTr("Bring out the faint detail"), point: "finishPicture", when: combined, done: viewer.finish,
              body: qsTr("On the left, press Finish the picture. It removes light pollution and the green tint, and makes faint detail visible.") },
            { key: "check", part: finish, title: qsTr("Check the light pollution"), point: "glowMode", when: combined && panel !== null && panel.available,
              body: mode === "off" ? qsTr("On the left, Remove light pollution is off. Choose Automatic to take away the glow of lamps and the Moon.")
                  : mode === "auto" ? qsTr("On the left, Remove light pollution is on Automatic. Hold Before / after to see what it did. Is there glow left in a corner? Try Strong. Is part of your nebula gone? Choose Gentle.")
                                    : qsTr("On the left, you chose Gentle or Strong yourself. Hold Before / after to see what it did. Is there glow left in a corner? Try Strong. Is part of your nebula gone? Choose Gentle.") },
            { key: "stays", part: finish, title: qsTr("Something to look out for"), point: "glowWarning", when: removing && panel.glow.warning !== "",
              body: qsTr("This line on the left says what may go wrong. Sharp steps often come from a few of the photos. Leave those out and combine again.") },
            { key: "tools", part: finish, title: qsTr("Set it by hand"), point: "glowTools", when: combined && panel !== null && panel.available && appSettings.advanced,
              body: qsTr("If you are not happy with it, press Light pollution tools. There you can protect your object and choose how the glow is removed. The tools have a guide of their own.") },
            { key: "trim", part: finish, title: qsTr("Cut off the border"), point: "trimEdges", when: combined,
              body: qsTr("On the left, turn on Trim the edges. It cuts off the black, uneven border where not all photos overlap. A mosaic nearly always needs it.") },
            { key: "zoom", part: look, title: qsTr("Look closer"), point: "viewerZoom",
              body: combined ? qsTr("At the top left, plus and minus make the picture larger and smaller. Fit shows all of it again.")
                             : qsTr("At the top left, plus and minus make the photo larger and smaller. Close up, good stars are small and round. Fit shows the whole photo again.") },
            { key: "auto", part: look, title: qsTr("Bright enough by itself"), point: "autoStretch", when: !combined,
              body: qsTr("Photos of the night sky are very dark. Leave Auto, on the left, turned on, and each one gets a brightness that suits it.") },
            { key: "sliders", part: look, title: qsTr("Adjust how it looks"), point: "brightness",
              body: qsTr("On the left, Brightness, Contrast and Saturation change only what you see, not the file. Reset puts them back.") },
            { key: "reject", part: sort, title: qsTr("Leave out a weak photo"), point: "viewerReject", when: !combined,
              body: viewer.isRejected ? qsTr("This photo is rejected, so it is left out of the picture. Unreject takes it back in.")
                                      : qsTr("Clouds, trails or blurred stars? On the left, press Reject. The photo is left out of the picture, but the file stays where it is.") },
            { key: "move", part: sort, title: qsTr("Put rejected photos away"), point: "moveRejected", when: !combined && viewer.rejectedCount > 0,
              body: qsTr("You can just leave them. Or press Move rejected, on the left, to put them in a folder of their own. Meridian asks first.") },
            { key: "save", part: save, title: qsTr("Save it to share"), point: "savePicture", when: !saving,
              body: qsTr("On the left, press Save as a picture and choose a name and a folder. JPEG is best for sharing. The original stays as it is.") },
            { key: "saving", part: save, title: qsTr("Saving"), point: "stopSaving", busy: saving, when: saving,
              body: qsTr("The picture is being saved. Stop ends it.") },
            { key: "saved", part: save, title: qsTr("Saved"), point: "saveNote", arrived: saved, when: saved,
              body: qsTr("The green text says where the picture is. Click it to open the folder.") },
            { key: "siril", part: save, title: qsTr("Go on in Siril"), point: "glowSave", when: removing,
              body: qsTr("On the left, Save for Siril makes a new FITS file with the glow removed. Skip this if you only want a picture to share.") },
            { key: "card", part: save, title: qsTr("Show it in Objects"), point: "objectPicture",
              body: qsTr("On the left, Use as object's picture shows this one on the card of the object. Otherwise Meridian picks one by itself.") },
            { key: "end", part: save, title: combined ? qsTr("Your finished picture") : qsTr("Next, make a picture"), next: combined ? "objects" : "picture",
              body: combined ? qsTr("You can save it as often as you like. The combined file still has everything in it, so you can finish it in another way later. Next, choose another object.")
                             : qsTr("One photo shows little. Many photos of the same object together make a clear picture.") }
        ]
    }

    function files() {
        var view = shell.filesPage.view
        var find = qsTr("Find a photo"), use = qsTr("Use it")
        return [
            { key: "filter", part: find, title: qsTr("Only a part is shown"), point: "showAllFiles", when: view.filtered,
              body: qsTr("The list shows only what is named at the top. At the top of the list, press Show All.") },
            { key: "sort", part: find, title: qsTr("Sort and find"), point: "fileHeadings", when: view.displayCount > 0,
              body: qsTr("Click a heading at the top of the list to sort by it, and again to turn the order around.") },
            { key: "numbers", part: find, title: qsTr("What the numbers mean"), point: "fileRows", when: view.displayCount > 0,
              body: qsTr("Every row is one file. Exposure Time s is how many seconds the photo took. Number of Subs is how many photos are combined in it.") },
            { key: "open", part: use, title: qsTr("Open a photo"), point: "fileRows", when: view.displayCount > 0,
              body: appSettings.launchViewerOnSelect ? qsTr("Click a row to open the photo in the Photo viewer.") : qsTr("Click a row to choose it, then press Open at the top to see it in the Photo viewer.") },
            { key: "reject", part: use, title: qsTr("Reject and Delete"), point: "fileReject",
              body: qsTr("These two buttons at the top are for the chosen row. Reject moves the file to a folder called rejected. Delete moves it to the Trash, where you can get it back.") },
            { key: "end", part: use, title: qsTr("That is every file"), next: "totals",
              body: qsTr("You can find any photo here with all its details. Totals adds them up for each object.") }
        ]
    }

    function totals() {
        return [
            { key: "objects", title: qsTr("Time for each object"), point: "totalsByObject",
              body: qsTr("Total time is how long you photographed an object, all nights together. More time gives a cleaner picture. Click a heading to sort.") },
            { key: "click", title: qsTr("Open an object"), point: "totalsByObject",
              body: qsTr("Click a row to see the photos of that object in All files.") },
            { key: "catalogs", title: qsTr("Your collection"), point: "totalsByCatalog",
              body: qsTr("Catalogs are well-known lists of objects, such as Messier. Each box shows how many of them you have. Click one to see its photos.") },
            { key: "report", title: qsTr("Keep or print it"), point: "saveReport",
              body: qsTr("At the top, Save a report goes to Reports, where you can save these numbers as a file.") },
            { key: "end", title: qsTr("That is what you have"), next: "best",
              body: qsTr("Objects with little time are good ones to photograph again. Best picks shows what is well placed tonight.") }
        ]
    }

    function calibration() {
        var some = shell.calibrationView.rowCount > 0
        return some ? [
            { key: "what", title: qsTr("What these are"), point: "calibrationTable",
              body: qsTr("Darks are taken with the lens covered and remove noise. Flats show an even, bright surface and remove dust marks. Bias frames are the shortest possible darks.") },
            { key: "read", title: qsTr("Which ones fit"), point: "calibrationTable",
              body: qsTr("Every row is one kind. Darks should have the same exposure time and gain as your photos, and nearly the same temperature.") },
            { key: "end", title: qsTr("How to use them"), next: "stack",
              body: qsTr("On the Stacking page, turn on Apply calibration frames and press Find matching calibration. Meridian then takes the ones that fit.") }
        ] : [
            { key: "none", title: qsTr("No calibration frames"), lead: true,
              body: qsTr("Your folders hold no darks, flats or bias frames. A Seestar does not need them. With another telescope, add their folder in Folders and they appear here.") }
        ]
    }

    function paths() {
        return [
            { key: "drawing", title: qsTr("Read the drawing"), point: "skyPathsDrawing",
              body: qsTr("Each line is one object you photographed and how it crosses your sky tonight. The times are at the bottom, and higher up means higher in the sky.") },
            { key: "height", title: qsTr("Good and bad heights"), point: "skyPathsDrawing",
              body: qsTr("Objects above the 30° line give clearer photos, because there is less air in the way. Below 15° most are not worth it.") },
            { key: "names", title: qsTr("Pick out one object"), point: "skyPathNames",
              body: qsTr("Under the drawing, click a name to make its line stand out. Click it again to see them all.") },
            { key: "end", title: qsTr("Photograph one again"), next: "plan",
              body: qsTr("You can now see which of your objects are well placed. Plan ahead lets you pick a night for one.") }
        ]
    }
}
