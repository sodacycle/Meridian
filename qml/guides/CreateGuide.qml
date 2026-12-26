import QtQuick

QtObject {
    id: guide

    property var shell

    readonly property var pages: ["picture", "stack", "blink", "check"]
    readonly property var viewer: shell && shell.viewerManager.hasFile ? shell.viewerManager.reusedViewer : null

    function goal(page) {
        if (page === "picture") return qsTr("At the end, many photos of one object have become one clear picture.")
        if (page === "blink") return qsTr("At the end, the photos with trails, clouds or blurred stars are left out.")
        if (page === "check") return qsTr("At the end, Meridian has found the weak photos for you, and they are left out.")
        var view = viewer && shell.gallery.count > 0 ? viewer.stacking : null
        return !view ? qsTr("At the end, your photos are one clear picture, saved and ready to share.")
             : view.cometMode || view.looksLikeComet ? qsTr("At the end, your photos are one picture with a sharp comet, saved and ready to share.")
             : view.mosaicActive ? qsTr("At the end, your photos of %1 parts of the sky are one wide picture, saved and ready to share.").arg(view.significantPanels)
             : view.significantPanels >= 2 ? qsTr("At the end, the photos of one part of the sky are one clear picture, saved and ready to share.")
             : qsTr("At the end, your photos are one clear picture, saved and ready to share. Everything is already set to the usual choice, so you can also go straight to Combine.")
    }

    function steps(page) {
        if (page !== "stack" && shell.gallery.count === 0 && !stackingService.stacking) return nothingYet()
        return page === "picture" ? picture() : page === "stack" ? stack() : page === "blink" ? blink() : check()
    }

    function nothingYet() {
        return [
            { key: "reading", title: qsTr("Reading your photos"), busy: scanner.running, when: scanner.running, lead: true,
              body: qsTr("Meridian is reading your folders. The first time takes longest. Stop, at the bottom of the window, ends it at any time.") },
            { key: "empty", title: qsTr("First, bring in some photos"), when: !scanner.running, next: "ready", lead: true,
              body: qsTr("There are no photos here yet. Copy and sort brings them from your telescope or from a folder. If yours are sorted already, add their folder in Folders.") }
        ]
    }

    function picture() {
        shell.viewerManager.rejectedSet
        var advanced = appSettings.advanced
        var chosen = shell.currentTarget !== ""
        var count = chosen ? shell.viewerManager.usableCount(shell.currentTarget) : 0
        var running = stackingService.stacking
        var made = stackingService.resultPath !== "" && !running
        return [
            { key: "choose", title: qsTr("Pick an object"), point: "createList", done: chosen,
              body: qsTr("A clear picture is made from many photos of the same object. Click the object you want. More photos give a cleaner picture.") },
            { key: "few", title: qsTr("Not enough photos"), point: "createList", when: chosen && count < 2,
              body: qsTr("This object has fewer than two usable photos, so there is nothing to combine. Pick another one, or photograph it again.") },
            { key: "steps", title: qsTr("The usual order"), point: "createSteps", when: advanced && count >= 2,
              body: qsTr("View the frames to look at the photos, Cull weak frames to leave out bad ones, then Stack to combine the rest. Only the last one is needed.") },
            { key: "open", title: qsTr("Go on to combining"), point: "openStacking", when: !advanced && count >= 2 && !running,
              body: qsTr("On the right, press Continue to combining. The next page, Stacking, is already set up for these photos and has a guide of its own.") },
            { key: "siril", title: qsTr("If you prefer Siril"), point: "createSiril", when: count >= 1 && !running,
              body: qsTr("Open in Siril hands copies of the photos to Siril, a separate free program. You do not need it to make a picture here.") },
            { key: "wait", title: qsTr("Meridian is working"), point: "createProgress", busy: running, when: running,
              body: qsTr("The photos are being lined up and combined. You can use other pages meanwhile. Stop ends it, and then no picture is made.") },
            { key: "result", title: qsTr("Your picture is ready"), point: "openPicture", arrived: made, when: made,
              body: qsTr("Open the picture shows it in the Photo viewer. There you can brighten it, trim its edges and save it as JPEG, PNG or TIFF.") },
            { key: "end", title: qsTr("What comes next"), next: count >= 2 ? "stack" : undefined,
              body: qsTr("The photos are combined on the Stacking page. The finished picture is saved in a folder called Stacked, beside your photos. The photos themselves are not changed.") }
        ]
    }

    function stack() {
        var view = viewer ? viewer.stacking : null
        var running = stackingService.stacking
        if (!view && !running) {
            return shell.gallery.count === 0 ? nothingYet() : [
                { key: "pick", title: qsTr("Pick an object first"), next: "picture", lead: true,
                  body: qsTr("Stacking combines the photos of one object into one picture. Pick the object in Make a picture, then come back here.") }
            ]
        }
        if (!view) return []

        var advanced = appSettings.advanced
        var parts = view.significantPanels
        var comet = view.cometMode
        var mosaic = view.mosaicActive
        var asking = view.mosaicQuestion.opened
        var free = !running && !sirilService.running
        var made = stackingService.resultPath !== "" && !running
        var failed = stackingService.lastError !== "" && !running
        var enough = view.availableCount >= 2
        var button = mosaic ? qsTr("Combine into a mosaic") : qsTr("Combine the photos")

        var choose = qsTr("Choose the photos"), setup = qsTr("Set it up"), extras = qsTr("Colour and extras")
        var combine = qsTr("Combine"), finish = qsTr("Finish")
        var crowded = advanced || comet || view.looksLikeComet

        return [
            { key: "question", part: choose, title: qsTr("One wide picture, or one part?"), busy: asking, when: asking, over: true,
              body: qsTr("Your photos point at different parts of the sky. One wide picture joins them all. Only nearby photos uses just those close to the open one. You can change this later.") },
            { key: "few", part: choose, title: qsTr("Not enough photos"), point: "stackSummary", when: !enough && !running, next: "picture", lead: true,
              body: qsTr("Combining needs at least two photos of the same object that are not rejected. Pick another object in Make a picture.") },
            { key: "source", part: choose, title: qsTr("Which photos"), point: "stackSource", when: enough && free,
              body: qsTr("In the box at the top, All photos of this object is the usual choice. The other one uses only what is listed in All files, such as one night. Rejected photos are always left out.") },
            { key: "lined", part: choose, title: qsTr("The photo to line up to"), point: "linedUpTo", when: enough && free,
              body: qsTr("Lined up to, in the box at the top, names the photo all others are turned to fit. To use another, open a sharp one in the Photo viewer first.") },
            { key: "mosaic", part: choose, title: qsTr("How Meridian knows"), point: "mosaicChoice", when: parts >= 2 && !comet && enough && free,
              body: view.mosaicMode ? qsTr("Every photo holds the place the telescope pointed at. These are too far apart for one field. For a picture of just one part, choose Only the photos near the open one.")
                                    : qsTr("Every photo holds the place the telescope pointed at. These are too far apart for one field. To join them all, choose One wide picture (all photos).") },
            { key: "align", part: setup, title: qsTr("Line up on the stars"), point: "alignPhotos", when: enough && free, done: view.alignFrames ? undefined : false,
              body: view.alignFrames ? (mosaic ? qsTr("Keep the first tick under Options on. A mosaic needs it: the stars show Meridian where each photo belongs.")
                                               : qsTr("Keep the first tick under Options on. The stars move a little from photo to photo, and without it they turn into short lines."))
                                     : qsTr("The first tick under Options is off, so the photos are not lined up. Turn it on, unless they already fit.") },
            { key: "method", part: setup, title: qsTr("How to combine"), point: "combineMethod", when: enough && free,
              body: comet ? qsTr("Beside Combine, choose Sigma-clipped average for a comet. It fades the short lines the stars leave behind.")
                          : qsTr("Beside Combine, Average is the usual choice. Take Sigma-clipped average if satellites or planes crossed your photos. It is slower and needs 4 photos or more.") },
            { key: "best", part: setup, title: qsTr("Good photos count more"), point: "favourBest", when: enough && free && view.alignFrames,
              body: qsTr("Leave the tick at Let the best photos count more on. Below it, Every photo is the usual choice.") },
            { key: "comet", part: setup, title: view.looksLikeComet || comet ? qsTr("This looks like a comet") : qsTr("Only for comets"), point: "cometMode", when: enough && free,
              done: view.looksLikeComet || comet ? comet : undefined,
              body: view.looksLikeComet || comet ? qsTr("A comet moves between the stars, so it would come out blurred. Under Options, turn on This is a comet, and Meridian follows the comet instead.")
                                                 : qsTr("Leave This is a comet off, unless your object is one. Meridian then follows the comet instead of the stars.") },
            { key: "mark", part: setup, title: qsTr("Show where the comet is"), point: "markComet", when: comet && enough && free, done: view.cometMarks !== null, arrived: comet && view.cometMarks === null,
              body: qsTr("Under This is a comet, press Mark the comet. Two photos open. Click the comet's bright head in both, then press Follow the comet.") },
            { key: "output", part: crowded ? extras : setup, title: qsTr("Colour or grey"), point: "outputMode", when: enough && free,
              body: view.colourOutput ? qsTr("Beside Output, colour is chosen, because your camera takes colour photos. Leave Auto colour balance below it on, or the picture looks green.")
                                      : qsTr("Beside Output, Mono makes a grey picture and works for every photo. The colour choices only work for photos from a colour camera.") },
            { key: "calibration", part: crowded ? extras : setup, title: qsTr("Calibration frames"), point: "useCalibration", when: enough && free,
              body: view.calibrationEnabled ? qsTr("Press Find matching calibration, and Meridian looks for frames that fit your photos. Choose folders lets you pick them yourself.")
                                            : qsTr("Leave Apply calibration frames off for a Seestar. With another telescope, turn it on if you took darks, flats or bias frames. They remove noise and dust marks.") },
            { key: "drizzle", part: crowded ? extras : setup, title: qsTr("Drizzle"), point: "drizzle", when: advanced && enough && free,
              body: qsTr("Beside Drizzle, Off is the usual choice. With 30 photos or more it can bring out finer detail, but the picture gets much larger and takes longer.") },
            { key: "seams", part: crowded ? extras : setup, title: qsTr("Smooth joins"), point: "blendSeams", when: advanced && mosaic && enough && free,
              body: qsTr("Leave the three ticks above the button on. They hide the seams, even out the sky, and find a place for photos that share no stars with the others.") },
            { key: "start", part: combine, title: qsTr("Start"), point: "combinePhotos", when: enough && free, waits: true, done: made ? undefined : false,
              body: comet && view.cometMarks === null ? qsTr("The button works once the comet is marked. Go back and press Mark the comet.")
                  : mosaic ? qsTr("Press %1, below the options. It takes longer than one field, because every photo first gets its own place on the sky.").arg(button)
                  : qsTr("Press %1, below the options. A few photos take seconds, hundreds take many minutes. Your photos are not changed.").arg(button) },
            { key: "siril", part: combine, title: qsTr("Or use Siril"), point: "openInSirilCard", waits: true, when: enough && free && !made,
              body: qsTr("In the box below the button, Open in Siril hands copies of the photos to Siril, a separate free program. You do not need it to make a picture here.") },
            { key: "wait", part: combine, title: qsTr("Meridian is working"), point: "stackProgress", busy: running, when: running,
              body: mosaic ? qsTr("It finds the stars, places every photo on the sky and joins them. You can use other pages meanwhile. Stop ends it, and then no picture is made.")
                           : qsTr("It measures the photos, lines them up and combines them. You can use other pages meanwhile. Stop ends it, and then no picture is made.") },
            { key: "failed", part: combine, title: stackingService.stopped ? qsTr("Stopped") : qsTr("No picture this time"), point: "stackResult", arrived: failed, when: failed, waits: true,
              body: stackingService.stopped ? qsTr("No picture was made and your photos are unchanged. Press %1 to start again.").arg(button)
                                            : qsTr("The red box says what went wrong. Change that, then press %1 again. Your photos are unchanged.").arg(button) },
            { key: "result", part: finish, title: qsTr("Your picture is ready"), point: "stackResult", arrived: made, when: made,
              body: comet ? qsTr("The green box says how many photos were used and where the picture is. The comet is sharp and the stars are short lines. That is how it should be.")
                  : mosaic ? qsTr("The green box says how many photos were used and where the picture is. The edges are uneven, because the photos do not form a rectangle.")
                  : qsTr("The green box says how many photos were used and where the picture is: in a folder called Stacked, beside your photos.") },
            { key: "note", part: finish, title: qsTr("About the note"), point: "stackResult", when: made && stackingService.lastWarning !== "",
              body: qsTr("In the same box, the line with the warning sign says what was different from usual, such as photos that could not be used. The picture was still made.") },
            { key: "finish", part: finish, title: qsTr("Finish and save it"), point: "openResult", when: made,
              body: mosaic ? qsTr("In the green box, press Open Result in Viewer. There, Trim the edges cuts off the uneven border, Finish the picture brings out faint detail, and Save as a picture makes a file to share.")
                           : qsTr("In the green box, press Open Result in Viewer. There, Finish the picture brings out faint detail, and Save as a picture makes a JPEG, PNG or TIFF to share.") }
        ]
    }

    function blink() {
        var page = shell.blinkPage
        var chosen = shell.currentTarget !== ""
        var several = page.frames.length > 1
        var play = qsTr("Play them"), leave = qsTr("Leave out bad ones")
        return [
            { key: "choose", part: play, title: qsTr("Pick an object"), point: "blinkObject", done: chosen, waits: true,
              body: qsTr("Choose what you photographed in the list at the top. Its photos then appear here, in the order they were taken.") },
            { key: "play", part: play, title: qsTr("Play the photos"), point: "blinkPlay", when: several, done: page.playing,
              body: qsTr("Under the photo, press Play, or press the space bar. The photos follow one another like a film, and what changes catches your eye.") },
            { key: "watch", part: play, title: qsTr("What to look for"), point: "blinkView", when: several,
              body: qsTr("Look for bright lines from satellites, haze from clouds, and stars that are stretched or blurred. Click the photo to pause.") },
            { key: "speed", part: play, title: qsTr("Slower or closer"), point: "blinkSpeed", when: several,
              body: qsTr("At the bottom, Slow, Medium and Fast set the speed. 2× and 4×, beside them, show the photos larger.") },
            { key: "reject", part: leave, title: qsTr("Leave out a bad one"), point: "blinkReject", when: page.current !== null,
              body: qsTr("Stop at a bad photo and press Reject this photo under it, or the X key. It is left out of the picture but not moved or deleted. Press again to keep it.") },
            { key: "hide", part: leave, title: qsTr("Check the rest"), point: "blinkHide", when: several,
              body: qsTr("At the bottom, turn on Skip rejected photos and play again. Only the photos that will be used are shown.") },
            { key: "night", part: leave, title: qsTr("One night at a time"), point: "blinkNight",
              body: qsTr("If you photographed this object on several nights, choose one of them here.") },
            { key: "end", part: leave, title: qsTr("Ready for a picture"), when: chosen, next: "picture",
              body: qsTr("Bad photos you rejected are left out when you combine the others. Next, make the picture.") }
        ]
    }

    function check() {
        if (!viewer) {
            return [
                { key: "pick", title: qsTr("Pick an object first"), next: "objects", lead: true,
                  body: qsTr("Check photos finds the weak photos of one object. Choose the object in Objects, then come back here.") }
            ]
        }
        var page = viewer.culling
        var step = page.reviewMode !== "" ? 0 : page.step
        var looking = cullingService.recommending || cullingService.analyzing
        var checking = cullingService.batchAnalyzing
        var good = cullingService.controlValid
        var results = cullingService.batchResults.length > 0 && !checking
        var sample = qsTr("Find a good photo"), setup = qsTr("Start the check"), see = qsTr("See the result"), leave = qsTr("Leave out weak ones")
        return [
            { key: "control", part: sample, title: qsTr("1. A good photo to compare with"), point: ["recommendFirst", "recommendAgain"], when: step === 1 && !looking, waits: true, arrived: step === 1 && !looking && !good && !page.justApplied, done: good,
              body: cullingService.controlPath !== "" && !good ? qsTr("This photo is not good enough to compare with. Press Recommend for Me, or Choose Another to pick one yourself.")
                                                               : qsTr("Meridian compares every photo with one good photo. Press Recommend for Me to let it find a sharp, clean one, or choose one yourself.") },
            { key: "looking", part: sample, title: qsTr("Looking for a good photo"), point: ["stopRecommend", "stopControl"], busy: looking, when: looking,
              body: qsTr("Meridian measures the stars in your photos. Nothing is changed. Stop ends it.") },
            { key: "use", part: sample, title: qsTr("Use this photo"), point: "useControl", waits: true, when: step === 1 && good && !looking, arrived: step === 1 && good && !looking && !page.justApplied,
              body: qsTr("The numbers on the right describe this photo. If it looks good to you, press Use This Image.") },
            { key: "metrics", part: setup, title: qsTr("2. What to check"), point: "checkMetrics", when: step === 2, arrived: step === 2,
              body: qsTr("Leave them all on. They look at how many stars there are, how bright, sharp and round they are, and how much noise there is.") },
            { key: "parts", part: setup, title: qsTr("This is a mosaic"), point: "checkMosaic", when: step === 2,
              body: qsTr("Leave this on for a mosaic. Each photo is then compared with others of the same part of the sky, so parts with few stars are not rejected.") },
            { key: "strict", part: setup, title: qsTr("How strict"), point: "checkStrictness", when: step === 2,
              body: qsTr("Balanced is the usual choice. Conservative leaves out only clearly bad photos, Aggressive leaves out more. With Custom you set the limits yourself.") },
            { key: "analyze", part: setup, title: qsTr("Start the check"), point: "analyzePhotos", waits: true, when: step === 2, done: checking,
              body: good ? qsTr("Press Analyze Frames. Meridian then measures every photo. Nothing is rejected yet.")
                         : qsTr("The button works once there is a good photo to compare with. Click Control at the top to choose one.") },
            { key: "checking", part: setup, title: qsTr("Checking your photos"), point: "stopAnalysis", busy: checking, when: checking,
              body: qsTr("This takes a while when there are many photos. You can use other pages meanwhile. Stop ends it.") },
            { key: "results", part: see, title: qsTr("3. What was found"), point: "checkTally", when: step === 3 && results, arrived: step === 3 && results,
              body: qsTr("Pass is good. Borderline is a little weaker and is kept. Reject is much weaker and will be left out, unless you decide otherwise.") },
            { key: "none", part: see, title: qsTr("Nothing checked yet"), waits: true, when: step === 3 && !results && !checking,
              body: qsTr("Press Back to Analyze and start the check there.") },
            { key: "review", part: see, title: qsTr("See for yourself"), point: "reviewRejected", when: step === 3 && results,
              body: qsTr("Review Rejected and Review Borderline show the photos one by one, with the reason for each.") },
            { key: "decide", part: see, title: qsTr("Keep or reject"), point: "keepOrReject", waits: true, when: page.reviewMode !== "", arrived: page.reviewMode !== "",
              body: qsTr("Press Keep to use a photo after all, or Reject to leave it out. The Next button under the photo shows the next one. Finish Review takes you back.") },
            { key: "goon", part: see, title: qsTr("Go on"), point: "continueToApply", waits: true, when: step === 3 && results,
              body: qsTr("When you agree with the result, press Continue to Apply. Still nothing is rejected until the last button.") },
            { key: "apply", part: leave, title: qsTr("4. Leave out the weak ones"), point: "applyRejections", when: step === 4 && !page.hasApplied, arrived: step === 4 && !page.hasApplied,
              body: cullingService.rejectionCount > 0 ? qsTr("Press the button to mark the weak photos as rejected. They stay where they are, and you can undo it in the Photo viewer with Unreject.")
                                                      : qsTr("No photo is marked, so there is nothing to apply. All your photos will be used.") },
            { key: "end", part: leave, title: qsTr("After the check"), when: page.justApplied || step === 4, next: "picture", arrived: page.justApplied,
              body: qsTr("Photos marked as rejected are left out when you combine the others. No file is moved or deleted. Next, make the picture.") }
        ]
    }
}
