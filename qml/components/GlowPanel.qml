import QtQuick
import QtQuick.Controls
import Meridian

Column {
    id: panel

    required property var glow
    property bool here: true
    property bool advanced: false
    property string photo: ""
    property bool trimmed: false
    property bool guided: false

    property string view: "picture"
    property bool showPoints: false
    property string protecting: ""
    property bool alsoGlow: false
    property bool open: false

    readonly property bool available: here && glow.available
    readonly property string why: photo === "" ? qsTr("Open a photo first.") : !here ? qsTr("Click in this window first.") : glow.whyNot
    readonly property bool on: available && glow.mode !== "off"
    readonly property string whyOff: !available ? why : qsTr("Choose Automatic, Gentle or Strong first.")
    readonly property bool editing: on && advanced && open && showPoints
    readonly property var kept: glow.settings || ({})
    readonly property bool holding: on && view !== "both" && before.held
    readonly property bool wantsBefore: on && view !== "both" && (before.held || before.hovered || before.activeFocus)

    signal modeChosen(string mode)
    signal guideWanted()

    spacing: 4

    onEditingChanged: if (!editing) protecting = ""
    onOnChanged: if (!on) view = "picture"
    onAdvancedChanged: if (!advanced) { view = "picture"; showPoints = false }
    onPhotoChanged: { view = "picture"; showPoints = false; protecting = ""; sure.close() }

    function saveFits() {
        var folder = glow.needsFolder ? glow.chooseFolder() : ""
        if (glow.needsFolder && folder === "") return
        glow.save(advanced && alsoGlow, folder)
    }
    function focusPoints() { pointsBox.forceActiveFocus(Qt.TabFocusReason) }

    component Label: Text {
        width: parent ? parent.width : 0
        color: Theme.textSoft
        font.pixelSize: 12
        wrapMode: Text.WordWrap
        textFormat: Text.PlainText
    }
    component Line: Button {
        property string tip: ""
        Accessible.description: tip
        implicitHeight: 28
        contentItem: Text {
            textFormat: Text.PlainText
            text: parent.text
            font: parent.font
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 11
            color: !parent.enabled ? Theme.lineStrong : parent.checked ? Theme.accent : Theme.text
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
    }
    component Tick: CheckBox {
        id: tick
        property string tip: ""
        Accessible.description: tip
        width: parent ? parent.width : 0
        contentItem: Text {
            textFormat: Text.PlainText
            leftPadding: tick.indicator.width + tick.spacing
            text: tick.text
            font: tick.font
            color: tick.enabled ? Theme.text : Theme.lineStrong
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.WordWrap
        }
    }

    Label { text: qsTr("Remove light pollution"); color: Theme.text; font.pixelSize: 13; property string tip: qsTr("Takes away the glow of lamps and the Moon. The file is not changed."); Accessible.description: tip }
    GlowChoice {
        name: "glowMode"
        width: parent.width
        usable: panel.available
        whyNot: panel.why
        value: panel.here ? panel.glow.mode : "off"
        choices: [
            { value: "auto",   label: qsTr("Automatic"), tip: qsTr("Meridian looks at the picture and chooses Gentle or Strong. The line below says which.") },
            { value: "off",    label: qsTr("Off", "light pollution stays in the picture"), tip: qsTr("Leaves the glow in the picture.") },
            { value: "gentle", label: qsTr("Gentle"),    tip: qsTr("Removes a wide, even glow. Best when a nebula fills most of the picture.") },
            { value: "strong", label: qsTr("Strong"),    tip: qsTr("Also removes coloured corners and patches. It can take faint nebula away, so compare before and after.") }
        ]
        onChosen: function(value) { panel.modeChosen(value) }
    }
    Label {
        textFormat: Text.PlainText
        objectName: "glowReason"
        visible: text !== ""
        text: !panel.available ? panel.why
            : panel.glow.mode !== "auto" ? ""
            : panel.glow.reason !== "" ? panel.glow.reason : panel.glow.busy ? qsTr("Looking at the picture…") : ""
    }
    Label {
        textFormat: Text.PlainText
        objectName: "glowWarning"
        visible: panel.on && text !== ""
        text: panel.here ? panel.glow.warning : ""
        color: Theme.caution
    }
    Line {
        id: before
        property bool byKey: false
        readonly property bool held: enabled && (pressed || byKey)
        objectName: "glowBefore"
        width: parent.width
        enabled: panel.on && panel.view !== "both"
        text: qsTr("Before / after")
        tip: !panel.on ? panel.whyOff : panel.view === "both" ? qsTr("Side by side already shows both.") : qsTr("Hold to see the picture with the glow still in it. On the keyboard, hold the space bar.")
        Keys.onPressed: function(event) {
            if (event.key !== Qt.Key_Space && event.key !== Qt.Key_Return && event.key !== Qt.Key_Enter) return
            byKey = true
            event.accepted = true
        }
        Keys.onReleased: function(event) {
            if (event.key !== Qt.Key_Space && event.key !== Qt.Key_Return && event.key !== Qt.Key_Enter) return
            if (!event.isAutoRepeat) byKey = false
            event.accepted = true
        }
        onActiveFocusChanged: if (!activeFocus) byKey = false
    }
    Label {
        objectName: "glowNeedsFolder"
        visible: panel.on && panel.glow.needsFolder && !panel.glow.saving && panel.glow.lastError === ""
        text: qsTr("This photo is on the telescope. Nothing is saved there, so choose a folder on this computer.")
    }
    Line {
        objectName: "glowSave"
        width: parent.width
        visible: !(panel.here && panel.glow.saving)
        enabled: panel.on
        text: panel.here && panel.glow.needsFolder ? qsTr("Choose another folder…") : qsTr("Save for Siril")
        tip: !panel.available ? panel.why : !panel.on ? qsTr("Choose Gentle, Strong or Automatic first. There is nothing removed to save yet.")
                           : panel.glow.needsFolder ? qsTr("Asks where to put the new FITS file and saves it there, with the glow removed. The original stays as it is.")
                           : qsTr("Saves a new FITS file with the glow removed, for more work in Siril. It goes beside the original, which stays as it is.")
        onClicked: panel.saveFits()
    }
    ProgressBar {
        objectName: "glowSaving"
        width: parent.width
        visible: panel.here && panel.glow.saving
        indeterminate: true
        property string tip: qsTr("Moves for as long as the file is being saved.")
        Accessible.name: qsTr("Saving…")
        Accessible.description: tip
    }
    Line {
        objectName: "glowStop"
        width: parent.width
        visible: panel.here && panel.glow.saving
        text: qsTr("Stop")
        tip: qsTr("Stops saving. No file is left behind.")
        onClicked: panel.glow.cancelSave()
    }
    Label {
        textFormat: Text.PlainText
        objectName: "glowSaved"
        visible: panel.here && !panel.glow.saving && text !== ""
        text: !panel.here ? "" : panel.glow.lastError !== "" ? panel.glow.lastError
            : panel.glow.savedPath === "" ? ""
            : qsTr("Saved to %1").arg(panel.glow.savedPath) + (panel.glow.savedGlowPath !== "" ? "\n" + qsTr("The glow: %1").arg(panel.glow.savedGlowPath) : "")
        color: panel.here && panel.glow.lastError !== "" ? Theme.problem : Theme.good
        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
    }

    Line {
        objectName: "glowTools"
        width: parent.width
        visible: panel.advanced
        flat: true
        text: (panel.open ? "▾ " : "▸ ") + qsTr("Light pollution tools")
        tip: panel.open ? qsTr("Hides the tools below. What you set stays.") : qsTr("Shows what is removed, where the sky is measured and how the glow is worked out.")
        Accessible.name: qsTr("Light pollution tools")
        onClicked: { panel.open = !panel.open; if (!panel.open) { panel.view = "picture"; panel.showPoints = false } }
    }

    Column {
        objectName: "glowSection"
        width: parent.width
        spacing: 4
        visible: panel.advanced && panel.open

        Line {
            objectName: "glowGuide"
            width: parent.width
            visible: panel.guided
            text: qsTr("Guide", "button that explains the light pollution tools step by step")
            tip: qsTr("Leads you through these tools one step at a time. You press every button yourself.")
            onClicked: panel.guideWanted()
        }
        Label { textFormat: Text.PlainText; objectName: "glowToolsOff"; visible: !panel.on; text: panel.whyOff }

        Label { text: qsTr("Show") }
        GlowChoice {
            name: "glowView"
            width: parent.width
            usable: panel.on
            whyNot: panel.whyOff
            value: panel.view
            choices: [
                { value: "picture", label: qsTr("Picture"),      tip: qsTr("Shows the picture with the glow removed.") },
                { value: "glow",    label: qsTr("Glow only"),    tip: qsTr("Shows only what is taken away, strengthened. If you can see your nebula in it, too much is removed.") },
                { value: "both",    label: qsTr("Side by side"), tip: qsTr("Shows the picture before and after, next to each other.") }
            ]
            onChosen: function(value) { panel.view = value }
        }

        Tick {
            id: pointsBox
            objectName: "glowPoints"
            enabled: panel.on
            text: qsTr("Show measuring points")
            checked: panel.showPoints
            tip: enabled ? qsTr("Marks the places where Meridian measures the empty sky, and the areas it leaves out.") : panel.whyOff
            onToggled: { panel.showPoints = checked; checked = Qt.binding(function() { return panel.showPoints }) }
        }
        Label {
            textFormat: Text.PlainText
            objectName: "glowHint"
            visible: panel.editing
            text: panel.protecting === "circle" ? qsTr("Press in the middle of your object and drag outward. Esc stops.")
                : panel.protecting === "free" ? qsTr("Draw around your object. Esc stops.")
                : qsTr("Click empty sky to add a point. Click a point to remove it, or drag it.")
        }
        Label { objectName: "glowWhole"; visible: panel.editing && panel.trimmed; text: qsTr("The edges are not trimmed while you work on the points.") }
        Line {
            objectName: "glowPlaceAgain"
            width: parent.width
            enabled: panel.on
            text: qsTr("Place again")
            tip: enabled ? qsTr("Puts the automatic points back. Points you added or moved are lost, but Undo brings them back.") : panel.whyOff
            onClicked: panel.glow.placeAgain()
        }
        GlowShare {
            key: "count"
            width: parent.width
            label: qsTr("How many points")
            tip: qsTr("More points follow uneven glow better. Fewer are safer near nebula.")
            value: panel.kept.count || 0
            usable: panel.on
            whyNot: panel.whyOff
            onMoved: function(key, value) { panel.glow.set(key, value) }
        }
        GlowShare {
            key: "tolerance"
            width: parent.width
            label: qsTr("Skip bright places")
            tip: qsTr("Lower skips more places that may be nebula or stars. Higher uses more of the picture, for very strong glow.")
            value: panel.kept.tolerance || 0
            usable: panel.on
            whyNot: panel.whyOff
            onMoved: function(key, value) { panel.glow.set(key, value) }
        }

        Label { text: qsTr("Protect an area") }
        Row {
            objectName: "glowProtect"
            width: parent.width
            spacing: 4
            Line {
                objectName: "glowCircle"
                width: (parent.width - 4) / 2
                enabled: panel.on
                text: qsTr("Circle")
                checked: panel.protecting === "circle"
                tip: enabled ? qsTr("Draws a circle around something you want to keep. The sky is not measured there. On the keyboard, press Enter to place it.") : panel.whyOff
                onClicked: panel.protect("circle")
            }
            Line {
                objectName: "glowFree"
                width: (parent.width - 4) / 2
                enabled: panel.on
                text: qsTr("Freehand")
                checked: panel.protecting === "free"
                tip: enabled ? qsTr("Draw around something you want to keep, in any shape. The sky is not measured there.") : panel.whyOff
                onClicked: panel.protect("free")
            }
        }
        Row {
            width: parent.width
            spacing: 4
            Line {
                objectName: "glowUndo"
                width: (parent.width - 4) / 2
                enabled: panel.on && panel.glow.canUndo
                text: qsTr("Undo")
                tip: enabled ? qsTr("Takes back your last change to points or areas (Ctrl+Z).") : !panel.on ? panel.whyOff : qsTr("There is no change to points or areas to take back.")
                onClicked: panel.glow.undo()
            }
            Line {
                objectName: "glowRedo"
                width: (parent.width - 4) / 2
                enabled: panel.on && panel.glow.canRedo
                text: qsTr("Redo")
                tip: enabled ? qsTr("Does it again (Ctrl+Shift+Z).") : !panel.on ? panel.whyOff : qsTr("You have not taken anything back.")
                onClicked: panel.glow.redo()
            }
        }

        Label { text: qsTr("Shape of the glow") }
        GlowChoice {
            name: "glowShape"
            stacked: true
            width: parent.width
            usable: panel.on
            whyNot: panel.whyOff
            value: panel.kept.shape || ""
            choices: [
                { value: "straight", label: qsTr("Straight slope"), tip: qsTr("For glow that gets evenly brighter toward one side.") },
                { value: "curve",    label: qsTr("Simple curve"),   tip: qsTr("For wide glow, such as the Moon or a town far away. This is what Gentle uses.") },
                { value: "flexible", label: qsTr("Flexible"),       tip: qsTr("Follows uneven glow and coloured corners. This is what Strong uses.") }
            ]
            onChosen: function(value) { panel.glow.set("shape", value) }
        }
        GlowShare {
            key: "smoothness"
            width: parent.width
            label: qsTr("Smoothness")
            tip: qsTr("Higher removes only wide glow. Lower also removes small patches, and faint nebula more easily.")
            value: panel.kept.smoothness || 0
            usable: panel.on && panel.kept.shape === "flexible"
            whyNot: panel.on ? qsTr("Only for the shape Flexible.") : panel.whyOff
            onMoved: function(key, value) { panel.glow.set(key, value) }
        }
        GlowShare {
            key: "amount"
            width: parent.width
            label: qsTr("How much")
            tip: qsTr("How much of the glow is taken away. 100% removes all that was found.")
            value: panel.kept.amount || 0
            usable: panel.on
            whyNot: panel.whyOff
            onMoved: function(key, value) { panel.glow.set(key, value) }
        }
        GlowChoice {
            name: "glowWay"
            width: parent.width
            usable: panel.on
            whyNot: panel.whyOff
            value: panel.kept.divide ? "divide" : "subtract"
            choices: [
                { value: "subtract", label: qsTr("Subtract"), tip: qsTr("For light added to the sky, such as lamps and the Moon. Right for nearly every picture.") },
                { value: "divide",   label: qsTr("Divide"),   tip: qsTr("For corners that are dark because of the telescope. Flats taken with your photos do this better.") }
            ]
            onChosen: function(value) { panel.glow.set("divide", value === "divide") }
        }
        Tick {
            objectName: "glowSameShape"
            enabled: panel.on
            text: qsTr("Same shape for all colours")
            checked: panel.kept.sameShape === true
            tip: enabled ? qsTr("Removes the same pattern from red, green and blue. Safer for the colours of faint nebula, but leaves coloured corners.") : panel.whyOff
            onToggled: { panel.glow.set("sameShape", checked); checked = Qt.binding(function() { return panel.kept.sameShape === true }) }
        }

        Label { text: qsTr("Settings for this picture") }
        Line {
            objectName: "glowCopy"
            width: parent.width
            enabled: panel.on
            text: qsTr("Copy settings")
            tip: enabled ? qsTr("Copies these settings for other pictures. Points and areas are not copied.") : panel.whyOff
            onClicked: panel.glow.copySettings()
        }
        Line {
            objectName: "glowUseCopied"
            width: parent.width
            enabled: panel.available && panel.glow.hasCopied
            text: qsTr("Use copied settings")
            tip: enabled ? qsTr("Uses the copied settings here.") : !panel.available ? panel.why : qsTr("Press Copy settings in another picture first.")
            onClicked: panel.glow.useCopied()
        }
        Line {
            objectName: "glowReset"
            width: parent.width
            enabled: panel.available && panel.glow.changedByHand
            text: qsTr("Back to automatic")
            tip: enabled ? qsTr("Clears your points, areas and settings for this picture. Asks first, because this cannot be undone.") : !panel.available ? panel.why : qsTr("You have not changed anything for this picture.")
            onClicked: sure.open()
        }
        Tick {
            objectName: "glowAlsoGlow"
            enabled: panel.on
            text: qsTr("Also save the glow")
            checked: panel.alsoGlow
            tip: enabled ? qsTr("Save for Siril then also saves what was removed, as a second FITS file, so you can check it.") : panel.whyOff
            onToggled: { panel.alsoGlow = checked; checked = Qt.binding(function() { return panel.alsoGlow }) }
        }
    }

    function protect(kind) {
        if (protecting === kind) { protecting = ""; return }
        showPoints = true
        protecting = kind
    }

    AppDialog {
        id: sure
        objectName: "glowSure"
        title: qsTr("Back to automatic?")
        contentItem: Column {
            spacing: 10
            Text {
                width: parent.width
                text: qsTr("This clears your points, areas and settings for this picture. It cannot be undone.")
                color: Theme.text; font.pixelSize: 13; wrapMode: Text.WordWrap
            }
            Row {
                anchors.right: parent.right
                spacing: Theme.spaceS
                AppButton { text: qsTr("Cancel"); tip: qsTr("Keeps what you set."); onClicked: sure.reject() }
                AppButton { objectName: "glowSureYes"; text: qsTr("Clear them"); primary: true; tip: qsTr("Clears them now. The photo itself is not changed."); onClicked: sure.accept() }
            }
        }
        onAccepted: panel.glow.reset()
    }
}
