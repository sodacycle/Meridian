import QtQuick
import QtQuick.Templates as T
import Meridian

FocusScope {
    id: welcome

    signal finished(string choice)
    signal skipped()

    function choose(choice) {
        if (choice === "experienced")
            appSettings.advanced = true
        welcome.finished(choice)
        appSettings.welcomePending = false
    }

    function skip() {
        welcome.skipped()
        appSettings.welcomePending = false
    }

    focus: true
    Keys.onEscapePressed: skip()

    Rectangle {
        anchors.fill: parent
        color: Theme.background
    }

    ScrollPage {
        id: page
        anchors.fill: parent
        contentHeight: Math.max(height, column.height + 2 * Theme.spaceL)
        T.ScrollBar.vertical: AppScrollBar {}

        Column {
            id: column
            anchors.centerIn: parent
            width: Math.min(840, page.width - 2 * Theme.spaceL)
            spacing: Theme.spaceL

            Column {
                width: parent.width
                spacing: Theme.spaceS

                AppText {
                    width: parent.width
                    text: qsTr("Welcome to Meridian")
                    color: Theme.accentHigh
                }
                SectionHeading {
                    width: parent.width
                    text: qsTr("What do you have?")
                    font.pixelSize: Theme.textXl
                }
                AppText {
                    width: parent.width
                    text: qsTr("Pick the closest answer. Everything stays available whichever you choose.")
                    soft: true
                }
            }

            Grid {
                id: choices
                readonly property real cardWidth: (width - (columns - 1) * spacing) / columns
                readonly property real cardHeight: Math.max(telescope.implicitHeight, photos.implicitHeight,
                                                            nothing.implicitHeight, experienced.implicitHeight)
                width: parent.width
                columns: width < 560 ? 1 : 2
                spacing: Theme.spaceM

                ChoiceCard {
                    id: telescope
                    width: choices.cardWidth
                    height: choices.cardHeight
                    focus: true
                    glyph: "telescope"
                    text: qsTr("A smart telescope")
                    body: qsTr("Such as a Seestar. Copy its photos to this computer and get them sorted for stacking.")
                    tip: qsTr("Opens Copy and sort, set to the telescope. Nothing is copied until you press the button there.")
                    KeyNavigation.right: photos
                    KeyNavigation.down: choices.columns === 1 ? photos : nothing
                    onClicked: welcome.choose("telescope")
                }
                ChoiceCard {
                    id: photos
                    width: choices.cardWidth
                    height: choices.cardHeight
                    glyph: "photos"
                    text: qsTr("Photos on this computer")
                    body: qsTr("Show Meridian the folder they are in and get them sorted for stacking.")
                    tip: qsTr("Opens Copy and sort, set to this computer. Nothing is moved until you press the button there.")
                    KeyNavigation.left: telescope
                    KeyNavigation.down: choices.columns === 1 ? nothing : experienced
                    onClicked: welcome.choose("photos")
                }
                ChoiceCard {
                    id: nothing
                    width: choices.cardWidth
                    height: choices.cardHeight
                    glyph: "tonight"
                    text: qsTr("Nothing yet")
                    body: qsTr("No telescope needed. Find out what is up in the sky tonight, and when to look.")
                    tip: qsTr("Opens Best picks, a page with things worth looking at from where you are.")
                    KeyNavigation.right: experienced
                    KeyNavigation.up: choices.columns === 1 ? photos : telescope
                    KeyNavigation.down: choices.columns === 1 ? experienced : skipButton
                    onClicked: welcome.choose("nothing")
                }
                ChoiceCard {
                    id: experienced
                    width: choices.cardWidth
                    height: choices.cardHeight
                    glyph: "tools"
                    text: qsTr("I already do astrophotography")
                    body: qsTr("Start with every tool and number showing. You can turn this off in the menu.")
                    tip: qsTr("Turns on Advanced and opens Copy and sort.")
                    KeyNavigation.left: nothing
                    KeyNavigation.up: choices.columns === 1 ? nothing : photos
                    KeyNavigation.down: skipButton
                    onClicked: welcome.choose("experienced")
                }
            }

            AppButton {
                id: skipButton
                anchors.horizontalCenter: parent.horizontalCenter
                quiet: true
                text: qsTr("Skip for now")
                tip: qsTr("Goes straight to Meridian. Help brings this page back. Keyboard: Escape.")
                KeyNavigation.up: choices.columns === 1 ? experienced : nothing
                onClicked: welcome.skip()
            }
        }
    }
}
