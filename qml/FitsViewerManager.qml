import QtQuick
import QtQuick.Controls
import QtQuick.Window
import Meridian

Item {
    id: manager
    width: 0; height: 0; visible: false

    readonly property int revision: metadataModel.revision
    property var marksRead: ({})

    required property Item host
    property var transientParent: null

    signal sectionRequested(int section)
    signal closeRequested()
    signal glowGuideWanted()

    signal removeRowRequested(string path)

    // Rejected frames are an application-wide fact, so the set lives here and
    // every open viewer binds to it. Navigation and the thumbnail strip are
    // per-window state and live on each viewer instance instead.
    property var rejectedSet: ({})

    // The single reused window (created on demand). When "Reuse a single Image
    // Viewer window" is off, each open spawns its own instance, destroyed on close.
    property var reusedViewer: null
    property var finalizing: null
    property string shownTarget: ""
    property string pickedTarget: ""
    readonly property bool hasFile: reusedViewer !== null && reusedViewer.filePath !== ""

    function dirOf(path) {
        return path.substring(0, path.lastIndexOf("/") + 1)
    }

    function makeViewer() {
        var frame = windowComponent.createObject(manager)
        var viewer = viewerComponent.createObject(frame.contentItem, { standalone: true })
        viewer.sectionRequested.connect(function(section) { viewer.activeSection = section; frame.show(); frame.raise(); frame.requestActivate() })
        viewer.closeRequested.connect(function() { frame.close() })
        return viewer
    }

    function primaryViewer() {
        if (!manager.reusedViewer) {
            manager.reusedViewer = viewerComponent.createObject(manager.host)
            manager.reusedViewer.sectionRequested.connect(manager.sectionRequested)
            manager.reusedViewer.closeRequested.connect(manager.closeRequested)
            manager.reusedViewer.glowGuideWanted.connect(manager.glowGuideWanted)
        }
        return manager.reusedViewer
    }

    function acquireViewer() {
        return appSettings.reuseViewerWindow ? primaryViewer() : makeViewer()
    }

    function loadInto(v, path, paths, everyPhoto) {
        v.everyPhoto = everyPhoto === true
        v.ofTarget = ""
        v.navList = paths
        manager.openAt(v, path)
    }

    function openFile(path) {
        manager.keepTarget()
        manager.loadInto(acquireViewer(), path, metadataModel.allPaths(), true)
    }

    function keepTarget() { manager.shownTarget = manager.pickedTarget }

    function openInList(path, paths) {
        manager.keepTarget()
        manager.loadInto(acquireViewer(), path, paths)
    }

    function toggleReject(path) {
        var now = Object.assign({}, manager.rejectedSet)
        var reject = !now[path]
        if (reject) now[path] = true
        else delete now[path]
        manager.rejectedSet = now
        organizer.writeSidecar(path, reject)
    }

    function usablePaths(target) {
        return metadataModel.pathsForTarget(target).filter(function(p) { return !manager.rejectedSet[p] })
    }

    function usableCount(target) {
        return manager.usablePaths(target).length
    }

    function loadTarget(target, separate) {
        var paths  = metadataModel.pathsForTarget(target)
        var usable = manager.usablePaths(target)
        if (paths.length === 0) return null
        var viewer = separate ? manager.acquireViewer() : manager.primaryViewer()
        viewer.everyPhoto = false
        viewer.ofTarget = target
        viewer.navList = paths
        manager.loadAt(viewer, usable.length > 0 ? usable[0] : paths[0])
        if (!viewer.standalone) manager.shownTarget = target
        return viewer
    }

    function openTarget(target, section) {
        var viewer = manager.loadTarget(target, section === 0)
        if (viewer) viewer.showSection(section)
    }

    function openAt(v, path) {
        manager.loadAt(v, path)
        v.sectionRequested(0)
    }

    function loadAt(v, path) {
        // Moving into a different folder starts a fresh thumbnail strip.
        if (v.viewedPaths.length > 0 && dirOf(v.viewedPaths[0]) !== dirOf(path))
            v.viewedPaths = []

        v.fileIndex = v.navList.indexOf(path)
        v.fileCount = v.navList.length
        v.loadFile(path)

        var vp = v.viewedPaths.slice()
        if (vp.indexOf(path) === -1) {
            vp.push(path)
            v.viewedPaths = vp
        }
    }

    function leaveOut(paths) {
        if (manager.reusedViewer) manager.reusedViewer.leaveOut(paths)
    }

    function resetViewer() {
        if (!manager.reusedViewer) return
        manager.shownTarget = ""
        manager.reusedViewer.navList     = []
        manager.reusedViewer.ofTarget    = ""
        manager.reusedViewer.everyPhoto  = false
        manager.reusedViewer.viewedPaths = []
        manager.reusedViewer.fileIndex   = -1
        manager.reusedViewer.fileCount   = 0
        manager.reusedViewer.filePath    = ""
    }

    onRevisionChanged: {
        var marks = {}
        metadataModel.rejectedPaths().forEach(function(path) { marks[path] = true })
        var now = Object.assign({}, marks)
        for (var added in rejectedSet) if (!marksRead[added]) now[added] = true
        for (var gone in marksRead) if (!rejectedSet[gone]) delete now[gone]
        manager.marksRead = marks
        manager.rejectedSet = now
    }

    Connections {
        target: organizer
        function onRejectedMoved(moved, left, cancelled) {
            if (moved.length === 0) return
            var now = Object.assign({}, manager.rejectedSet)
            moved.forEach(function(path) { delete now[path] })
            manager.rejectedSet = now
            metadataModel.removeByPaths(moved)
            scanner.forgetPhotos(moved)
        }
    }

    Connections {
        target: scanner
        function onRunningChanged() { if (scanner.running) manager.marksRead = Object.assign({}, manager.rejectedSet) }
    }

    Component {
        id: windowComponent

        Window {
            id: frame
            property bool placed: false
            title: qsTr("Photo")
            width: 1180; height: 740
            minimumWidth: 860; minimumHeight: 520
            color: Theme.background
            transientParent: manager.transientParent

            function keepPlace() {
                if (!placed || !appSettings.rememberViewerGeometry || visibility === Window.Maximized) return
                appSettings.viewerX = x
                appSettings.viewerY = y
                appSettings.viewerWidth = width
                appSettings.viewerHeight = height
            }
            onXChanged: keepPlace()
            onYChanged: keepPlace()
            onWidthChanged: keepPlace()
            onHeightChanged: keepPlace()
            onClosing: frame.destroy(200)
            Component.onCompleted: {
                if (appSettings.rememberViewerGeometry && appSettings.viewerWidth > 0 && appSettings.viewerHeight > 0) {
                    width  = appSettings.viewerWidth
                    height = appSettings.viewerHeight
                    if (appSettings.viewerX >= 0 && appSettings.viewerY >= 0) {
                        x = appSettings.viewerX
                        y = appSettings.viewerY
                    }
                }
                placed = true
            }
        }
    }

    Component {
        id: viewerComponent

        FitsImageViewer {
            id: fitsViewer

            property var navList: []
            property bool everyPhoto: false
            property string ofTarget: ""

            Connections {
                target: metadataModel
                function onPhotosChanged() { fitsViewer.followLibrary() }
            }
            Connections {
                target: scanner
                function onRunningChanged() { fitsViewer.followLibrary() }
            }

            function followLibrary() {
                if (filePath === "" || !(everyPhoto || ofTarget !== "")) return
                var fresh = everyPhoto ? metadataModel.allPaths() : metadataModel.pathsForTarget(ofTarget)
                var at = fresh.indexOf(filePath)
                if (at < 0) {
                    var before = navList.indexOf(filePath)
                    if (before < 0 || scanner.running || busyOp()) return
                    navList = fresh
                    fileCount = fresh.length
                    if (fresh.length > 0) manager.loadAt(fitsViewer, fresh[Math.min(before, fresh.length - 1)])
                    else { fileIndex = -1; loadFile("") }
                    return
                }
                navList = fresh
                fileCount = fresh.length
                fileIndex = at
            }

            anchors.fill: parent
            rejectedSet:     manager.rejectedSet
            rejectedCount:   Object.keys(manager.rejectedSet).length
            isRejected:      !!manager.rejectedSet[filePath]

            onFileDeleted: function(path) {
                organizer.writeSidecar(path, false)
                delete manager.rejectedSet[path]
                manager.rejectedSet = Object.assign({}, manager.rejectedSet)
                manager.removeRowRequested(path)
                fitsViewer.leaveOut([path])
                manager.leaveOut([path])
            }

            function leaveOut(paths) {
                var out = {}
                paths.forEach(function(p) { out[p] = true })
                var gone = function(p) { return out[p] === true }
                navList     = navList.filter(function(p) { return !gone(p) })
                viewedPaths = viewedPaths.filter(function(p) { return !gone(p) })
                fileCount   = navList.length
                if (!gone(filePath)) fileIndex = navList.indexOf(filePath)
                else if (fileCount > 0) manager.loadAt(fitsViewer, navList[Math.max(0, Math.min(fileIndex, fileCount - 1))])
                else { fileIndex = -1; loadFile("") }
            }

            onRequestToggleReject: {
                manager.toggleReject(fitsViewer.filePath)
            }

            onFinalizeAccepted: {
                if (!organizer.running) manager.finalizing = fitsViewer
                organizer.moveRejected(Object.keys(manager.rejectedSet))
            }

            Connections {
                target: organizer
                function onRejectedMoved(moved, left, cancelled) {
                    if (moved.length > 0) fitsViewer.leaveOut(moved)
                    if (manager.finalizing !== fitsViewer) return
                    manager.finalizing = null
                    if (!fitsViewer.visible || moved.length === 0) return
                    if (fitsViewer.filePath !== "") fitsViewer.sectionRequested(0)
                    else fitsViewer.closeRequested()
                }
            }

            onRequestOpenPath: function(path) {
                manager.loadInto(fitsViewer, path, metadataModel.allPaths())
            }

            onRequestOpenInList: function(path, paths) {
                manager.loadInto(fitsViewer, path, paths)
            }

            onRejectionsApplied: function(paths) {
                for (var i = 0; i < paths.length; i++)
                    manager.rejectedSet[paths[i]] = true
                manager.rejectedSet = Object.assign({}, manager.rejectedSet)
                fitsViewer.viewedPaths = fitsViewer.filePath !== "" ? [fitsViewer.filePath] : []
            }

            onUnrejectionsApplied: function(paths) {
                for (var i = 0; i < paths.length; i++)
                    delete manager.rejectedSet[paths[i]]
                manager.rejectedSet = Object.assign({}, manager.rejectedSet)
            }

            onRequestPrevious: {
                var idx = fitsViewer.fileIndex - 1
                if (idx >= 0 && idx < fitsViewer.navList.length)
                    manager.openAt(fitsViewer, fitsViewer.navList[idx])
            }

            onRequestNext: {
                var idx = fitsViewer.fileIndex + 1
                if (idx >= 0 && idx < fitsViewer.navList.length)
                    manager.openAt(fitsViewer, fitsViewer.navList[idx])
            }
        }
    }
}
