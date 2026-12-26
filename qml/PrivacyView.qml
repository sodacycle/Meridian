import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Meridian

FocusScope {
    id: privacy

    property bool review: false
    property bool changed: false
    property bool showEverything: false
    property string updates: "all"
    readonly property bool tight: !showEverything && !review && page.height < 620

    signal accepted()
    signal declined()
    signal closed()

    readonly property string fullText:
        qsTr("Meridian is a local astrophotography session manager. It runs on your computer and keeps your image data on your machine. Please review how it uses your internet connection and your files before continuing.<br><br><b>Internet access</b><br>Meridian connects to the internet only to enrich your sessions, and only over secure (HTTPS) connections. No account, sign-in, analytics, advertising, or usage tracking is involved, and your image files are never uploaded. It contacts these services:<br>&nbsp;&nbsp;•&nbsp; <b>Location</b> — your device's position service, with a fallback to an IP-based lookup (ipinfo.io), to determine your observing location for weather and planning.<br>&nbsp;&nbsp;•&nbsp; <b>Weather</b> — Open-Meteo, to fetch past and forecast sky conditions for your location and imaging dates.<br>&nbsp;&nbsp;•&nbsp; <b>Object info</b> — Wikipedia, for a summary when you open an object, and for pictures of the objects on Best picks and Planets and comets. The pictures come from Wikimedia, and their makers are named.<br>&nbsp;&nbsp;•&nbsp; <b>Comets</b> — the Minor Planet Center, for the current list of comet orbits. The whole list is fetched, and nothing about you is sent.<br>&nbsp;&nbsp;•&nbsp; <b>Updates</b> — GitHub, to see whether there is a new version of Meridian, and to download it when you choose to. GitHub sees your internet address and the version you have. You can turn this off on this page or in <b>Settings</b>.<br>Only your coordinates, rounded to about a kilometre, the dates of your photos (for weather) and the object names (for Wikipedia) are sent — never your files or personal information. If you stay offline, Meridian still works; these features show what was looked up before, or nothing.<br>The answers are kept on your computer, so they need not be asked for again. In <b>Settings</b> you can see how much space they use, clear them, or turn this off. Choosing <b>Drawings only</b> there means no pictures are fetched.<br><br><b>Files and folders</b><br>Meridian only touches folders you add to the scan list and a Seestar telescope when you connect one, plus a small settings/database area in your user profile:<br>&nbsp;&nbsp;•&nbsp; <b>Reads</b> the FITS (.fit/.fits) and JPG files in the folders you add, to extract their headers and show previews. Scanning never changes your originals.<br>&nbsp;&nbsp;•&nbsp; <b>Writes</b> small rejection sidecar files (<i>.mrj</i>) next to frames you cull, and saves your scanned session to a local database and your preferences in your user application-data directory.<br>&nbsp;&nbsp;•&nbsp; <b>Organizes</b> files only when you ask — the Advanced Tools can move, rename, or send files to your system Trash. Deletions go to the Trash (recoverable), and every destructive action asks for confirmation first.<br><br>By choosing <b>Agree &amp; Continue</b> you consent to the internet and file access described above. You can revisit this summary any time on the project's documentation.")

    component Point: Row {
        id: point

        property string glyph: ""
        property string title: ""
        property string body: ""

        width: parent ? parent.width : 0
        spacing: Theme.spaceM

        GlyphIcon {
            id: icon
            width: 32
            height: 32
            name: point.glyph
            tint: Theme.accent
        }
        Column {
            width: point.width - icon.width - point.spacing
            spacing: 2
            SectionHeading {
                width: parent.width
                text: point.title
            }
            AppText {
                width: parent.width
                text: point.body
                soft: true
            }
        }
    }

    function showFull(on, reason) {
        if (!on) moreButton.forceActiveFocus(reason)
        privacy.showEverything = on
        page.contentY = 0
        page.ringShown = reason === Qt.TabFocusReason
        if (on) page.forceActiveFocus(reason)
    }

    focus: true
    Keys.onEscapePressed: function(event) {
        if (privacy.showEverything) privacy.showFull(false, Qt.TabFocusReason)
        else if (privacy.review)    privacy.closed()
        else                        event.accepted = false
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.background
    }

    ScrollPage {
        id: page
        property bool ringShown: false
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: footer.top
        activeFocusOnTab: privacy.showEverything
        contentHeight: Math.max(height, column.height + 2 * column.edge)
        T.ScrollBar.vertical: AppScrollBar {}

        Column {
            id: column
            readonly property int edge: privacy.tight ? Theme.spaceS : Theme.spaceL
            y: privacy.showEverything ? edge : Math.max(edge, Math.round((page.height - height) / 2))
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(680, page.width - 2 * Theme.spaceL)
            spacing: privacy.tight ? 10 : Theme.spaceL

            Column {
                width: parent.width
                spacing: Theme.spaceS
                SectionHeading {
                    width: parent.width
                    text: privacy.showEverything ? qsTr("The full privacy text")
                        : privacy.review ? qsTr("Your privacy")
                        : privacy.changed ? qsTr("The privacy page has changed") : qsTr("Before you begin")
                    font.pixelSize: Theme.textXl
                }
                AppText {
                    width: parent.width
                    visible: !privacy.showEverything && (!privacy.tight || privacy.changed)
                    text: privacy.changed
                          ? qsTr("New: Meridian can look on GitHub for a new version of itself. You are asked only this once.")
                          : qsTr("What Meridian does with your photos and your internet connection.")
                    soft: true
                }
            }

            Point {
                visible: !privacy.showEverything
                glyph: "photos"
                title: qsTr("Your photos stay on your computer")
                body: qsTr("Meridian never uploads them. There is no account, no advertising and no tracking.")
            }
            Point {
                visible: !privacy.showEverything
                glyph: "globe"
                title: qsTr("It looks a few things up online")
                body: qsTr("Where you are, the weather there, the paths of comets, and descriptions and pictures of objects. To do that it sends your rounded location, the dates of your photos and the names of objects. The answers are kept on your computer, and you can clear them or turn that off in Settings. Without internet, everything else still works.")
            }
            Point {
                visible: !privacy.showEverything
                glyph: "folder"
                title: qsTr("It uses the folders you choose")
                body: qsTr("And a Seestar telescope, when you connect one. Looking through your photos never changes them. Files move only when you ask, and deleted ones go to the Trash.")
            }

            Column {
                width: parent.width
                spacing: Theme.spaceS
                visible: !privacy.showEverything && !privacy.review
                Point {
                    glyph: "ready"
                    title: qsTr("Keep Meridian up to date?")
                    body: qsTr("Meridian can look on GitHub for a new version each time it opens. It always asks before it changes anything.")
                }
                RowLayout {
                    x: 32 + Theme.spaceM
                    width: parent.width - x
                    spacing: Theme.spaceS
                    Choice { objectName: "updatesAll"; text: qsTr("All updates"); tip: qsTr("Tells you about every new version, small repairs too."); checked: privacy.updates === "all"; onClicked: privacy.updates = "all" }
                    Choice { objectName: "updatesBig"; text: qsTr("Only big updates"); tip: qsTr("Tells you only about versions with new features, not about small repairs."); checked: privacy.updates === "big"; onClicked: privacy.updates = "big" }
                    Choice { objectName: "updatesOff"; text: qsTr("Don't check"); tip: qsTr("Never looks for a new version by itself. You can still look from the Help menu."); checked: privacy.updates === "off"; onClicked: privacy.updates = "off" }
                }
            }

            Text {
                width: parent.width
                visible: privacy.showEverything
                text: privacy.fullText
                color: Theme.text
                font.pixelSize: Theme.textM
                lineHeight: 1.35
                wrapMode: Text.WordWrap
                textFormat: Text.StyledText
            }
        }
    }

    Rectangle {
        id: footer
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.controlHeight + 2 * Theme.spaceM
        color: Theme.surface

        FocusRing {
            shown: page.activeFocus && page.ringShown
            anchors.margins: 0
            anchors.topMargin: -page.height
            anchors.bottomMargin: footer.height
            radius: 0
        }

        Rectangle {
            width: parent.width
            height: 1
            color: Theme.line
        }

        Item {
            anchors.centerIn: parent
            width: column.width
            height: Theme.controlHeight

            AppButton {
                id: moreButton
                anchors.left: parent.left
                anchors.leftMargin: -leftPadding
                focus: true
                quiet: true
                text: privacy.showEverything ? qsTr("Back to the short version") : qsTr("Read the full privacy text")
                tip: privacy.showEverything ? qsTr("Goes back to the summary and the buttons.") : qsTr("Shows everything Meridian looks up or sends, and what it keeps on this computer.")
                onClicked: privacy.showFull(!privacy.showEverything, visualFocus ? Qt.TabFocusReason : Qt.MouseFocusReason)
            }
            Row {
                anchors.right: parent.right
                spacing: Theme.spaceS

                AppButton {
                    visible: !privacy.review
                    text: qsTr("I Do Not Agree")
                    tip: qsTr("Meridian does not start. You can go back and change your mind.")
                    onClicked: privacy.declined()
                }
                AppButton {
                    visible: !privacy.review
                    primary: true
                    text: qsTr("Agree & Continue")
                    tip: qsTr("Starts Meridian. You can read this page again from the Help menu.")
                    onClicked: privacy.accepted()
                }
                AppButton {
                    visible: privacy.review
                    primary: true
                    text: qsTr("Done")
                    tip: qsTr("Closes this page. Keyboard: Escape.")
                    onClicked: privacy.closed()
                }
            }
        }
    }
}
