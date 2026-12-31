import QtQuick

QtObject {
    id: guide

    property var shell

    readonly property var pages: []
    readonly property var topics: ["glow"]
    readonly property string home: "viewer"
    readonly property var viewer: shell && shell.viewerManager.hasFile ? shell.viewerManager.reusedViewer : null
    readonly property var panel: viewer ? viewer.glowPanel : null

    function goal(page) { return qsTr("At the end, the glow of lamps and the Moon is gone, and your object is as bright as before.") }

    function steps(page) {
        if (!viewer || viewer.glowService === null) {
            return [
                { key: "pick", title: qsTr("Open a photo first"), next: "objects", lead: true,
                  body: qsTr("Light pollution is removed in the Photo viewer. Choose an object in Objects and press Look at the photos. A combined picture shows the most.") }
            ]
        }
        if (!panel || !panel.available) {
            return [
                { key: "cannot", title: qsTr("Not with this photo"), next: "objects", lead: true,
                  body: panel ? panel.why : viewer.glowService.whyNot }
            ]
        }
        return appSettings.advanced ? byHand() : simple()
    }

    function simple() {
        return [
            { key: "choose", title: qsTr("Take the glow away"), point: "glowMode", done: panel.on,
              body: qsTr("On the left, under Remove light pollution, choose Automatic. Meridian looks at the picture and chooses Gentle or Strong.") },
            { key: "reason", title: qsTr("What Meridian chose"), point: "glowReason", when: panel.on && panel.glow.mode === "auto",
              body: qsTr("This line says what Meridian chose, and why. You can always choose Gentle or Strong yourself.") },
            { key: "compare", title: qsTr("Compare"), point: "glowBefore", when: panel.on,
              body: qsTr("Hold Before / after to see the glow again. Is there glow left in a corner? Try Strong. Is part of your nebula gone? Choose Gentle.") },
            { key: "end", title: qsTr("Keep the result"), point: "glowSave", when: panel.on,
              body: qsTr("Save as a picture makes a file to share. Save for Siril makes a new FITS file to go on with in Siril. With Advanced on, you can also set everything by hand.") }
        ]
    }

    function byHand() {
        if (!panel.open) {
            return [
                { key: "open", title: qsTr("Open the tools"), point: "glowTools", waits: true,
                  body: qsTr("On the left, press Light pollution tools. The tools appear below it.") }
            ]
        }
        if (!panel.on) {
            return [
                { key: "on", title: qsTr("Take the glow away first"), point: "glowMode", waits: true,
                  body: qsTr("The tools change how the glow is removed. On the left, under Remove light pollution, choose Automatic.") }
            ]
        }
        var areas = panel.glow.areas || []
        var own = areas.some(function(area) { return area.own === true }), known = areas.some(function(area) { return area.own !== true })
        var protect = qsTr("Protect your object"), shape = qsTr("Set the shape")
        return [
            { key: "see", part: protect, title: qsTr("See what is removed"), point: "glowView",
              body: qsTr("Under Show, choose Glow only. You should see smooth light and no shapes. If your galaxy or nebula shows, the next steps protect it.") },
            { key: "protect", part: protect, title: qsTr("Draw around your object"), point: "glowProtect", done: own,
              body: known ? qsTr("Meridian already leaves out the objects it knows here. To add one, press Circle or Freehand and draw around it on the picture. Leave some room for its faint edges.")
                          : qsTr("Press Circle or Freehand and draw around your object on the picture. Leave some room, because its faint edges reach further than you see.") },
            { key: "points", part: protect, title: qsTr("Look at the measuring points"), point: "glowPoints",
              body: panel.showPoints ? qsTr("The points on the picture show where the sky is measured. They should lie on empty sky. Click one that sits on nebula to remove it.")
                                     : qsTr("Turn on Show measuring points. They should lie on empty sky. Click one that sits on nebula to remove it.") },
            { key: "add", part: protect, title: qsTr("Add a point"), point: "viewerPicture",
              body: panel.showPoints ? qsTr("Is there glow in a corner without points? Click there to add one. Undo, on the left, takes it back.")
                                     : qsTr("Turn on Show measuring points first. If there is glow in a corner without points, click there to add one.") },
            { key: "shape", part: shape, title: qsTr("Choose the shape"), point: "glowShape",
              body: qsTr("Under Shape of the glow, try Simple curve first. Choose Flexible only if colour stays in the corners.") },
            { key: "smooth", part: shape, title: qsTr("Set the smoothness"), point: "glow-smoothness", when: panel.kept.shape === "flexible",
              body: qsTr("Start with Smoothness high. Lower it slowly until the glow is gone, and stop when shapes appear in Glow only.") },
            { key: "compare", part: shape, title: qsTr("Compare"), point: "glowView",
              body: qsTr("Under Show, choose Side by side. The sky should be even, and your object just as bright as before.") },
            { key: "end", part: shape, title: qsTr("Kept for this picture"), point: "glowReset",
              body: qsTr("Meridian remembers this for the picture. Back to automatic clears it. Save it as a picture or for Siril when you like it.") }
        ]
    }
}
