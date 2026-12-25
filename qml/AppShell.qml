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

    readonly property var sections: [
        { key: "ready",   label: qsTr("Get Ready"), glyph: "ready" },
        { key: "photos",  label: qsTr("My Photos"), glyph: "photos" },
        { key: "create",  label: qsTr("Create"),    glyph: "create" },
        { key: "tonight", label: qsTr("Tonight"),   glyph: "tonight" },
        { key: "tools",   label: qsTr("Tools"),     glyph: "tools" }
    ]
    readonly property var pages: [
        { key: "ready",       section: "ready",   label: qsTr("Copy and sort") },
        { key: "folders",     section: "ready",   label: qsTr("Folders") },
        { key: "objects",     section: "photos",  label: qsTr("Objects") },
        { key: "nights",      section: "photos",  label: qsTr("Calendar") },
        { key: "viewer",      section: "photos",  label: qsTr("Photo viewer") },
        { key: "files",       section: "photos",  label: qsTr("All files"),          advanced: true },
        { key: "totals",      section: "photos",  label: qsTr("Totals"),             advanced: true },
        { key: "calibration", section: "photos",  label: qsTr("Calibration frames"), advanced: true },
        { key: "paths",       section: "photos",  label: qsTr("Sky paths"),          advanced: true },
        { key: "picture",     section: "create",  label: qsTr("Make a picture") },
        { key: "blink",       section: "create",  label: qsTr("Flip through") },
        { key: "check",       section: "create",  label: qsTr("Check photos"),       advanced: true },
        { key: "stack",       section: "create",  label: qsTr("Stacking"),           advanced: true },
        { key: "best",        section: "tonight", label: qsTr("Best picks") },
        { key: "moving",      section: "tonight", label: qsTr("Planets and comets") },
        { key: "all",         section: "tonight", label: qsTr("All objects") },
        { key: "plan",        section: "tonight", label: qsTr("Plan ahead") },
        { key: "view",        section: "tonight", label: qsTr("My view"),            advanced: true },
        { key: "sky",         section: "tonight", label: qsTr("Sky map"),            advanced: true },
        { key: "reports",     section: "tools",   label: qsTr("Reports") },
        { key: "filetools",   section: "tools",   label: qsTr("File tools"),         advanced: true },
        { key: "activity",    section: "tools",   label: qsTr("Activity log"),       advanced: true }
    ]
    readonly property var viewerPages: ({ viewer: 0, check: 2, stack: 3 })

    readonly property string section: {
        var found = pageInfo(page)
        return found ? found.section : ""
    }
    readonly property bool canGoBack:    trailAt > 0
    readonly property bool canGoForward: trailAt < trail.length - 1
    readonly property bool hasLocation:  weatherService.latitude !== 0 || weatherService.longitude !== 0
    readonly property bool busy:         scanner.running || organizer.running || photoIntake.working

    function pageInfo(key) {
        for (var i = 0; i < pages.length; i++) if (pages[i].key === key) return pages[i]
        return null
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
        if (copiesPostponed || copiesDialog.opened || photoIntake.working) return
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
        skyMap.selectedName = chosen ? chosen.name : ""
        if (chosen) {
            var lst = plannerService.lst(plannerService.toJD(plan.localMidnightUTC().getTime()), plan.longitude)
            skyMap.focusAzDeg = plannerService.azimuthDeg(chosen.raHours, chosen.decDeg, plan.latitude, lst)
        }
        shell.go("sky")
    }

    function addSeestarFolder() {
        if (!seestarService.hasMyWorks) return
        var path = seestarService.mountPath + "/MyWorks"
        if (scanner.directories.indexOf(path) === -1) {
            scanner.addDirectory(path)
            window.seestarAutoAddedPath = path
        }
    }
    function noticeSeestar() {
        if (appSettings.astroFolder === "" && scanner.directories.length === 0 && !sessionStore.hasSession) shell.addSeestarFolder()
    }
    function dropSeestarFolder() {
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
    function askDeleteJpgs() { deleteJpgDialog.open() }

    function showTips() {
        appSettings.tipsSeen = []
        shell.say(qsTr("A few short tips appear when you open each section."))
    }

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
        running: appSettings.seestarKeepUp && appSettings.astroFolder !== "" && seestarService.hasMyWorks && !shell.keepUpPaused
        onTriggered: {
            if (!shell.busy && !stackingService.stacking && !sirilService.running && (!updateService.busy || updateService.state === "waiting"))
                photoIntake.keepUp(seestarService.mountPath + "/MyWorks", appSettings.astroFolder, appSettings.sortWhileCopying)
        }
    }

    PhotoGalleryModel {
        id: gallery
        scanner: window.photoScanner
    }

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
        function onFinished(result) {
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
            if (!result.cancelled) shell.dropSeestarFolder()
            shell.ensureFolder(result.photosFolder)
            scanner.scanDirectories()
        }
    }

    Connections {
        target: seestarService
        function onConnectedChanged() {
            if (seestarService.hasMyWorks) {
                shell.noticeSeestar()
                if (appSettings.seestarAutoImport && !window.seestarImportPrompted && !shell.busy) {
                    window.seestarImportPrompted = true
                    photoIntake.forget()
                    readyPage.from = "telescope"
                    shell.go("ready")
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
        section: shell.section
        page: shell.page
        onPageWanted: function(page) { shell.go(page) }
    }

    Item {
        id: stage
        anchors { left: menu.right; right: parent.right; top: tips.bottom; bottom: strip.top }

        EmptyState {
            anchors.fill: parent
            visible: shell.poppedPage !== "" && shell.poppedPage === shell.page
            glyph: "tools"
            title: qsTr("This page is open in its own window")
            AppButton { text: qsTr("Bring it back here"); primary: true; onClicked: popWindow.close() }
        }

        PageSlot { owner: shell; page: "ready";   ReadyPage   { id: readyPage; anchors.fill: parent; shell: shell } }
        PageSlot { owner: shell; page: "folders"; FoldersPage { anchors.fill: parent; shell: shell } }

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
                    visible: calendar.activeTargetFilter !== "" || calendar.activeCatalogFilter !== ""
                    text: qsTr("Show all objects")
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
                actions: AppButton { text: qsTr("Save a report…"); onClicked: shell.go("reports") }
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

        PageSlot { owner: shell; page: "picture"; CreateScreen { anchors.fill: parent; shell: shell } }
        PageSlot { owner: shell; page: "blink"; BlinkPage { anchors.fill: parent; shell: shell } }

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
                actions: NightPicker { plan: plan }
                ToolRow {
                    width: parent.width
                    glyph: "tonight"
                    title: plan.selectedObj ? skyNames.titleFor(plan.selectedObj.name, plan.selectedObj.commonName) : qsTr("No object chosen")
                    body: plan.selectedObj ? qsTr("Give it a time in the list under the calendar.")
                                           : qsTr("Choose one from the list to add it to a night.")
                    AppButton { text: qsTr("Choose an object"); onClicked: shell.go("all") }
                    AppButton {
                        visible: plan.selectedObj !== null
                        primary: !plan.selectedPlanned
                        text: (plan.selectedPlanned ? qsTr("Remove from %1", "%1 is a night, such as Tonight or Fri 5 Dec") : qsTr("Add to %1", "%1 is a night, such as Tonight or Fri 5 Dec")).arg(plan.nightLabel())
                        onClicked: plan.togglePlanned()
                    }
                }
                PlanCalendar { width: parent.width; plan: plan }
            }
        }
        PageSlot { owner: shell; page: "view"; HorizonPage { anchors.fill: parent; shell: shell } }
        PageSlot {
            owner: shell
            page: "sky"
            AppPage {
                anchors.fill: parent
                title: qsTr("Sky map")
                subtitle: qsTr("Drag to look around, scroll to zoom, click an object to choose it")
                actions: NightPicker { plan: plan }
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
                    onObjectSelected: function(entry) { plan.selectedObj = entry }
                }
            }
        }

        PageSlot { owner: shell; page: "reports";   ReportsPage   { anchors.fill: parent; shell: shell } }
        PageSlot { owner: shell; page: "filetools"; FileToolsPage { anchors.fill: parent; shell: shell } }
        PageSlot { owner: shell; page: "activity";  ActivityPage  { anchors.fill: parent; shell: shell } }

        PageSlot { owner: shell; page: "settings"; SettingsPage { anchors.fill: parent; onClosed: shell.back(); onUpdatesWanted: updateDialog.lookNow() } }
        PageSlot {
            owner: shell
            page: "help"
            AppPage {
                anchors.fill: parent
                title: qsTr("Help")
                subtitle: qsTr("How everything in Meridian works")
                actions: [
                    AppButton { text: qsTr("Show tips again"); quiet: true; enabled: appSettings.tipsSeen.length > 0; onClicked: shell.showTips() },
                    AppButton { text: qsTr("Welcome"); quiet: true; onClicked: window.openWelcome() },
                    AppButton { text: qsTr("Privacy"); quiet: true; onClicked: window.openPrivacy() },
                    AppButton { text: qsTr("About"); quiet: true; onClicked: aboutDialog.open() }
                ]
                area: HelpPage { anchors.fill: parent }
            }
        }

        Item {
            id: viewerStage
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
                    onClicked: shell.go("viewer")
                }
                AppButton {
                    visible: shell.page === "viewer" && viewerManager.hasFile
                    text: qsTr("Choose photos")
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
                AppButton { text: qsTr("Choose photos"); primary: true; onClicked: shell.go("objects") }
            }
        }
    }

    readonly property var jobs: {
        var list = []
        var add = function(on, key, text, page, stop) { if (on) list.push({ key: key, text: text, page: page, stop: stop }) }
        var many = function(n) { return Number(n).toLocaleString(Qt.locale(), "f", 0) }
        add(photoIntake.working && shell.page !== "ready", "copy",
            qsTr("Copying and sorting… %1 of %2").arg(many(photoIntake.done)).arg(many(photoIntake.total)), "ready", function() { photoIntake.cancel() })
        add(photoIntake.looking && shell.page !== "ready", "look", qsTr("Counting your photos…"), "ready", function() { photoIntake.cancel() })
        add(photoIntake.settling, "settle", qsTr("Putting the exact copies away…"), "", function() { photoIntake.cancel() })
        add(scanner.running, "read", scanner.filesTotal > 0
            ? qsTr("Reading your photos… %1 of %2").arg(many(scanner.filesProcessed)).arg(many(scanner.filesTotal))
            : qsTr("Looking for photos…"), "", function() { scanner.cancel() })
        add(organizer.running, "files", organizer.statusText, "", function() { organizer.cancel() })
        add(stackingService.stacking && shell.page !== "stack" && shell.page !== "picture", "stack",
            qsTr("Combining: %1 %2 of %3", "%1 is the step, such as Aligning").arg(stackingService.phase)
                .arg(stackingService.progressDone).arg(stackingService.progressTotal), "stack", function() { stackingService.cancel() })
        add(sirilService.running && shell.page !== "stack", "siril", qsTr("Siril is working…"), "stack", function() { sirilService.cancel() })
        add(sirilService.opening, "opening", qsTr("Getting the photos ready for Siril…"), "", function() { sirilService.stopOpening() })
        add(cullingService.recommending && shell.page !== "check", "recommend",
            qsTr("Looking for a good photo to compare with… %1 of %2").arg(many(cullingService.recommendDone)).arg(many(cullingService.recommendTotal)),
            "check", function() { cullingService.cancel() })
        add(cullingService.batchAnalyzing && shell.page !== "check", "check",
            qsTr("Checking your photos… %1 of %2").arg(many(cullingService.batchDone)).arg(many(cullingService.batchTotal)),
            "check", function() { cullingService.cancel() })
        add(pictureService.saving, "save", qsTr("Saving the picture…"), "", function() { pictureService.cancel() })
        add(updateService.busy && !updateDialog.visible, "update", updateService.state === "waiting" ? qsTr("The update waits until everything is finished")
            : updateService.state === "testing" ? qsTr("Checking the new version…")
            : qsTr("Getting Meridian %1… %2%").arg(updateService.version).arg(Math.floor(100 * updateService.received / Math.max(1, updateService.bytes))),
            "", function() { updateService.stop() })
        return list
    }
    readonly property bool working: busy || photoIntake.looking || photoIntake.settling || stackingService.stacking || sirilService.running
                                    || sirilService.opening || cullingService.recommending || cullingService.batchAnalyzing
                                    || cullingService.analyzing || pictureService.saving || updateService.busy
    readonly property bool jobRunning: busy || photoIntake.looking || photoIntake.checking || photoIntake.settling || stackingService.stacking || stackingService.searching
                                       || sirilService.running || sirilService.opening || cullingService.recommending
                                       || cullingService.batchAnalyzing || cullingService.analyzing || pictureService.saving
                                       || sirilService.cleaning || objectPictures.reading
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
        updateService.stop()
    }

    Rectangle {
        id: strip
        anchors { left: menu.right; right: parent.right; bottom: parent.bottom }
        height: visible ? rows.height : 0
        visible: shell.jobs.length > 0 || shell.notice !== ""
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
                        onClicked: shell.go(job.page)
                    }
                    AppButton {
                        objectName: job ? "stop-" + job.key : ""
                        text: qsTr("Stop")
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
                AppButton { text: qsTr("Close"); quiet: true; onClicked: shell.notice = "" }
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
        Item { id: popHost; anchors.fill: parent }
    }

    FitsViewerManager {
        id: viewerManager
        host: viewerHost
        pickedTarget: shell.currentTarget
        transientParent: window
        onRemoveRowRequested: function(path) { filesPage.view.removeRow(path); scanner.forgetPhotos([path]) }
        onSectionRequested: function(section) { shell.go(section === 2 ? "check" : section === 3 ? "stack" : "viewer") }
        onCloseRequested: shell.back()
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
        title: qsTr("Move the JPEGs to the Trash?")
        contentItem: Column {
            spacing: Theme.spaceM
            AppText {
                width: parent.width
                text: (shell.jpgCount === 1 ? qsTr("%1 JPEG in your folders will be moved. You can still get them back from the Trash.")
                                            : qsTr("%1 JPEGs in your folders will be moved. You can still get them back from the Trash.")).arg(shell.jpgCount)
            }
            Row {
                anchors.right: parent.right
                spacing: Theme.spaceS
                AppButton { text: qsTr("Cancel"); onClicked: deleteJpgDialog.close() }
                AppButton {
                    text: qsTr("Move to the Trash")
                    primary: true
                    onClicked: {
                        deleteJpgDialog.close()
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
                AppButton { objectName: "copiesTrash"; text: qsTr("Move to the Trash"); primary: true; onClicked: copiesDialog.settle(true) }
                AppButton { objectName: "copiesKeep"; text: qsTr("Keep in a folder"); onClicked: copiesDialog.settle(false) }
                AppButton { objectName: "copiesLater"; text: qsTr("Decide later"); quiet: true; onClicked: copiesDialog.close() }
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
                    onClicked: {
                        viewerManager.resetViewer()
                        sessionStore.startFresh()
                        shell.noticeSeestar()
                        resumeDialog.close()
                    }
                }
                AppButton {
                    text: qsTr("Resume")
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
