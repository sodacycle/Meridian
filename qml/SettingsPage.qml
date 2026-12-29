import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Meridian

Rectangle {
    id: prefs
    signal closed()
    signal updatesWanted()

    color: Theme.background

    readonly property color card:    Theme.surface
    readonly property color divider: Theme.line
    readonly property color primary: Theme.text
    readonly property color label:   Theme.text
    readonly property color muted:   Theme.textSoft

    palette.window:          Theme.background
    palette.windowText:      Theme.text
    palette.base:            Theme.surfaceTop
    palette.text:            Theme.text
    palette.button:          Theme.surfaceTop
    palette.buttonText:      Theme.text
    palette.mid:             Theme.lineStrong
    palette.highlight:       Theme.accent
    palette.highlightedText: Theme.accentInk
    palette.disabled.windowText: Theme.lineStrong
    palette.disabled.text:       Theme.lineStrong
    palette.disabled.buttonText: Theme.lineStrong

    // Edits are held in this draft and only written to the live settings on Save,
    // so Close without saving discards them. Loaded from the current settings
    // each time the window opens.
    QtObject {
        id: draft
        property real stretchMin: 0.01
        property real stretchMax: 2.0
        property real clipMin:    90.0
        property real clipMax:    99.9
        property int  denoiseMax: 5
        property string cullSensitivity: "balanced"
        property bool cullStarCount:  true
        property bool cullBrightness: true
        property bool cullFwhm:       true
        property bool cullEcc:        true
        property bool cullNoise:      true
        property bool advanced:     false
        property bool followDesktopTheme:     false
        property bool tooltips:               true
        property bool launchViewerOnSelect:   true
        property bool reuseViewerWindow:      true
        property bool rememberViewerGeometry: false
        property bool confirmRejectDelete:    true
        property string astroFolder:          ""
        property bool seestarAutoImport:      false
        property bool sortWhileCopying:       false
        property bool seestarKeepUp:          false
        property string language:             ""
        property string clock:                ""
        property bool keepWeb:                true
        property string pickPictures:         "mine"
        property string updates:              "all"

        // SettingsView calls this for its own reset; here it mirrors the Defaults
        // button's viewer-related portion so the shared component still works.
        function resetViewerDefaults() {
            stretchMin = 0.01; stretchMax = 2.0; clipMin = 90.0; clipMax = 99.9; denoiseMax = 5
            cullSensitivity = "balanced"
            cullStarCount = true; cullBrightness = true; cullFwhm = true; cullEcc = true; cullNoise = true
        }
    }

    Connections {
        target: appSettings
        function onAdvancedChanged() { draft.advanced = appSettings.advanced }
    }

    function loadDraft() {
        draft.stretchMin = appSettings.stretchMin
        draft.stretchMax = appSettings.stretchMax
        draft.clipMin    = appSettings.clipMin
        draft.clipMax    = appSettings.clipMax
        draft.denoiseMax = appSettings.denoiseMax
        draft.cullSensitivity = appSettings.cullSensitivity
        draft.cullStarCount  = appSettings.cullStarCount
        draft.cullBrightness = appSettings.cullBrightness
        draft.cullFwhm       = appSettings.cullFwhm
        draft.cullEcc        = appSettings.cullEcc
        draft.cullNoise      = appSettings.cullNoise
        draft.advanced     = appSettings.advanced
        draft.followDesktopTheme     = appSettings.followDesktopTheme
        draft.tooltips               = appSettings.tooltips
        draft.launchViewerOnSelect   = appSettings.launchViewerOnSelect
        draft.reuseViewerWindow      = appSettings.reuseViewerWindow
        draft.rememberViewerGeometry = appSettings.rememberViewerGeometry
        draft.confirmRejectDelete    = appSettings.confirmRejectDelete
        draft.astroFolder            = appSettings.astroFolder
        draft.seestarAutoImport      = appSettings.seestarAutoImport
        draft.sortWhileCopying       = appSettings.sortWhileCopying
        draft.seestarKeepUp          = appSettings.seestarKeepUp
        draft.language               = language.current
        draft.clock                  = worldClock.choice
        draft.keepWeb                = webStore.enabled
        draft.pickPictures           = objectPictures.choice
        draft.updates                = updateService.mode
    }

    function commitDraft() {
        appSettings.stretchMin = draft.stretchMin
        appSettings.stretchMax = draft.stretchMax
        appSettings.clipMin    = draft.clipMin
        appSettings.clipMax    = draft.clipMax
        appSettings.denoiseMax = draft.denoiseMax
        appSettings.cullSensitivity = draft.cullSensitivity
        appSettings.cullStarCount  = draft.cullStarCount
        appSettings.cullBrightness = draft.cullBrightness
        appSettings.cullFwhm       = draft.cullFwhm
        appSettings.cullEcc        = draft.cullEcc
        appSettings.cullNoise      = draft.cullNoise
        appSettings.advanced     = draft.advanced
        appSettings.followDesktopTheme     = draft.followDesktopTheme
        appSettings.tooltips               = draft.tooltips
        appSettings.launchViewerOnSelect   = draft.launchViewerOnSelect
        appSettings.reuseViewerWindow      = draft.reuseViewerWindow
        appSettings.rememberViewerGeometry = draft.rememberViewerGeometry
        appSettings.confirmRejectDelete    = draft.confirmRejectDelete
        appSettings.astroFolder            = draft.astroFolder
        appSettings.seestarAutoImport      = draft.seestarAutoImport
        appSettings.sortWhileCopying       = draft.sortWhileCopying
        appSettings.seestarKeepUp          = draft.seestarKeepUp
        worldClock.choice                  = draft.clock
        webStore.enabled                   = draft.keepWeb
        objectPictures.choice              = draft.pickPictures
        updateService.mode                 = draft.updates
        language.current                   = draft.language
    }

    function loadDefaultsIntoDraft() {
        draft.resetViewerDefaults()
        draft.advanced     = false
        draft.followDesktopTheme     = false
        draft.tooltips               = true
        draft.launchViewerOnSelect   = true
        draft.reuseViewerWindow      = true
        draft.rememberViewerGeometry = false
        draft.confirmRejectDelete    = true
        draft.seestarAutoImport      = false
        draft.sortWhileCopying       = false
        draft.seestarKeepUp          = false
        draft.language               = ""
        draft.clock                  = ""
        draft.keepWeb                = true
        draft.pickPictures           = "mine"
        // The default astrophotography folder is a user choice; Defaults leaves it as-is.
    }

    function open() {
        loadDraft()
        webStore.measure()
    }

    function sizeText(bytes) {
        return bytes >= 1e9 ? (bytes / 1e9).toFixed(1) + " GB" : Math.max(1, Math.round(bytes / 1e6)) + " MB"
    }

    onVisibleChanged: if (visible) open()

    component Picker: ComboBox {
        id: picker

        property string tip: ""
        Accessible.description: tip
        property string chosen: ""
        signal picked(string value)

        function sync() { picker.currentIndex = Math.max(0, picker.indexOfValue(picker.chosen)) }

        width: Math.min(360, parent.width)
        textRole: "name"
        valueRole: "code"
        onChosenChanged: sync()
        onModelChanged: Qt.callLater(sync)
        onActivated: picked(currentValue)
        Component.onCompleted: sync()
    }

    Connections {
        target: appSettings
        function onAdvancedChanged() { draft.advanced = appSettings.advanced }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        ScreenHeader {
            Layout.fillWidth: true
            title: qsTr("Settings")
            subtitle: qsTr("Changes are kept when you press Save")
            AppButton {
                text: qsTr("Defaults")
                quiet: true
                onClicked: { prefs.loadDefaultsIntoDraft(); prefs.commitDraft() }
                tip: qsTr("Puts every setting back as it was at first and saves them at once. Your photos folder and your photos stay as they are.")
            }
            AppButton {
                text: qsTr("Cancel")
                tip: qsTr("Closes Settings without keeping your changes.")
                onClicked: prefs.closed()
            }
            AppButton {
                objectName: "settingsSave"
                text: qsTr("Save")
                tip: qsTr("Keeps your changes and closes Settings.")
                primary: true
                onClicked: { prefs.commitDraft(); prefs.closed() }
            }
        }

        ScrollView {
            id: prefsScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            Column {
                width: prefsScroll.availableWidth

                Column {
            width: parent.width
            spacing: 16
            padding: 24

            Rectangle {
                width: parent.width - 48
                height: levelCol.height + 32
                color: prefs.card; border.color: prefs.divider; border.width: 1; radius: 6

                Column {
                    id: levelCol
                    anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
                    anchors.margins: 16
                    spacing: 10

                    Text { text: qsTr("Look and level"); font.pixelSize: Theme.textL; font.bold: true; color: prefs.primary }

                    Text { text: qsTr("Language"); color: prefs.label; font.pixelSize: Theme.textS }
                    Picker {
                        objectName: "languagePicker"
                        Accessible.name: qsTr("Language")
                        tip: qsTr("The language of every text in Meridian. It changes when you press Save.")
                        model: [{ code: "", name: qsTr("Same as this computer") }].concat(language.choices)
                        chosen: draft.language
                        onPicked: function(value) { draft.language = value }
                    }

                    Text { text: qsTr("Clock"); color: prefs.label; font.pixelSize: Theme.textS }
                    Picker {
                        objectName: "clockPicker"
                        Accessible.name: qsTr("Clock")
                        tip: qsTr("The time zone for all times Meridian shows, such as when an object is highest.")
                        model: [{ code: "", name: qsTr("Automatic") }, { code: "computer", name: qsTr("This computer's clock") }]
                               .concat(worldClock.zones().map(function(zone) { return { code: zone, name: zone } }))
                        chosen: draft.clock
                        onPicked: function(value) { draft.clock = value }
                    }
                    Text {
                        width: parent.width; wrapMode: Text.WordWrap
                        text: qsTr("Automatic uses this computer's clock, or an estimate when your location is far away.")
                        color: prefs.muted; font.pixelSize: Theme.textS
                    }

                    CheckBox {
                        objectName: "showAdvanced"
                        text: qsTr("Show advanced tools")
                        property string tip: qsTr("The same as Advanced in the side menu. It changes when you press Save.")
                        Accessible.description: tip
                        checked: draft.advanced
                        onToggled: draft.advanced = checked
                        font.pixelSize: Theme.textS
                    }
                    Text {
                        width: parent.width; wrapMode: Text.WordWrap; leftPadding: 26
                        text: qsTr("Adds more pages to the menu and more numbers to each page. The same switch is at the bottom of the menu.")
                        color: prefs.muted; font.pixelSize: Theme.textS
                    }

                    CheckBox {
                        text: qsTr("Use my desktop's colours and controls")
                        property string tip: qsTr("Follows the colours of your computer, also light ones. Restart Meridian to see it.")
                        Accessible.description: tip
                        checked: draft.followDesktopTheme
                        onToggled: draft.followDesktopTheme = checked
                        font.pixelSize: Theme.textS
                    }
                    Text {
                        width: parent.width; wrapMode: Text.WordWrap; leftPadding: 26
                        text: qsTr("Replaces Meridian's own look. Takes effect the next time you open Meridian.")
                        color: prefs.muted; font.pixelSize: Theme.textS
                    }

                    CheckBox {
                        objectName: "tooltips"
                        text: qsTr("Show tooltips when I rest the mouse on something")
                        property string tip: qsTr("Small explanations like this one, also when you move with the Tab key. It changes when you press Save.")
                        Accessible.description: tip
                        checked: draft.tooltips
                        onToggled: draft.tooltips = checked
                        font.pixelSize: Theme.textS
                    }
                    Text {
                        width: parent.width; wrapMode: Text.WordWrap; leftPadding: 26
                        text: qsTr("Text that does not fit is still shown in full.")
                        color: prefs.muted; font.pixelSize: Theme.textS
                    }

                    AppButton {
                        objectName: "tipsAgain"
                        enabled: appSettings.tipsSeen.length > 0
                        text: qsTr("Show guides again")
                        tip: enabled ? qsTr("Every page offers its guide once more, and the ticks in Help are cleared. This works at once.") : qsTr("Every guide is already waiting to be shown.")
                        onClicked: appSettings.tipsSeen = []
                    }
                    AppButton {
                        text: qsTr("Save and show the welcome again")
                        tip: qsTr("Keeps your changes, then opens the first page, where you say what you have.")
                        onClicked: {
                            prefs.commitDraft()
                            appSettings.welcomePending = true
                            prefs.closed()
                        }
                    }
                }
            }

            Rectangle {
                objectName: "settingsPhotos"
                width: parent.width - 48
                height: appCol.height + 32
                color: prefs.card; border.color: prefs.divider; border.width: 1; radius: 6

                Column {
                    id: appCol
                    anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
                    anchors.margins: 16
                    spacing: 10

                    Text { text: qsTr("Application"); font.pixelSize: Theme.textL; font.bold: true; color: prefs.primary }
                    Text {
                        width: parent.width; wrapMode: Text.WordWrap
                        text: qsTr("How Meridian behaves when you open and work with images.")
                        color: prefs.muted; font.pixelSize: Theme.textS
                    }

                    CheckBox {
                        text: qsTr("Open a photo when I click it in All files")
                        property string tip: qsTr("Off: a click only selects the photo, and Open shows it.")
                        Accessible.description: tip
                        checked: draft.launchViewerOnSelect
                        onToggled: draft.launchViewerOnSelect = checked
                        font.pixelSize: Theme.textS
                    }
                    Text {
                        width: parent.width; wrapMode: Text.WordWrap; leftPadding: 26
                        text: qsTr("Turn off to just select the row.")
                        color: prefs.muted; font.pixelSize: Theme.textS
                    }

                    CheckBox {
                        text: qsTr("Open each photo in its own window")
                        property string tip: qsTr("Lets you put photos side by side.")
                        Accessible.description: tip
                        checked: !draft.reuseViewerWindow
                        onToggled: draft.reuseViewerWindow = !checked
                        font.pixelSize: Theme.textS
                    }
                    Text {
                        width: parent.width; wrapMode: Text.WordWrap; leftPadding: 26
                        text: qsTr("Useful with two screens. Otherwise photos open inside Meridian.")
                        color: prefs.muted; font.pixelSize: Theme.textS
                    }

                    CheckBox {
                        text: qsTr("Remember the size and position of photo windows")
                        property string tip: qsTr("Photo windows open where you last left them. This is about photos in their own window.")
                        Accessible.description: tip
                        checked: draft.rememberViewerGeometry
                        onToggled: draft.rememberViewerGeometry = checked
                        font.pixelSize: Theme.textS
                    }

                    CheckBox {
                        text: qsTr("Confirm before rejecting or deleting frames")
                        property string tip: qsTr("Asks each time before a photo is moved to the rejected folder or the Trash. Off: it happens at once.")
                        Accessible.description: tip
                        checked: draft.confirmRejectDelete
                        onToggled: draft.confirmRejectDelete = checked
                        font.pixelSize: Theme.textS
                    }
                }
            }

            Rectangle {
                objectName: "settingsWeb"
                width: parent.width - 48
                height: webCol.height + 32
                color: prefs.card; border.color: prefs.divider; border.width: 1; radius: 6

                Column {
                    id: webCol
                    anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
                    anchors.margins: 16
                    spacing: 10

                    Text { text: qsTr("From the internet"); font.pixelSize: Theme.textL; font.bold: true; color: prefs.primary }
                    Text {
                        width: parent.width; wrapMode: Text.WordWrap
                        text: qsTr("Weather, descriptions, pictures and the paths of comets.")
                        color: prefs.muted; font.pixelSize: Theme.textS
                    }

                    CheckBox {
                        objectName: "keepWeb"
                        text: qsTr("Keep a copy of what was looked up")
                        property string tip: qsTr("Keeps weather, descriptions, pictures and comet paths on this computer, so they are not asked for again each time.")
                        Accessible.description: tip
                        checked: draft.keepWeb
                        onToggled: draft.keepWeb = checked
                        font.pixelSize: Theme.textS
                    }
                    Text {
                        textFormat: Text.PlainText
                        width: parent.width; wrapMode: Text.WordWrap; leftPadding: 26
                        text: draft.keepWeb
                              ? qsTr("Pages open faster, and what you have seen before also works without internet.")
                              : qsTr("Nothing is kept. When you press Save, what is there now is deleted, and Meridian looks everything up again each time you open it.")
                        color: prefs.muted; font.pixelSize: Theme.textS
                    }
                    Row {
                        leftPadding: 26
                        spacing: 12
                        AppButton {
                            objectName: "clearWeb"
                            text: qsTr("Clear", "verb, on a button")
                            enabled: webStore.bytes > 0
                            onClicked: webStore.clear()
                            Accessible.name: qsTr("Clear what was looked up")
                            tip: enabled ? qsTr("Deletes the weather, descriptions, pictures and comet paths kept here, at once. They are looked up again when needed.") : qsTr("There is nothing to clear.")
                        }
                        Text {
                            textFormat: Text.PlainText
                            objectName: "webSize"
                            height: Theme.controlHeight
                            verticalAlignment: Text.AlignVCenter
                            text: webStore.bytes > 0 ? qsTr("Uses %1 on this computer").arg(prefs.sizeText(webStore.bytes)) : qsTr("Nothing is kept right now")
                            color: prefs.label; font.pixelSize: Theme.textS
                        }
                    }

                    Text {
                        width: parent.width; wrapMode: Text.WordWrap; leftPadding: 26
                        text: qsTr("Clearing never touches your own photos or stacks.")
                        color: prefs.muted; font.pixelSize: Theme.textS
                    }

                    Text { text: qsTr("Pictures on Best picks"); color: prefs.label; font.pixelSize: Theme.textS }
                    Picker {
                        objectName: "picturesPicker"
                        Accessible.name: qsTr("Pictures on Best picks")
                        tip: qsTr("Which pictures you see next to the objects under Tonight.")
                        model: [{ code: "mine", name: qsTr("My own stacks first, then Wikipedia") },
                                { code: "web", name: qsTr("Always Wikipedia") },
                                { code: "none", name: qsTr("Drawings only") }]
                        chosen: draft.pickPictures
                        onPicked: function(value) { draft.pickPictures = value }
                    }
                }
            }

            Rectangle {
                width: parent.width - 48
                height: updateCol.height + 32
                color: prefs.card; border.color: prefs.divider; border.width: 1; radius: 6

                Column {
                    id: updateCol
                    anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
                    anchors.margins: 16
                    spacing: 10

                    Text { text: qsTr("Updates"); font.pixelSize: Theme.textL; font.bold: true; color: prefs.primary }
                    Text {
                        width: parent.width; wrapMode: Text.WordWrap
                        text: qsTr("Meridian can look on GitHub for a new version each time it opens. It always asks before it changes anything.")
                        color: prefs.muted; font.pixelSize: Theme.textS
                    }
                    Picker {
                        objectName: "updatesPicker"
                        Accessible.name: qsTr("Updates")
                        tip: qsTr("Which new versions Meridian tells you about when it opens.")
                        model: [{ code: "all", name: qsTr("All updates") },
                                { code: "big", name: qsTr("Only big updates") },
                                { code: "off", name: qsTr("Don't check") }]
                        chosen: draft.updates
                        onPicked: function(value) { draft.updates = value }
                    }
                    Text {
                        textFormat: Text.PlainText
                        width: parent.width; wrapMode: Text.WordWrap
                        text: draft.updates === "big" ? qsTr("Big updates bring new features, such as 1.2 or 2.0. Small ones, such as 1.1.2, are left out.")
                            : draft.updates === "off" ? qsTr("Meridian does not contact GitHub by itself. You can still check here.")
                            : qsTr("Big updates with new features, such as 1.2, and small ones that mostly fix problems, such as 1.1.2.")
                        color: prefs.muted; font.pixelSize: Theme.textS
                    }
                    AppButton {
                        objectName: "checkUpdates"
                        text: qsTr("Check now")
                        tip: qsTr("Looks on the internet for a new version now. Nothing is changed until you say so.")
                        onClicked: prefs.updatesWanted()
                    }
                }
            }

            Rectangle {
                objectName: "settingsSeestar"
                width: parent.width - 48
                height: libCol.height + 32
                color: prefs.card; border.color: prefs.divider; border.width: 1; radius: 6

                Column {
                    id: libCol
                    anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
                    anchors.margins: 16
                    spacing: 10

                    Text { text: qsTr("Library & Seestar"); font.pixelSize: Theme.textL; font.bold: true; color: prefs.primary }
                    Text {
                        width: parent.width; wrapMode: Text.WordWrap
                        text: qsTr("Where your astrophotography files live, and how new Seestar captures get there.")
                        color: prefs.muted; font.pixelSize: Theme.textS
                    }

                    Text { text: qsTr("Photos folder on this computer"); color: prefs.label; font.pixelSize: Theme.textS }
                    Row {
                        width: parent.width
                        spacing: 8

                        Rectangle {
                            width: parent.width - chooseBtn.width - clearBtn.width - 16
                            height: Theme.controlHeight
                            color: Theme.background; border.color: prefs.divider; border.width: 1; radius: 4
                            Text {
                                textFormat: Text.PlainText
                                anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                                verticalAlignment: Text.AlignVCenter
                                text: draft.astroFolder !== "" ? draft.astroFolder : qsTr("Not set")
                                color: draft.astroFolder !== "" ? prefs.primary : prefs.muted
                                font.pixelSize: Theme.textS; elide: Text.ElideMiddle
                            }
                        }
                        AppButton {
                            id: chooseBtn
                            text: qsTr("Choose…")
                            tip: qsTr("Choose the folder Copy and sort copies to. Photos already in another folder are not moved.")
                            onClicked: {
                                var d = scanner.selectDirectory()
                                if (d !== "") draft.astroFolder = d
                            }
                        }
                        AppButton {
                            id: clearBtn
                            text: qsTr("Clear", "verb, on a button")
                            tip: enabled ? qsTr("Forgets this choice. The folder and its photos stay.") : qsTr("No folder is chosen.")
                            enabled: draft.astroFolder !== ""
                            onClicked: draft.astroFolder = ""
                        }
                    }
                    Text {
                        textFormat: Text.PlainText
                        width: parent.width; wrapMode: Text.Wrap
                        text: draft.astroFolder !== ""
                              ? qsTr("Seestar files are copied directly into:  %1").arg(draft.astroFolder)
                              : qsTr("Set for you the first time you use Copy and sort.")
                        color: prefs.muted; font.pixelSize: Theme.textS
                    }

                    CheckBox {
                        text: qsTr("Open Copy and sort when a Seestar is connected")
                        property string tip: enabled ? qsTr("Takes you to that page as soon as you plug the telescope in.") : qsTr("Choose a photos folder first.")
                        Accessible.description: tip
                        checked: draft.seestarAutoImport
                        enabled: draft.astroFolder !== ""
                        onToggled: draft.seestarAutoImport = checked
                        font.pixelSize: Theme.textS
                    }
                    Text {
                        textFormat: Text.PlainText
                        width: parent.width; wrapMode: Text.WordWrap; leftPadding: 26
                        visible: !draft.seestarKeepUp || draft.astroFolder === ""
                        text: draft.astroFolder === "" ? qsTr("Choose a photos folder first.") : qsTr("Nothing is copied until you press the button there.")
                        color: prefs.muted; font.pixelSize: Theme.textS
                    }

                    CheckBox {
                        objectName: "seestarKeepUp"
                        text: qsTr("Copy new photos by themselves while a Seestar is connected")
                        property string tip: enabled ? qsTr("Copies in the background, without asking each time.") : qsTr("Choose a photos folder first.")
                        Accessible.description: tip
                        checked: draft.seestarKeepUp
                        enabled: draft.astroFolder !== ""
                        onToggled: draft.seestarKeepUp = checked
                        font.pixelSize: Theme.textS
                    }
                    Text {
                        width: parent.width; wrapMode: Text.WordWrap; leftPadding: 26
                        text: qsTr("Meridian looks every two minutes and sorts what is new. JPEGs go in their own folder, or are not copied if you chose I don't need them on Copy and sort. Nothing on the telescope is changed. Stop pauses it until you connect the Seestar again.")
                        color: prefs.muted; font.pixelSize: Theme.textS
                    }

                    CheckBox {
                        objectName: "sortWhileCopying"
                        text: qsTr("Sort photos while they are copied from a Seestar")
                        property string tip: qsTr("Saves a second round of moving files at the end.")
                        Accessible.description: tip
                        checked: draft.sortWhileCopying
                        onToggled: draft.sortWhileCopying = checked
                        font.pixelSize: Theme.textS
                    }
                    Text {
                        textFormat: Text.PlainText
                        width: parent.width; wrapMode: Text.WordWrap; leftPadding: 26
                        text: draft.sortWhileCopying
                              ? qsTr("Each photo goes into its sorted folder as soon as it arrives. If you stop partway, what you have is already sorted.")
                              : qsTr("Photos are sorted after everything has been copied.")
                        color: prefs.muted; font.pixelSize: Theme.textS
                    }
                }
            }

            Text { text: qsTr("Photos"); font.pixelSize: Theme.textL; font.bold: true; color: prefs.primary }
            Text {
                width: parent.width - 48; wrapMode: Text.WordWrap
                text: qsTr("How far the brightness controls go, and how strict the photo check is.")
                color: prefs.muted; font.pixelSize: Theme.textS
            }
                }

                SettingsView {
                    width: parent.width
                    model: draft
                    showHeading: false
                    showReset: false
                }
            }
        }
    }
}
