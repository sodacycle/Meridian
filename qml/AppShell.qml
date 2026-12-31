import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import Meridian

Item {
    id: shell

    property string page: ""
    property string poppedPage: ""
    property var    trail: []
    property int    trailAt: -1
    property string currentTarget: ""
    property string notice: ""
    property int    jpgCount: 0
    property bool   keepUpPaused: false
    property var    leftJpegs: null

    property alias plan:          plan
    property alias gallery:       gallery
    property alias viewerManager: viewerManager
    property alias aboutDialog:   aboutDialog
    property alias updateDialog:  updateDialog
    property alias readyPage:     readyPage
    property alias filesPage:     filesPage
    property alias calendar:      calendar
    property alias log:           log
    property alias stage:         stage
    property alias tips:          tips
    property alias popHost:       popHost
    property alias popTips:       popTips
    property alias locationDialog: locationDialog
    property alias foldersPage:   foldersPage
    property alias blinkPage:     blinkPage
    property alias horizonPage:   horizonPage
    property alias reportsPage:   reportsPage
    property alias fileToolsPage: fileToolsPage
    property alias settingsPage:  settingsPage
    property alias skyMap:        skyMap
    property alias calibrationView: calibration
    property alias helpPage:      helpPage

    readonly property var sections: [
        { key: "ready",   label: qsTr("Get Ready"), glyph: "ready", tip: qsTr("Bring your photos in, and choose the folders Meridian looks in.") },
        { key: "photos",  label: qsTr("My Photos"), glyph: "photos", tip: qsTr("Everything you have photographed, by object, by night or one by one.") },
        { key: "create",  label: qsTr("Create"),    glyph: "create", tip: qsTr("Turn many photos of one object into a single clear picture.") },
        { key: "tonight", label: qsTr("Tonight"),   glyph: "tonight", tip: qsTr("What you can see from where you are, and when. Plan your nights here.") },
        { key: "tools",   label: qsTr("Tools"),     glyph: "tools", tip: qsTr("Save a record of your photos. With Advanced on, also jobs for your folders.") }
    ]
    readonly property var pages: [
        { key: "ready",       section: "ready",   label: qsTr("Copy and sort"), tip: qsTr("Copy photos from your telescope, or sort the ones already on this computer, ready for stacking.") },
        { key: "folders",     section: "ready",   label: qsTr("Folders"), tip: qsTr("The folders Meridian looks in for photos. Add one, or take one off the list.") },
        { key: "objects",     section: "photos",  label: qsTr("Objects"), tip: qsTr("Everything you have photographed, one card for each object.") },
        { key: "nights",      section: "photos",  label: qsTr("Calendar"), tip: qsTr("What you photographed each night, with the weather and the Moon.") },
        { key: "lightcurves", section: "photos",  label: qsTr("Light curves"), advanced: !lightCurves.hasStars, tip: qsTr("How the brightness of the stars you measured with the Seestar changed.") },
        { key: "viewer",      section: "photos",  label: qsTr("Photo viewer"), tip: qsTr("Look closely at the photos of one object, and leave weak ones out.") },
        { key: "files",       section: "photos",  label: qsTr("All files"),          advanced: true, tip: qsTr("Every photo in one list, with the details stored in it.") },
        { key: "totals",      section: "photos",  label: qsTr("Totals"),             advanced: true, tip: qsTr("How long you have photographed each object, and how much of each catalog you have.") },
        { key: "calibration", section: "photos",  label: qsTr("Calibration frames"), advanced: true, tip: qsTr("The darks, flats and bias frames found in your folders.") },
        { key: "paths",       section: "photos",  label: qsTr("Sky paths"),          advanced: true, tip: qsTr("How the objects you have photographed cross your sky.") },
        { key: "picture",     section: "create",  label: qsTr("Make a picture"), tip: qsTr("Combine the photos of one object into a single clear picture.") },
        { key: "blink",       section: "create",  label: qsTr("Flip through"), tip: qsTr("Play the photos of one object one after another, so clouds and trails jump out.") },
        { key: "check",       section: "create",  label: qsTr("Check photos"),       advanced: true, tip: qsTr("Compares each photo with a good one and marks the weak ones.") },
        { key: "stack",       section: "create",  label: qsTr("Stacking"),           advanced: true, tip: qsTr("Combine photos with every choice in your own hands.") },
        { key: "best",        section: "tonight", label: qsTr("Best picks"), tip: qsTr("Objects that suit your place and the month you choose.") },
        { key: "moving",      section: "tonight", label: qsTr("Planets and comets"), tip: qsTr("The planets, the Moon and comets you can see.") },
        { key: "all",         section: "tonight", label: qsTr("All objects"), tip: qsTr("Every object above your horizon that night, in a list you can search and sort.") },
        { key: "plan",        section: "tonight", label: qsTr("Plan ahead"), tip: qsTr("A calendar with the weather and the Moon, where you give objects a night and a time.") },
        { key: "view",        section: "tonight", label: qsTr("My view"),            advanced: true, tip: qsTr("Tell Meridian which directions trees and houses hide.") },
        { key: "sky",         section: "tonight", label: qsTr("Sky map"),            advanced: true, tip: qsTr("The whole sky above you, now or in the middle of the night you choose.") },
        { key: "reports",     section: "tools",   label: qsTr("Reports"), tip: qsTr("Save lists of your objects and photos to print or open as a spreadsheet.") },
        { key: "filetools",   section: "tools",   label: qsTr("File tools"),         advanced: true, tip: qsTr("Sort, tidy and clean up all the folders in your list, one job at a time.") },
        { key: "activity",    section: "tools",   label: qsTr("Activity log"),       advanced: true, tip: qsTr("What Meridian has done to your files since you opened it.") }
    ]
    readonly property var viewerPages: ({ viewer: 0, check: 2, stack: 3 })

    readonly property string section: {
        var found = pageInfo(page)
        return found ? found.section : ""
    }
    readonly property bool canGoBack:    trailAt > 0
    readonly property bool canGoForward: trailAt < trail.length - 1
    readonly property bool hasLocation:  weatherService.latitude !== 0 || weatherService.longitude !== 0
    readonly property bool busy:         scanner.running || organizer.running || photoIntake.working || photoIntake.trashing
    readonly property string waitTip: qsTr("Meridian is still busy with your files. Wait until that is finished, or press Stop at the bottom of the window.")

    function pageInfo(key) {
        for (var i = 0; i < pages.length; i++) if (pages[i].key === key) return pages[i]
        return null
    }
    function tipFor(name) {
        for (var i = 0; i < sections.length; i++) if (sections[i].key === name) return sections[i].tip
        return ""
    }
    function pagesIn(name) {
        return pages.filter(function(p) {
            return p.section === name && (appSettings.advanced || !p.advanced || p.key === shell.page)
        })
    }
    function firstPage(name) {
        for (var i = 0; i < pages.length; i++) if (pages[i].section === name) return pages[i].key
        return "ready"
    }

    function show(key) {
        shell.page = key
        if (viewerPages[key] !== undefined) {
            if (shell.currentTarget !== "" && viewerManager.shownTarget !== shell.currentTarget)
                viewerManager.loadTarget(shell.currentTarget)
            viewerManager.primaryViewer().activeSection = viewerPages[key]
        }
        else if (pageInfo(key)) appSettings.lastScreen = key
    }
    function go(name) {
        var key = name === "settings" || name === "help" || pageInfo(name) ? name : firstPage(name)
        if (key === shell.page) return
        trail = trail.slice(0, trailAt + 1).concat([key]).slice(-50)
        trailAt = trail.length - 1
        show(key)
    }
    function back() {
        if (!canGoBack) { go("objects"); return }
        trailAt--
        show(trail[trailAt])
    }
    function forward() {
        if (!canGoForward) return
        trailAt++
        show(trail[trailAt])
    }
    function setAdvanced(on) {
        appSettings.advanced = on
        var here = pageInfo(shell.page)
        if (!on && here && here.advanced) go(here.section)
    }
    function popOut() {
        if (page === "" || viewerPages[page] !== undefined) return
        poppedPage = page
        popWindow.show()
        popWindow.raise()
        popWindow.requestActivate()
    }

    function folderUrl(path) {
        return photoIntake.folderUrl(path)
    }

    property string sortedFolder: ""
    property bool copiesPostponed: false
    function askAboutCopies() {
        if (copiesPostponed || copiesDialog.opened || deleteJpgDialog.opened || photoIntake.working) return
        var waiting = photoIntake.waitingCopies([sortedFolder, appSettings.astroFolder].concat(scanner.directories))
        if (waiting.count === 0) return
        copiesDialog.waiting = waiting
        copiesDialog.open()
    }

    function addFolder() {
        var dir = scanner.selectDirectory()
        if (dir === "") return
        scanner.addDirectory(dir)
        scanner.scanDirectories()
    }
    function ensureFolder(path) {
        var covered = scanner.directories.some(function(d) { return path === d || path.indexOf(d.endsWith("/") ? d : d + "/") === 0 })
        if (!covered) scanner.addDirectory(path)
    }

    function choosePhotosTarget(name) { shell.currentTarget = name }
    function openCreate(name) {
        shell.currentTarget = name
        shell.go("picture")
    }
    function openFiles(target, date) {
        if (date) filesPage.view.filterByTargetAndDate(target, date)
        else filesPage.view.filterByTarget(target)
        shell.go("files")
    }

    function askLocation() { locationDialog.open() }
    function findLocation() {
        appSettings.unpinLocation()
        locationService.requestLocation()
    }
    function setLocation(latitude, longitude) {
        if (!appSettings.pinLocation(latitude, longitude)) return false
        weatherService.setLocation(latitude, longitude)
        lightPollutionService.setPlace(latitude, longitude)
        return true
    }

    function showOnSkyMap() {
        var chosen = plan.selectedObj
        if (chosen) {
            var place = plannerService.placeAt(chosen, plan.localMidnightUTC().getTime())
            var lst = plannerService.lst(plannerService.toJD(plan.localMidnightUTC().getTime()), plan.longitude)
            skyMap.focusAzDeg = plannerService.azimuthDeg(place.x, place.y, plan.latitude, lst)
        }
        shell.go("sky")
    }

    function addSeestarFolder() {
        if (!seestarService.hasMyWorks) return
        var path = seestarService.mountPath + "/MyWorks"
        if (scanner.directories.indexOf(path) === -1) {
            scanner.addDirectory(path)
            window.rememberTelescope(path)
        }
    }
    function recogniseSeestarFolder() {
        var path = seestarService.mountPath + "/MyWorks"
        if (seestarService.hasMyWorks && scanner.directories.indexOf(path) !== -1) window.rememberTelescope(path)
    }
    function noticeSeestar() {
        shell.recogniseSeestarFolder()
        if (appSettings.astroFolder === "" && scanner.directories.length === 0 && !sessionStore.hasSession) shell.addSeestarFolder()
    }
    function dropSeestarFolder() {
        shell.recogniseSeestarFolder()
        var row = scanner.directories.indexOf(window.seestarAutoAddedPath)
        if (row !== -1) scanner.removeDirectory(row)
        window.seestarAutoAddedPath = ""
    }

    function runTool(name) {
        if (shell.busy || scanner.directories.length === 0) return
        if (name === "siril") {
            log.add(qsTr("Sorting into Siril folders…"))
            organizer.sirilPrep(scanner.directories)
        } else if (name === "stacked") {
            log.add(qsTr("Organizing stacked files…"))
            organizer.organizeStacked(scanner.directories)
        } else if (name === "jpg") {
            log.add(qsTr("Looking for JPEGs…"))
            organizer.scanJpg(scanner.directories)
        } else if (name === "empty") {
            log.add(qsTr("Removing empty folders…"))
            organizer.removeEmptyFolders(scanner.directories)
        }
    }
    function clearJpgs() {
        shell.jpgCount = 0
        filesPage.view.showFits()
        log.add(qsTr("JPEG list cleared."))
    }
    function askDeleteJpgs() {
        deleteJpgDialog.offered = false
        deleteJpgDialog.open()
    }

    readonly property bool offersJpegs: leftJpegs !== null && appSettings.jpegChoice === "trash" && !working && window.page === ""
    function offerJpegs(result) {
        if (deleteJpgDialog.offered) deleteJpgDialog.close()
        leftJpegs = result.jpegsLeft > 0 && appSettings.offersJpegs(result.photosFolder, result.jpegsLeft) ? result : null
    }
    function askLeftJpegs() {
        photoIntake.cancel()
        deleteJpgDialog.offered = true
        deleteJpgDialog.source = seestarService.hasMyWorks ? seestarService.mountPath + "/MyWorks" : ""
        deleteJpgDialog.open()
    }
    function declineJpegs() {
        appSettings.declineJpegs(leftJpegs.photosFolder, leftJpegs.jpegsLeft)
        leftJpegs = null
    }

    function showTips() {
        appSettings.tipsSeen = []
        shell.say(qsTr("Each page shows its guide again the next time you open it."))
    }
    function toggleGuide(page) { (page === shell.poppedPage ? popTips : tips).toggle() }
    function startGuide(page) {
        var guide = page === shell.poppedPage ? popTips : tips
        glowGuide = page === "glow"
        shell.go(glowGuide ? "viewer" : page)
        guide.start()
    }

    property bool glowGuide: false
    readonly property bool glowToolsOpen: shell.page === "viewer" && viewerManager.hasFile && appSettings.advanced
                                          && viewerManager.reusedViewer.glowPanel !== null && viewerManager.reusedViewer.glowPanel.open
    onGlowToolsOpenChanged: {
        if (!glowToolsOpen) { if (!tips.begun.glow) glowGuide = false }
        else if ((!tips.shown || tips.opening) && !tips.isSeen("guides-off") && !tips.isSeen("guide-glow")) glowGuide = true
    }
    Connections {
        target: appSettings
        function onTipsSeenChanged() { if (appSettings.tipsSeen.length === 0) shell.glowGuide = false }
    }
    function guidesOff() { shell.say(qsTr("Guides are off. Press Guide at the top of a page to see its steps.")) }

    function say(message) {
        shell.notice = message
        noticeTimer.restart()
    }

    Component.onCompleted: {
        var last = pageInfo(appSettings.lastScreen)
        if (last && last.advanced && !appSettings.advanced) shell.go(last.section)
        else shell.go(appSettings.lastScreen !== "" ? appSettings.lastScreen : "objects")

        if (appSettings.locationPinned)
            shell.setLocation(appSettings.pinnedLatitude, appSettings.pinnedLongitude)
        else
            locationService.requestLocation()
        var carryOn = updateService.takeResume()
        if (!sessionStore.hasSession) shell.noticeSeestar()
        else if (carryOn) shell.resume()
        else resumeDialog.open()
        updateService.lookAtLaunch()
    }

    function resume() {
        viewerManager.resetViewer()
        scanner.loadSession()
        if (window.seestarAutoAddedPath === "" && seestarService.folderAway(window.lastTelescope)) window.seestarAutoAddedPath = window.lastTelescope
        if (!seestarService.hasMyWorks) shell.dropSeestarFolder()
        shell.noticeSeestar()
    }

    property bool updateWaiting: false
    readonly property bool mayOfferUpdate: updateWaiting && !jobRunning && window.page === "" && !resumeDialog.visible && !copiesDialog.visible
                                           && !locationDialog.visible && !deleteJpgDialog.visible && !aboutDialog.visible
    Timer {
        interval: 1000
        running: shell.mayOfferUpdate
        onTriggered: {
            shell.updateWaiting = false
            updateDialog.open()
        }
    }

    Connections {
        target: updateService
        function onOffered() { if (!updateDialog.visible) shell.updateWaiting = true }
        function onStateChanged() {
            if (updateService.state === "failed" && !updateDialog.visible) shell.say(updateService.error)
            else if (updateService.state === "replaced" && !updateDialog.visible) shell.say(qsTr("Meridian has already been updated. The new version opens the next time you start Meridian."))
            else if (updateService.state === "ready" && !updateDialog.visible) shell.updateWaiting = true
        }
    }

    SkyPlan { id: plan }
    ActivityLog { id: log }

    Timer {
        id: noticeTimer
        interval: 9000
        onTriggered: shell.notice = ""
    }

    Timer {
        interval: 120000
        repeat: true
        triggeredOnStart: true
        running: appSettings.seestarKeepUp && appSettings.astroFolder !== "" && seestarService.hasMyWorks && !shell.keepUpPaused && !photoIntake.looking
        onTriggered: {
            if (!shell.busy && !deleteJpgDialog.opened && !stackingService.stacking && !sirilService.running && (!updateService.busy || updateService.state === "waiting"))
                photoIntake.keepUp(seestarService.mountPath + "/MyWorks", appSettings.astroFolder, appSettings.sortWhileCopying, appSettings.jpegChoice)
        }
    }

    PhotoGalleryModel {
        id: gallery
        scanner: window.photoScanner
    }
    Binding { target: libraryPictures; property: "gallery"; value: gallery }

    Connections {
        target: weatherService
        function onLocationChanged() {
            if (appSettings.locationPinned
                    && (weatherService.latitude !== appSettings.pinnedLatitude
                        || weatherService.longitude !== appSettings.pinnedLongitude))
                weatherService.setLocation(appSettings.pinnedLatitude, appSettings.pinnedLongitude)
        }
    }

    Connections {
        target: scanner
        function onPhotosReady(count, complete) {
            filesPage.view.showFits()
            calendar.buildCalendar()
            if (complete) shell.askAboutCopies()
            if (complete) log.add((count === 1 ? qsTr("Read %1 photo.") : qsTr("Read %1 photos.")).arg(count))
            if (shell.currentTarget !== "" && gallery.rowOf(shell.currentTarget) < 0)
                shell.currentTarget = ""
        }
        function onPhotosForgotten() {
            calendar.buildCalendar()
            if (shell.currentTarget !== "" && gallery.rowOf(shell.currentTarget) < 0)
                shell.currentTarget = ""
        }
        function onPhotosDamaged(paths) {
            paths.forEach(function(path) { log.add(qsTr("This file could not be read from the disk: %1").arg(path)) })
            shell.say(paths.length === 1 ? qsTr("One photo could not be read from the disk. The disk may be wearing out, so copy your photos somewhere else soon.")
                                         : qsTr("%1 photos could not be read from the disk. The disk may be wearing out, so copy your photos somewhere else soon.").arg(paths.length))
        }
        function onScanError(error) {
            log.add(qsTr("Your photos could not be read: %1").arg(error))
            shell.say(qsTr("Your photos could not be read: %1").arg(error))
        }
    }

    Connections {
        target: sirilService
        function onOpened(ok) {
            var message = !ok ? sirilService.openError
                        : sirilService.openFolder !== "" ? qsTr("Siril is starting. Its copies of the photos are in %1").arg(sirilService.openFolder)
                        : qsTr("Siril is starting.")
            log.add(message)
            shell.say(message)
        }
    }

    Connections {
        target: pictureService
        function onFinished(ok, path, error) { log.add(ok ? qsTr("Saved to %1").arg(path) : error) }
    }

    Connections {
        target: exportService
        function onExportFinished(success, path) {
            var message = (success ? qsTr("Saved to %1") : qsTr("Could not write %1")).arg(path)
            log.add(message)
            shell.say(message)
        }
    }

    Connections {
        target: organizer
        function onFileProcessed(message) { log.add(message) }
        function onOperationError(error) {
            log.add(qsTr("Error: %1").arg(error))
            shell.say(error)
        }
        function onOperationCompleted(result) {
            if (result.message) log.add(result.message)
            if (result.operation === "scanJpg") {
                var rows = result.jpgFiles || []
                shell.jpgCount = rows.length
                log.add(rows.length === 0 ? qsTr("No JPEGs found.") : (rows.length === 1 ? qsTr("Found %1 JPEG.") : qsTr("Found %1 JPEGs.")).arg(rows.length))
                if (rows.length > 0) filesPage.view.setJpgRows(rows)
            } else if (result.operation === "removeJpg") {
                shell.jpgCount = result.left || 0
                if (shell.jpgCount === 0) filesPage.view.showFits()
                else Qt.callLater(shell.runTool, "jpg")
            }
        }
    }

    Connections {
        target: photoIntake
        function onCopiesSettled(worked, trash, folder, stopped) {
            if (stopped) shell.copiesPostponed = false
            var message = stopped ? qsTr("Stopped. The copies that are left are still in %1").arg(folder)
                        : !worked ? qsTr("The copies could not be moved. They are still in %1").arg(folder)
                        : trash ? qsTr("The copies are in the Trash.") : qsTr("The copies are in %1").arg(folder)
            log.add(message)
            shell.say(message)
        }
        function onJpegsTrashed(result) {
            var parts = []
            if (result.moved > 0) parts.push(readyPage.countOf(result.moved, qsTr("%1 JPEG in the Trash"), qsTr("%1 JPEGs in the Trash")))
            if (result.failed > 0) parts.push(readyPage.countOf(result.failed, qsTr("%1 file could not be moved."), qsTr("%1 files could not be moved.")))
            parts.forEach(function(part) { log.add(part) })
            if (parts.length > 0) shell.say(parts.reduce(readyPage.listed))
            shell.offerJpegs(result)
            if (result.failed > 0) appSettings.declineJpegs(result.photosFolder, result.failed)
            if (shell.jpgCount > 0) Qt.callLater(shell.runTool, "jpg")
        }
        function onFinished(result) {
            shell.offerJpegs(result)
            if (result.problem || result.cancelled) shell.keepUpPaused = true
            if (result.photosFolder) shell.sortedFolder = result.photosFolder
            if (result.duplicates > 0) {
                shell.copiesPostponed = false
                log.add((result.duplicates === 1 ? qsTr("Copy and sort: %1 exact copy set aside.") : qsTr("Copy and sort: %1 exact copies set aside.")).arg(result.duplicates))
            }
            if (result.problem) {
                log.add(qsTr("Copy and sort: %1").arg(result.problem))
                return
            }
            log.add(qsTr("Copy and sort: %1 copied, %2 sorted, %3 JPEGs moved, %4 JPEGs in the Trash.")
                    .arg(result.copied).arg(result.sorted + result.stacks).arg(result.jpegsMoved).arg(result.jpegsTrashed))
            if (!result.cancelled || result.copied + result.skipped > 0) shell.dropSeestarFolder()
            shell.ensureFolder(result.photosFolder)
            scanner.scanDirectories()
        }
    }

    Connections {
        target: seestarService
        function onConnectedChanged() {
            if (deleteJpgDialog.offered) deleteJpgDialog.close()
            if (seestarService.hasMyWorks) {
                shell.noticeSeestar()
                if (appSettings.seestarAutoImport && !window.seestarImportPrompted && !shell.busy) {
                    window.seestarImportPrompted = true
                    photoIntake.forget()
                    readyPage.from = "telescope"
                    shell.go("ready")
                    readyPage.refresh()
                }
            } else {
                shell.dropSeestarFolder()
                window.seestarImportPrompted = false
                shell.keepUpPaused = false
            }
        }
    }

    SideMenu {
        id: menu
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        width: shell.width < 960 ? 184 : Theme.railWidth
        shell: shell
    }

    SectionTips {
        id: tips
        anchors { left: menu.right; right: parent.right; top: parent.top }
        height: implicitHeight
        shell: shell
        host: stage
        page: shell.page === shell.poppedPage ? "" : shell.page === "viewer" && shell.glowGuide ? "glow" : shell.page
        onPageWanted: function(page) { shell.go(page) }
        onClosed: shell.glowGuide = false
        onTurnedOff: shell.guidesOff()
    }

    Item {
        id: stage
        anchors { left: menu.right; right: parent.right; top: tips.bottom; bottom: strip.top }

        EmptyState {
            anchors.fill: parent
            visible: shell.poppedPage !== "" && shell.poppedPage === shell.page
            glyph: "tools"
            title: qsTr("This page is open in its own window")
            AppButton { text: qsTr("Bring it back here"); tip: qsTr("Closes the other window and shows the page here again."); primary: true; onClicked: popWindow.close() }
        }

        PageSlot { owner: shell; page: "ready";   ReadyPage   { id: readyPage; anchors.fill: parent; shell: shell } }
        PageSlot { owner: shell; page: "folders"; FoldersPage { id: foldersPage; anchors.fill: parent; shell: shell } }

        PageSlot { owner: shell; page: "objects"; PhotosScreen { anchors.fill: parent; shell: shell } }
        PageSlot {
            owner: shell
            page: "nights"
            AppPage {
                anchors.fill: parent
                title: qsTr("Calendar")
                subtitle: qsTr("What you photographed each night. Click a name to see its files.")
                scrolls: true
                actions: AppButton {
                    objectName: "calendarShowAll"
                    visible: calendar.activeTargetFilter !== "" || calendar.activeCatalogFilter !== ""
                    text: qsTr("Show all objects")
                    tip: qsTr("The calendar shows only what you chose. This shows every object again.")
                    onClicked: {
                        calendar.activeTargetFilter = ""
                        calendar.activeCatalogFilter = ""
                        calendar.buildCalendar()
                    }
                }
                ImagingCalendar {
                    id: calendar
                    width: parent.width
                    onNightChosen: function(target, date) { shell.openFiles(target, date) }
                }
            }
        }
        PageSlot { owner: shell; page: "files"; FilesPage { id: filesPage; anchors.fill: parent; shell: shell } }
        PageSlot {
            owner: shell
            page: "totals"
            AppPage {
                id: totals
                anchors.fill: parent
                title: qsTr("Totals")
                subtitle: qsTr("Time spent on each object, and how much of each catalog you have")
                scrolls: true
                actions: AppButton { objectName: "saveReport"; text: qsTr("Save a report…"); tip: qsTr("Goes to Reports, where you can save these totals to print or open as a spreadsheet."); onClicked: shell.go("reports") }
                Flow {
                    width: parent.width
                    spacing: Theme.spaceM
                    readonly property bool narrow: width < 860
                    TargetSummaryView {
                        width: parent.narrow ? parent.width : 520
                        height: implicitHeight
                        onTargetSelected: function(name) {
                            shell.currentTarget = name
                            shell.openFiles(name, "")
                        }
                    }
                    CatalogBreakdown {
                        width: parent.narrow ? parent.width : parent.width - 520 - Theme.spaceM
                        selectedTarget: shell.currentTarget
                        onCatalogSelected: function(name) {
                            calendar.activeCatalogFilter = name
                            calendar.activeTargetFilter = ""
                            calendar.buildCalendar()
                            filesPage.view.filterByCatalog(name)
                            shell.go("files")
                        }
                    }
                }
            }
        }
        PageSlot {
            owner: shell
            page: "calibration"
            AppPage {
                anchors.fill: parent
                title: qsTr("Calibration frames")
                subtitle: qsTr("Darks, flats and bias frames, which remove dust shadows and sensor noise when stacking")
                scrolls: true
                CalibrationSummaryView { id: calibration; width: parent.width }
                AppText { width: parent.width; visible: calibration.height === 0; soft: true; text: qsTr("None found in your folders.") }
            }
        }
        PageSlot {
            owner: shell
            page: "paths"
            AppPage {
                anchors.fill: parent
                title: qsTr("Sky paths")
                subtitle: qsTr("How the objects you have photographed cross your sky")
                scrolls: true
                ObservedSkyDome { width: parent.width }
            }
        }

        PageSlot { owner: shell; page: "lightcurves"; LightCurvesPage { anchors.fill: parent; shell: shell } }
        PageSlot { owner: shell; page: "picture"; CreateScreen { anchors.fill: parent; shell: shell } }
        PageSlot { owner: shell; page: "blink"; BlinkPage { id: blinkPage; anchors.fill: parent; shell: shell } }

        PageSlot { owner: shell; page: "best"; TonightScreen    { anchors.fill: parent; shell: shell } }
        PageSlot { owner: shell; page: "moving"; TonightScreen  { anchors.fill: parent; shell: shell; moving: true } }
        PageSlot { owner: shell; page: "all";  AllObjectsScreen { anchors.fill: parent; shell: shell } }
        PageSlot {
            owner: shell
            page: "plan"
            AppPage {
                id: planPage
                anchors.fill: parent
                title: qsTr("Plan ahead")
                subtitle: qsTr("Weather, Moon and the objects you have planned for each night")
                scrolls: true
                actions: NightPicker { objectName: "planNight"; plan: plan }
                ToolRow {
                    width: parent.width
                    visible: !shell.hasLocation
                    glyph: "place"
                    title: qsTr("Where are you looking from?")
                    body: qsTr("Meridian needs a place before it can tell when it gets dark.")
                    AppButton { objectName: "planPlace"; text: qsTr("Set my location"); tip: qsTr("Let Meridian find your place, or type it in."); primary: true; onClicked: shell.askLocation() }
                }
                ToolRow {
                    width: parent.width
                    glyph: "tonight"
                    title: plan.selectedObj ? skyNames.titleFor(plan.selectedObj.name, plan.selectedObj.commonName) : qsTr("No object chosen")
                    body: plan.selectedNote !== "" ? plan.selectedNote
                        : plan.selectedObj ? qsTr("Give it a time in the list under the calendar.")
                                           : qsTr("Choose one from the list to add it to a night.")
                    AppButton { objectName: "planChoose"; text: qsTr("Choose an object"); tip: qsTr("Goes to All objects. Click one there, then come back here to add it to a night."); onClicked: shell.go("all") }
                    AppButton {
                        objectName: "planAdd"
                        visible: plan.selectedObj !== null
                        primary: !plan.selectedPlanned
                        text: (plan.selectedPlanned ? qsTr("Remove from %1", "%1 is a night, such as Tonight or Fri 5 Dec") : qsTr("Add to %1", "%1 is a night, such as Tonight or Fri 5 Dec")).arg(plan.nightLabel())
                        tip: plan.selectedPlanned ? qsTr("Takes the object off this night, together with the times you gave it.") : qsTr("Puts the object on this night. You can give it a time in the list under the calendar.")
                        onClicked: plan.togglePlanned()
                    }
                }
                PlanCalendar { width: parent.width; plan: plan }
            }
        }
        PageSlot { owner: shell; page: "view"; HorizonPage { id: horizonPage; anchors.fill: parent; shell: shell } }
        PageSlot {
            owner: shell
            page: "sky"
            AppPage {
                anchors.fill: parent
                title: qsTr("Sky map")
                subtitle: qsTr("Drag to look around, scroll to zoom, click an object to choose it")
                actions: NightPicker { objectName: "skyNight"; plan: plan }
                area: SkyMap {
                    id: skyMap
                    anchors.fill: parent
                    latitude: plan.latitude
                    longitude: plan.longitude
                    nightOffset: plan.nightOffset
                    nightLabel: plan.nightLabel()
                    sectorNames: plan.sectorNames
                    secondsOf: plan.secondsOf
                    timeText: function(ms) { return plan.fmtTime(ms) + plan.clockSuffix() }
                    typeText: function(type) { return skyNames.typeText(type) }
                    nameText: function(object) { return skyNames.titleFor(object.name, object.commonName) }
                    TonightPicksModel { id: skyNames }
                    chosen: plan.selectedObj
                    chosenNote: plan.selectedNote
                    onObjectSelected: function(entry) { plan.choose(entry) }
                }
            }
        }

        PageSlot { owner: shell; page: "reports";   ReportsPage   { id: reportsPage; anchors.fill: parent; shell: shell } }
        PageSlot { owner: shell; page: "filetools"; FileToolsPage { id: fileToolsPage; anchors.fill: parent; shell: shell } }
        PageSlot { owner: shell; page: "activity";  ActivityPage  { anchors.fill: parent; shell: shell } }

        PageSlot { owner: shell; page: "settings"; SettingsPage { id: settingsPage; anchors.fill: parent; onClosed: shell.back(); onUpdatesWanted: updateDialog.lookNow() } }
        PageSlot {
            owner: shell
            page: "help"
            AppPage {
                anchors.fill: parent
                title: qsTr("Help")
                subtitle: qsTr("How everything in Meridian works")
                actions: [
                    AppButton { text: qsTr("Show guides again"); tip: enabled ? qsTr("Every page offers its guide once more, and the ticks in Help are cleared. This works at once.") : qsTr("Every guide is already waiting to be shown."); quiet: true; enabled: appSettings.tipsSeen.length > 0; onClicked: shell.showTips() },
                    AppButton { text: qsTr("Welcome"); tip: qsTr("Opens the first page again, where you say what you have. Your photos and settings stay."); quiet: true; onClicked: window.openWelcome() },
                    AppButton { text: qsTr("Privacy"); tip: qsTr("Shows what Meridian looks up on the internet, and what it does with your photos."); quiet: true; onClicked: window.openPrivacy() },
                    AppButton { text: qsTr("About"); tip: qsTr("Shows the version you have, who made Meridian, and where its data comes from."); quiet: true; onClicked: aboutDialog.open() }
                ]
                area: HelpPage {
                    id: helpPage
                    anchors.fill: parent
                    shell: shell
                }
            }
        }

        Item {
            id: viewerStage
            readonly property var owner: shell
            readonly property string guidePage: shell.page
            anchors.fill: parent
            visible: shell.viewerPages[shell.page] !== undefined
            ScreenHeader {
                id: viewerHeader
                anchors { left: parent.left; right: parent.right; top: parent.top }
                title: shell.page === "check" ? qsTr("Check photos") : shell.page === "stack" ? qsTr("Stacking") : qsTr("Photo viewer")
                subtitle: shell.page === "check" ? qsTr("Find weak photos and leave them out of the picture")
                        : shell.page === "stack" ? qsTr("Combine many photos into one clear picture")
                        : qsTr("Look closely at one photo at a time")
                AppButton {
                    visible: shell.page !== "viewer" && viewerManager.hasFile
                    text: qsTr("Look at the photos")
                    tip: qsTr("Opens these photos one by one in the photo viewer.")
                    onClicked: shell.go("viewer")
                }
                AppButton {
                    visible: shell.page === "viewer" && viewerManager.hasFile
                    text: qsTr("Choose photos")
                    tip: qsTr("Goes to Objects, where you can pick another object to look at.")
                    onClicked: shell.go("objects")
                }
            }
            Item {
                id: viewerHost
                anchors { left: parent.left; right: parent.right; top: viewerHeader.bottom; bottom: parent.bottom }
                visible: viewerManager.hasFile
            }
            EmptyState {
                anchors.fill: viewerHost
                visible: !viewerManager.hasFile
                glyph: "photos"
                title: qsTr("Pick an object first")
                body: qsTr("Choose what you photographed, then its photos open here.")
                AppButton { text: qsTr("Choose photos"); tip: qsTr("Goes to Objects. Pick one there, then press Look at the photos."); primary: true; onClicked: shell.go("objects") }
            }
        }
    }

    readonly property var jobs: {
        var list = []
        var add = function(on, key, text, page, stop, tip) { if (on) list.push({ key: key, text: text, page: page, stop: stop, tip: tip || qsTr("Stops this. What is already done stays.") }) }
        var many = function(n) { return Number(n).toLocaleString(Qt.locale(), "f", 0) }
        add(photoIntake.working && shell.page !== "ready", "copy",
            qsTr("Copying and sorting… %1 of %2").arg(many(photoIntake.done)).arg(many(photoIntake.total)), "ready", function() { photoIntake.cancel() },
            qsTr("Stops copying and sorting. Everything done so far is safe, and you can carry on later."))
        add(photoIntake.looking && shell.page !== "ready", "look", qsTr("Counting your photos…"), "ready", function() { photoIntake.cancel() },
            qsTr("Stops counting. You can still start copying and sorting."))
        add(photoIntake.trashing, "trash", qsTr("Moving %1 JPEGs to the Trash…").arg(many(shell.leftJpegs ? shell.leftJpegs.jpegsLeft : 0)), "", function() { photoIntake.cancel() })
        add(photoIntake.settling, "settle", qsTr("Putting the exact copies away…"), "", function() { photoIntake.cancel() },
            qsTr("Stops here. Copies that are not put away yet stay where they are, and Meridian asks about them again."))
        add(scanner.running, "read", scanner.filesTotal > 0
            ? qsTr("Reading your photos… %1 of %2").arg(many(scanner.filesProcessed)).arg(many(scanner.filesTotal))
            : qsTr("Looking for photos…"), "", function() { scanner.cancel() },
            qsTr("Stops reading. Photos read so far are kept, and the rest is read next time."))
        add(organizer.running, "files", organizer.statusText, "", function() { organizer.cancel() },
            qsTr("Stops this job. Files already moved stay in their new place."))
        add(stackingService.stacking && shell.page !== "stack" && shell.page !== "picture", "stack",
            qsTr("Combining: %1 %2 of %3", "%1 is the step, such as Aligning").arg(stackingService.phase)
                .arg(stackingService.progressDone).arg(stackingService.progressTotal), "stack", function() { stackingService.cancel() },
            qsTr("Stops combining. No picture is made, and your photos stay as they are."))
        add(sirilService.running && shell.page !== "stack", "siril", qsTr("Siril is working…"), "stack", function() { sirilService.cancel() },
            qsTr("Stops Siril. No picture is made, and your photos stay as they are."))
        add(sirilService.opening, "opening", qsTr("Getting the photos ready for Siril…"), "", function() { sirilService.stopOpening() },
            qsTr("Stops getting the photos ready, and removes the copies made so far."))
        add(cullingService.recommending && shell.page !== "check", "recommend",
            qsTr("Looking for a good photo to compare with… %1 of %2").arg(many(cullingService.recommendDone)).arg(many(cullingService.recommendTotal)),
            "check", function() { cullingService.cancel() },
            qsTr("Stops checking. No photo is left out."))
        add(cullingService.batchAnalyzing && shell.page !== "check", "check",
            qsTr("Checking your photos… %1 of %2").arg(many(cullingService.batchDone)).arg(many(cullingService.batchTotal)),
            "check", function() { cullingService.cancel() },
            qsTr("Stops checking. No photo is left out."))
        add(pictureService.saving, "save", qsTr("Saving the picture…"), "", function() { pictureService.cancel() },
            qsTr("Stops saving. No half-finished picture is left behind."))
        add(updateService.busy && !updateDialog.visible, "update", updateService.state === "waiting" ? qsTr("The update waits until everything is finished")
            : updateService.state === "testing" ? qsTr("Checking the new version…")
            : qsTr("Getting Meridian %1… %2%").arg(updateService.version).arg(Math.floor(100 * updateService.received / Math.max(1, updateService.bytes))),
            "", function() { updateService.stop() },
            qsTr("Stops the update. The version you have keeps working."))
        return list
    }
    readonly property bool working: busy || photoIntake.looking || photoIntake.settling || stackingService.stacking || sirilService.running
                                    || sirilService.opening || cullingService.recommending || cullingService.batchAnalyzing
                                    || cullingService.analyzing || pictureService.saving || updateService.busy
    readonly property bool jobRunning: busy || photoIntake.looking || photoIntake.checking || photoIntake.settling || stackingService.stacking || stackingService.searching
                                       || sirilService.running || sirilService.opening || cullingService.recommending
                                       || cullingService.batchAnalyzing || cullingService.analyzing || pictureService.saving
                                       || sirilService.cleaning || objectPictures.reading || libraryPictures.reading
    Binding { target: updateService; property: "hold"; value: shell.jobRunning }

    function stopEverything() {
        photoIntake.cancel()
        scanner.cancel()
        organizer.cancel()
        stackingService.cancel()
        sirilService.cancel()
        sirilService.stopOpening()
        cullingService.cancel()
        pictureService.cancel()
        objectPictures.stop()
        libraryPictures.stop()
        updateService.stop()
    }

    Rectangle {
        id: strip
        anchors { left: menu.right; right: parent.right; bottom: parent.bottom }
        height: visible ? rows.height : 0
        visible: shell.jobs.length > 0 || shell.notice !== "" || shell.offersJpegs
        color: Theme.surfaceHigh

        Column {
            id: rows
            width: parent.width

            Repeater {
                model: shell.jobs.length

                RowLayout {
                    required property int index
                    readonly property var job: index < shell.jobs.length ? shell.jobs[index] : null
                    x: Theme.spaceL
                    width: rows.width - Theme.spaceL - Theme.spaceM
                    height: 52
                    spacing: Theme.spaceS

                    AppText {
                        Layout.fillWidth: true
                        wrapMode: Text.NoWrap
                        elide: Text.ElideMiddle
                        text: job ? job.text : ""
                    }
                    AppButton {
                        visible: job !== null && job.page !== ""
                        text: qsTr("Show")
                        tip: qsTr("Goes to the page where this is being done.")
                        onClicked: shell.go(job.page)
                    }
                    AppButton {
                        objectName: job ? "stop-" + job.key : ""
                        text: qsTr("Stop")
                        tip: job ? job.tip : ""
                        quiet: true
                        onClicked: job.stop()
                    }
                }
            }

            RowLayout {
                x: Theme.spaceL
                width: rows.width - Theme.spaceL - Theme.spaceM
                height: 52
                visible: shell.notice !== ""
                spacing: Theme.spaceS

                AppText {
                    Layout.fillWidth: true
                    wrapMode: Text.NoWrap
                    elide: Text.ElideMiddle
                    text: shell.notice
                }
                AppButton { text: qsTr("Close"); tip: qsTr("Hides this message. It is also in the Activity log."); quiet: true; onClicked: shell.notice = "" }
            }

            RowLayout {
                objectName: "jpegOffer"
                x: Theme.spaceL
                width: rows.width - Theme.spaceL - Theme.spaceM
                height: 52
                visible: shell.offersJpegs
                spacing: Theme.spaceS

                AppText {
                    objectName: "jpegOfferText"
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    text: shell.leftJpegs ? readyPage.countOf(shell.leftJpegs.jpegsLeft, qsTr("%1 JPEG you don't need takes up %2."), qsTr("%1 JPEGs you don't need take up %2."))
                                                .arg(readyPage.sizeOf(shell.leftJpegs.jpegsLeftBytes)) : ""
                }
                AppButton {
                    objectName: "trashLeftJpegs"
                    text: qsTr("Move to the Trash…")
                    tip: qsTr("Asks first. Only JPEGs that came with your telescope photos are moved.")
                    onClicked: shell.askLeftJpegs()
                }
                AppButton {
                    objectName: "keepLeftJpegs"
                    text: qsTr("Not now")
                    tip: qsTr("The JPEGs stay. Meridian asks again only when there are more.")
                    quiet: true
                    onClicked: shell.declineJpegs()
                }
            }
        }
    }

    Window {
        id: popWindow
        width: 1100
        height: 760
        minimumWidth: 640
        minimumHeight: 480
        color: Theme.background
        title: {
            var found = shell.pageInfo(shell.poppedPage)
            return "Meridian" + (found ? " - " + found.label : "")
        }
        onClosing: shell.poppedPage = ""
        SectionTips {
            id: popTips
            anchors { left: parent.left; right: parent.right; top: parent.top }
            height: implicitHeight
            shell: shell
            host: popHost
            page: shell.poppedPage
            onPageWanted: function(page) { shell.go(page) }
            onTurnedOff: shell.guidesOff()
        }
        Item { id: popHost; anchors { left: parent.left; right: parent.right; top: popTips.bottom; bottom: parent.bottom } }
    }

    FitsViewerManager {
        id: viewerManager
        host: viewerHost
        pickedTarget: shell.currentTarget
        transientParent: window
        onRemoveRowRequested: function(path) { filesPage.view.removeRow(path); scanner.forgetPhotos([path]) }
        onSectionRequested: function(section) { shell.go(section === 2 ? "check" : section === 3 ? "stack" : "viewer") }
        onCloseRequested: shell.back()
        onGlowGuideWanted: shell.startGuide("glow")
    }

    LocationDialog {
        id: locationDialog
        shell: shell
        searching: locationService.searching
    }

    AboutDialog { id: aboutDialog }
    UpdateDialog { id: updateDialog; othersWorking: shell.jobRunning }

    AppDialog {
        id: deleteJpgDialog
        objectName: "deleteJpgDialog"
        property bool offered: false
        property string source: ""
        readonly property int count: offered ? (shell.leftJpegs ? shell.leftJpegs.jpegsLeft : 0) : shell.jpgCount
        onClosed: offered = false
        title: qsTr("Move the JPEGs to the Trash?")
        contentItem: Column {
            spacing: Theme.spaceM
            AppText {
                width: parent.width
                text: (deleteJpgDialog.count === 1 ? qsTr("%1 JPEG in your folders will be moved. You can still get them back from the Trash.")
                                            : qsTr("%1 JPEGs in your folders will be moved. You can still get them back from the Trash.")).arg(deleteJpgDialog.count)
            }
            Row {
                anchors.right: parent.right
                spacing: Theme.spaceS
                AppButton { text: qsTr("Cancel"); tip: qsTr("Closes this question. The JPEGs stay where they are."); onClicked: deleteJpgDialog.close() }
                AppButton {
                    text: qsTr("Move to the Trash")
                    objectName: "trashJpegsYes"
                    tip: deleteJpgDialog.offered ? qsTr("Moves the JPEGs that came with your telescope photos. The photos and all other pictures stay.")
                                                 : qsTr("Moves every JPEG in your folders to the Trash. Your telescope photos stay.")
                    primary: true
                    onClicked: {
                        var offered = deleteJpgDialog.offered, source = deleteJpgDialog.source
                        deleteJpgDialog.close()
                        if (offered) {
                            appSettings.declineJpegs(shell.leftJpegs.photosFolder, 0)
                            photoIntake.trashJpegs(source)
                            return
                        }
                        log.add(qsTr("Moving %1 JPEGs to the Trash…").arg(shell.jpgCount))
                        organizer.removeJpg(scanner.directories)
                    }
                }
            }
        }
    }

    AppDialog {
        id: copiesDialog
        objectName: "copiesDialog"
        property var waiting: ({})
        width: Math.min(600, parent ? parent.width - 2 * Theme.spaceL : 600)
        title: qsTr("What about the exact copies?")
        onClosed: shell.copiesPostponed = true

        contentItem: Column {
            spacing: Theme.spaceM
            AppText {
                width: parent.width
                readonly property real bytes: copiesDialog.waiting.bytes || 0
                text: (copiesDialog.waiting.count === 1 ? qsTr("%1 file (%2) is an exact copy of one you have already sorted.")
                                                        : qsTr("%1 files (%2) are exact copies of ones you have already sorted."))
                      .arg((copiesDialog.waiting.count || 0).toLocaleString(Qt.locale(), "f", 0))
                      .arg(bytes >= 1e9 ? (bytes / 1e9).toFixed(1) + " GB" : Math.max(1, Math.round(bytes / 1e6)) + " MB")
            }
            AppText {
                width: parent.width
                soft: true
                font.pixelSize: Theme.textS
                text: qsTr("They are set aside in %1 and are not counted with your photos. You can still get them back from the Trash.").arg(copiesDialog.waiting.folder || "")
            }
            Flow {
                width: parent.width
                layoutDirection: Qt.RightToLeft
                spacing: Theme.spaceS
                AppButton { objectName: "copiesTrash"; text: qsTr("Move to the Trash"); primary: true; tip: qsTr("Moves the copies to the Trash. The photos they are copies of stay sorted."); onClicked: copiesDialog.settle(true) }
                AppButton { objectName: "copiesKeep"; text: qsTr("Keep in a folder"); tip: qsTr("Keeps the copies in a folder of their own next to your photos, and does not ask about them again."); onClicked: copiesDialog.settle(false) }
                AppButton { objectName: "copiesLater"; text: qsTr("Decide later"); tip: qsTr("The copies stay set aside. Meridian asks again the next time it opens."); quiet: true; onClicked: copiesDialog.close() }
            }
        }

        function settle(trash) {
            photoIntake.settleCopies(waiting.photosFolder, trash)
            close()
        }
    }

    AppDialog {
        id: resumeDialog
        objectName: "resumeDialog"
        title: qsTr("Carry on where you left off?")
        closePolicy: Popup.NoAutoClose

        contentItem: Column {
            spacing: Theme.spaceM

            AppText {
                width: parent.width
                readonly property string files: (sessionStore.fileCount === 1 ? qsTr("%1 file", "as in: remembers 5 files in 2 folders")
                                                                              : qsTr("%1 files", "as in: remembers 5 files in 2 folders")).arg(sessionStore.fileCount)
                readonly property string folders: (sessionStore.directoryCount === 1 ? qsTr("%1 folder", "as in: remembers 5 files in 2 folders")
                                                                                     : qsTr("%1 folders", "as in: remembers 5 files in 2 folders")).arg(sessionStore.directoryCount)
                text: sessionStore.lastScanText.length > 0
                      ? qsTr("Meridian remembers %1 in %2, last read %3.").arg(files).arg(folders).arg(sessionStore.lastScanText)
                      : qsTr("Meridian remembers %1 in %2.").arg(files).arg(folders)
            }
            AppText {
                width: parent.width
                soft: true
                font.pixelSize: Theme.textS
                text: qsTr("Resume loads them straight away. Start fresh clears the list and begins again. Your files are not touched either way.")
            }
            Row {
                anchors.right: parent.right
                spacing: Theme.spaceS
                AppButton {
                    text: qsTr("Start fresh")
                    tip: qsTr("Empties the list of folders and photos Meridian remembers. The files stay on your computer.")
                    onClicked: {
                        viewerManager.resetViewer()
                        sessionStore.startFresh()
                        shell.noticeSeestar()
                        resumeDialog.close()
                    }
                }
                AppButton {
                    text: qsTr("Resume")
                    tip: qsTr("Shows the photos from last time straight away.")
                    primary: true
                    focus: true
                    onClicked: {
                        shell.resume()
                        resumeDialog.close()
                    }
                }
            }
        }
    }
}
