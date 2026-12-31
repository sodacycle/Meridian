import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Meridian

Rectangle {
    id: help
    objectName: "helpPage"
    color: Theme.background

    property var shell

    readonly property var guided: {
        var places = shell.pages.filter(function(p) { return appSettings.advanced || !p.advanced || p.key === "stack" })
        var viewer = places.findIndex(function(p) { return p.key === "viewer" })
        places.splice(viewer + 1, 0, { key: "glow", label: appSettings.advanced ? qsTr("Light pollution by hand") : qsTr("Light pollution") })
        return places.concat([{ key: "settings", label: qsTr("Settings") }]).filter(function(p) { return shell.tips.has(p.key) })
    }

    readonly property color panel:   Theme.rail
    readonly property color card:    Theme.surfaceHigh
    readonly property color divider: Theme.line
    readonly property color primary: Theme.text
    readonly property color label:   Theme.textSoft
    readonly property color muted:   Theme.textSoft
    readonly property color accent:  Theme.accent
    readonly property color sel:     Theme.accentTint

    readonly property var topics: [
        {
            section: qsTr("Start here"),
            title: qsTr("What Meridian does"),
            body: qsTr("<p>Meridian copies the photos from your telescope, sorts them so they can be stacked, and helps you turn them into one clear picture. It also shows what is worth looking at tonight.</p><ul><li><b>Get Ready</b>: copy your photos and sort them.</li><li><b>My Photos</b>: everything you have photographed, by object.</li><li><b>Create</b>: combine many photos into one picture.</li><li><b>Tonight</b>: what is up in the sky.</li><li><b>Tools</b>: reports, and more in Advanced.</li></ul><p>Your photos stay on your computer. The internet is only used for weather, your location, comet orbits, descriptions and pictures from Wikipedia, and looking for new versions.</p>")
        },
        {
            section: qsTr("Start here"),
            title: qsTr("Copy and sort your photos"),
            body: qsTr("<p>Open <b>Get Ready</b>, answer three questions and press the button.</p><ul><li><b>Where are your photos?</b> On a Seestar plugged in with its USB cable, or already on this computer.</li><li><b>Where should they go?</b> Pick any place. Meridian makes a folder called MyWorks there, with one folder for each object.</li><li><b>What about the JPEGs?</b> Keep them in a separate folder called MyWorks JPEGs, with the same object folders inside, or do without them. Meridian remembers your answer.</li></ul><p>Nothing on the telescope is changed or deleted, and nothing on your computer is overwritten. If one folder holds several objects, each gets its own folder. Photos you already have are skipped, so you can do this after every night out. Each object folder ends up with a <b>lights</b> folder inside it, which is what Siril looks for. A list of every file that was moved is saved as meridian-sort-log.txt.</p><p>Photos are normally sorted after everything has been copied. To sort each one as soon as it arrives, turn on <b>Sort photos while they are copied from a Seestar</b> in <b>Settings</b>.</p>")
        },
        {
            section: qsTr("Start here"),
            title: qsTr("Copying by itself"),
            body: qsTr("<p>Turn on <b>Copy new photos by themselves while a Seestar is connected</b> in <b>Settings</b>, and Meridian looks for new photos every two minutes while the telescope is plugged in.</p><ul><li>New photos are copied and sorted.</li><li>JPEGs go into MyWorks JPEGs. If you chose <b>I don't need them</b> on <b>Copy and sort</b>, they are not copied. If you still have some on this computer, a line at the bottom of the window offers to move them to the Trash. Nothing is moved until you say yes.</li><li>A photo that is still being saved is left for the next round.</li><li>Nothing on the telescope is changed or deleted.</li><li><b>Stop</b> pauses it until you connect the telescope again.</li></ul>")
        },
        {
            section: qsTr("Start here"),
            title: qsTr("Stacking in Siril"),
            body: qsTr("<p>After sorting, your photos are ready for Siril's Seestar script.</p><ul><li>Open Siril and press the house button.</li><li>Choose the folder of one object, the one that has <b>lights</b> inside it.</li><li>Open the <b>Scripts</b> menu and pick the Seestar script.</li></ul><p>You can also let Meridian do it: open <b>Create</b>, pick the object and press the button.</p>")
        },
        {
            section: qsTr("Start here"),
            title: qsTr("Finding your way around"),
            body: qsTr("<p>The menu on the left is always there. Click a heading to open it and its pages appear below it. The two arrows at the top go back and forward.</p><ul><li>Ctrl+1 to Ctrl+5 open the five headings.</li><li>Ctrl+P lists every object that is up tonight.</li><li><b>Advanced</b>, at the bottom of the menu, adds more pages and more numbers. Turn it off to hide them again. Nothing is lost.</li><li><b>View ▸ Open This Page in Its Own Window</b> is handy with two screens.</li></ul>")
        },
        {
            section: qsTr("Start here"),
            title: qsTr("Guides"),
            guides: true,
            body: qsTr("<p>Every page has a guide that leads you through it one step at a time. It marks the button each step is about, and moves on when you have done the step. It never covers the page and never does anything for you.</p><ul><li><b>Show me how</b> starts it the first time you open a page. <b>Not now</b> puts it away.</li><li><b>Guide</b>, at the top of a page, opens it again where you left it.</li><li><b>Escape</b> closes it.</li><li><b>Turn off guides</b> stops them from appearing by themselves.</li><li><b>Show guides again</b>, at the top of this page, starts all of them afresh.</li></ul><p>Rest the mouse on anything to see what it does. You can turn that off in Settings.</p><p>Choose one here to start it. A tick means that you have finished it.</p>")
        },
        {
            section: qsTr("Start here"),
            title: qsTr("Folders"),
            body: qsTr("<p><b>Get Ready ▸ Folders</b> is the list of places Meridian looks for photos. Folders inside them are included, and photos are only read.</p><ul><li><b>Look for new</b> reads new and changed files only, so it is quick.</li><li><b>Remove from list</b> does not delete anything.</li><li>You can stop a long read. What was found is kept.</li></ul>")
        },
        {
            section: qsTr("Start here"),
            title: qsTr("Stopping"),
            body: qsTr("<p>Whatever takes a while shows a <b>Stop</b> button, on its own page or at the bottom of the window. <b>Ctrl+.</b> stops everything at once.</p><ul><li>Your photos stay safe, and no half-finished file is left behind.</li><li>What was already copied, sorted, read or measured is kept, so you can carry on later.</li><li>A picture that was being combined or saved is not kept.</li></ul>")
        },
        {
            section: qsTr("Start here"),
            title: qsTr("Settings"),
            body: qsTr("<p><b>Settings</b> is at the bottom of the menu. Changes are kept when you press Save.</p><ul><li>The language, and which clock times are shown in. Pick a time zone if you plan for a place far away.</li><li>Show advanced tools, or use your desktop's own colours.</li><li>Open photos inside Meridian or each in its own window.</li><li>Ask before rejecting or deleting a photo.</li><li>The photos folder, and whether to open Copy and sort when a Seestar is connected.</li><li>Sort photos while they are copied from a Seestar.</li><li>What was looked up on the internet: how much space it takes, a button to clear it, and a switch to keep nothing.</li><li>Which pictures Best picks shows.</li><li>How far the brightness controls go, and how strict the photo check is.</li></ul>")
        },
        {
            section: qsTr("Start here"),
            title: qsTr("Updates"),
            body: qsTr("<p>Each time it opens, Meridian looks on GitHub for a new version. It always asks before it changes anything.</p><ul><li><b>Update now</b> gets the new version, checks that it starts on your computer, and then puts it in place of the old one. Your settings and photos stay as they are.</li><li><b>Later</b> asks again the next time you open Meridian. <b>Skip this version</b> waits for the one after it.</li><li>Meridian is never updated while it is busy with your photos. The update waits until everything is finished.</li><li><b>Settings ▸ Updates</b> lets you hear only about big updates, or turns this off. <b>Check now</b> always works.</li></ul><p>If this copy of Meridian cannot replace itself, the download page opens instead.</p><p>Until the new version has started, the old one is kept in the same folder, with <b>.previous</b> at the end of its name. If the new version does not open, delete it and take that ending off the old one.</p>")
                  + qsTr("<p>On Windows it works a little differently. When you press <b>Restart now</b>, Meridian closes, installs the new version and opens again. No old version is kept.</p>")
        },
        {
            section: qsTr("My Photos"),
            title: qsTr("Looking at photos"),
            body: qsTr("<p><b>Sort</b> at the top of Objects chooses which objects come first: the newest, those with the most photos or the most disk space, the best ones tonight, the best known or the brightest.</p>")
                  + qsTr("<p>Pick an object and press <b>Look at the photos</b>. The controls only change how a photo looks on screen. The file is never changed.</p><ul><li>The left and right arrow keys step through the photos.</li><li><b>Reject</b> marks a weak photo so it is left out of the picture. <b>Move rejected</b> puts marked photos in a folder called rejected.</li><li>Advanced adds <b>Stretch</b> (lower shows fainter detail), <b>Clip</b> (how much of the brightest and darkest parts is cut), <b>Denoise</b> and <b>Gamma</b>.</li></ul>")
        },
        {
            section: qsTr("My Photos"),
            title: qsTr("Calendar"),
            body: qsTr("<p>Shows what you photographed each night, with the weather and the Moon. Switch between a month, a week and three days. Click a name to list its files. Photos taken after midnight belong to the evening before.</p>")
        },
        {
            section: qsTr("My Photos"),
            title: qsTr("Light curves"),
            body: qsTr("<p>Shows how the brightness of a star changed while your Seestar measured it. The page is in the menu once you have measurements. In Advanced it is always there.</p><ul><li><b>To measure a star</b>, open <b>Stargazing</b> in the Seestar app, choose <b>Photometry</b>, pick a star and press <b>Start Logging</b>. Let it run for an hour or more. <b>Copy and sort</b> then brings the measurements with your photos.</li><li><b>Brighter is up.</b> The numbers are magnitudes: the smaller the number, the brighter the star.</li><li><b>Open circles</b> are less reliable. Rest the mouse on one to see why.</li><li><b>The sentence under the graph</b> says what changed. No clear change means that the differences are not larger than the measuring error.</li><li><b>Advanced</b> adds a table, how far the star moved on the photos, error bars and averages, and saving as a picture, for a spreadsheet or for VStar.</li></ul><p>Clouds, haze and the comparison stars can look like a change too, also from one night to the next. Measure the star again before you rely on it. Meridian only reads the measurements and never changes them.</p>")
        },
        {
            section: qsTr("My Photos"),
            title: qsTr("All files, Totals, Calibration and Sky paths"),
            body: qsTr("<p>These pages are in Advanced.</p><ul><li><b>All files</b>: every photo with the details stored in it. Click a heading to sort, click a photo to open it.</li><li><b>Totals</b>: time spent on each object, and how many objects you have from each catalog.</li><li><b>Calibration frames</b>: the darks, flats and bias frames you have, by camera, exposure and temperature.</li><li><b>Sky paths</b>: how the objects you photographed cross your sky.</li></ul>")
        },
        {
            section: qsTr("Create"),
            title: qsTr("Making a picture"),
            body: qsTr("<p>Pick an object, press <b>Continue to combining</b>, then <b>Combine the photos</b>. Meridian lines the photos up on their stars and averages them, so faint detail comes through.</p><ul><li><b>Sigma-clipped average</b> also removes satellite and aeroplane trails. It needs 4 photos or more.</li><li><b>Output</b> is colour when your camera takes colour photos.</li><li><b>Calibration frames</b> are found by themselves in folders beside your photos. A Seestar does not need them.</li></ul><p>The result is a new FITS file. It looks dark in other programs until it is stretched there.</p>")
        },
        {
            section: qsTr("Create"),
            title: qsTr("Flip through"),
            body: qsTr("<p>Plays the photos of one object one after another. Your eye quickly catches clouds, trails and blurry stars.</p><ul><li>Space starts and stops, the arrow keys go one photo back or forward.</li><li>X marks a photo as rejected, or keeps it again.</li><li>Advanced also lets you pick a single night.</li></ul>")
        },
        {
            section: qsTr("Create"),
            title: qsTr("More ways to combine"),
            body: qsTr("<p>These choices are in Advanced.</p><ul><li><b>Drizzle</b> makes a larger picture with finer detail. Use it with 30 or more photos.</li><li><b>Calibration masters</b>: Median copes better with a few bad calibration frames.</li><li><b>Mosaics</b>: blend the seams, even out the sky background, and place photos that share no stars by where the telescope pointed.</li><li><b>Combine with Siril instead</b> lets the free program Siril do the work and brings the finished picture back.</li></ul>")
        },
        {
            section: qsTr("Create"),
            title: qsTr("Finishing and saving"),
            body: qsTr("<p>A combined picture still looks pale and hazy. Open it and press <b>Finish the picture</b>: Meridian removes light pollution and green tint, then brightens the picture so faint detail shows.</p><ul><li><b>Remove light pollution</b> is then on <b>Automatic</b>, and the line below it says what Meridian chose. <b>Gentle</b> removes a wide, even glow. <b>Strong</b> also removes coloured corners and patches. <b>Off</b> leaves the glow in the picture.</li><li><b>Trim the edges</b> cuts off the black, ragged border.</li><li>Advanced shows a slider for each step.</li><li><b>Save as a picture…</b> keeps it as you see it. JPEG is best for sharing, PNG loses nothing, TIFF is for photo editors.</li><li><b>Save for Siril</b> makes a new FITS file with the glow removed, for more work in Siril.</li><li>The original file is never changed.</li></ul>")
        },
        {
            section: qsTr("Create"),
            title: qsTr("Removing light pollution"),
            guide: "glow",
            body: qsTr("<p>Lamps, towns and the Moon make the sky brighter. In a picture this shows as a glow, often stronger on one side or coloured in a corner. Meridian measures the empty sky between the objects, works out the glow from it and takes it away. You find this on the left in the Photo viewer.</p><ul><li><b>Automatic</b> looks at the picture and chooses Gentle or Strong. The line below says which, and why.</li><li><b>Gentle</b> removes a wide, even glow. It is best when a nebula or a large galaxy fills most of the picture.</li><li><b>Strong</b> also removes coloured corners and patches. It is best when there is plenty of empty sky. It can take faint nebula away.</li><li><b>Before / after</b> shows the picture with the glow still in it, for as long as you hold it.</li></ul>")
                  + qsTr("<p><b>Why does a picture full of nebula stay on Gentle?</b> It has hardly any empty sky to measure. Faint nebula then looks just like glow, and Strong would take it away. Gentle may leave a little glow, but it keeps your nebula.</p>")
                  + qsTr("<p><b>Light pollution tools</b>, in Advanced, let you do it by hand:</p><ul><li><b>Glow only</b> shows what is taken away. If you can see your object in it, too much is removed.</li><li><b>Show measuring points</b> marks where the sky is measured. You can add, move and remove points.</li><li><b>Protect an area</b> keeps something out of the measuring.</li><li><b>Shape of the glow</b> and the sliders set how closely the glow is followed.</li><li><b>Copy settings</b> takes your settings to another picture. <b>Back to automatic</b> clears them.</li></ul>")
                  + qsTr("<p><b>Save for Siril</b> puts a new FITS file beside the original, with <b>_no-glow</b> at the end of its name. The original is never changed. All of this works on FITS files only, not on JPEGs.</p>")
        },
        {
            section: qsTr("Create"),
            title: qsTr("Best photos and comets"),
            body: qsTr("<p>Not every photo is equally good. <b>Let the best photos count more</b> gives sharp, clear photos a bigger say. You can also leave out the weakest ones.</p><p>A comet moves between the stars, so it blurs in an ordinary picture. Turn on <b>This is a comet</b>, press <b>Mark the comet…</b> and click its bright head in an early and a late photo. Meridian follows it from there. The stars become short lines.</p>")
        },
        {
            section: qsTr("Create"),
            title: qsTr("Opening photos in Siril"),
            body: qsTr("<p><b>Open in Siril</b> starts Siril with your photos already open. If Meridian cannot find Siril, it asks once where it is and remembers.</p><ul><li>One photo is opened where it is.</li><li>Several photos are copied first, so Siril cannot change your originals. The copies are in a folder called process, next to your photos. Delete them when you are done.</li></ul>")
        },
        {
            section: qsTr("Create"),
            title: qsTr("Check photos"),
            body: qsTr("<p>Finds weak photos by comparing them with a good one. Choose a good photo or let Meridian recommend one, then each of the others is marked as good, borderline or rejected.</p><ul><li>It looks at the number of stars, their brightness, sharpness (FWHM) and roundness (eccentricity), and at the noise.</li><li>Conservative, Balanced and Aggressive set how strict it is. Custom lets you set each limit.</li><li>You can change any answer before it is applied.</li><li>In a mosaic, each photo is compared with others of the same part of the sky, and none of its parts is left empty.</li><li>You can stop at any time. What was measured is remembered.</li></ul>")
        },
        {
            section: qsTr("Create"),
            title: qsTr("Mosaics"),
            body: qsTr("<p>When your photos cover several neighbouring parts of the sky, Meridian offers to join them into one wide picture or to use only the photos near the open one.</p><ul><li>Every photo gets its own place on the sky, found from its stars, so it does not matter how the telescope moved.</li><li>The sky background is matched, and the seams are blended.</li><li>A photo whose stars match no others is placed by where the telescope pointed, or left out, and Meridian says so.</li></ul>")
        },
        {
            section: qsTr("Tonight"),
            title: qsTr("Best picks and All objects"),
            body: qsTr("<p><b>Best picks</b> is a short list of bright, large objects that suit where you live, month by month. In Advanced you can also go night by night. <b>All objects</b> is every one of the 13,000 and more in the catalog that is up that night.</p><ul><li>Search by name, or show only galaxies, nebulae or star clusters.</li><li>Click a heading to sort. The brightest are first to begin with.</li><li>Click an object to read about it and see how long to photograph it.</li><li>The arrows at the top right change the month on Best picks and the night on the other pages, up to a year ahead.</li></ul>")
        },
        {
            section: qsTr("Tonight"),
            title: qsTr("Pictures on Best picks"),
            body: qsTr("<p>If you have already combined photos of an object, Best picks shows your own picture. Otherwise it shows one from Wikipedia, with the name of its maker.</p><p>In <b>Settings</b> you can choose <b>Always Wikipedia</b> or <b>Drawings only</b> instead. With Drawings only, no pictures are fetched from the internet.</p>")
        },
        {
            section: qsTr("Tonight"),
            title: qsTr("Planets and comets"),
            body: qsTr("<p>This page lists the Moon, the planets and the brighter comets that are up that night, with the best time and the direction to look.</p><ul><li>The Moon and the planets are worked out on your computer, so they also work without internet.</li><li>Comets need a list of their orbits, which Meridian fetches every few days. Without internet it uses the last list it kept.</li><li>How bright a comet will be is an estimate. Comets often surprise.</li></ul>")
        },
        {
            section: qsTr("Tonight"),
            title: qsTr("Without internet"),
            body: qsTr("<p>Meridian keeps the weather, descriptions, pictures and comet orbits it has looked up, so what you have seen before still works without internet. Old weather is replaced as soon as you are online again.</p><p><b>Settings ▸ From the internet</b> shows how much space this takes. <b>Clear</b> deletes it, and turning the switch off keeps nothing at all. Your own photos and stacks are never touched.</p>")
        },
        {
            section: qsTr("Tonight"),
            title: qsTr("Planning ahead"),
            body: qsTr("<p><b>Add to plan</b> puts an object on the night you have chosen. <b>Plan ahead</b> shows the whole calendar with weather and the Moon.</p><p>The list under the calendar shows the chosen night. Every object there has a start and an end that you can set to the minute, always between sunset and sunrise at your place.</p>")
        },
        {
            section: qsTr("Tonight"),
            title: qsTr("Changing a planned time"),
            body: qsTr("<p>In the list under the calendar, type a time or use the − and + buttons. The up and down keys change it by a minute, Page Up and Page Down by 15.</p><p>In <b>3 days</b> you can also drag a planned time to move it, or drag one of its ends. Times that overlap get a red outline. To remove one, click its × or right-click it and choose <b>Remove this time</b>.</p>")
        },
        {
            section: qsTr("Tonight"),
            title: qsTr("My view and Sky map"),
            body: qsTr("<p>These pages are in Advanced.</p><ul><li><b>My view</b>: turn off the directions blocked by trees or buildings, set how low you can see, and see how dark your sky is on the Bortle scale. Meridian estimates it from a satellite picture of the lights around you, and you can correct it.</li><li><b>Sky map</b>: the whole sky above you. Drag to look around, scroll to zoom, click an object to choose it.</li></ul>")
        },
        {
            section: qsTr("Tools"),
            title: qsTr("Reports"),
            body: qsTr("<p>Save a printable report, or spreadsheets (CSV) of your objects or of every photo.</p>")
        },
        {
            section: qsTr("Tools"),
            title: qsTr("File tools and Activity log"),
            body: qsTr("<p>In Advanced. Each tool does one job on every folder in your list.</p><ul><li><b>Siril Prep</b>: makes lights, darks, flats and biases folders.</li><li><b>Organize stacked files</b>: moves finished stacks into a Stacked folder.</li><li><b>Find JPEGs</b>: lists them, and can move them to the Trash.</li><li><b>Remove empty folders</b>: tidies up afterwards.</li></ul><p>The Activity log lists what was done.</p>")
        }
    ]

    property int currentIndex: 0
    readonly property var current: (currentIndex >= 0 && currentIndex < topics.length) ? topics[currentIndex] : null

    function matches(topic, q) {
        if (q === "") return true
        var s = q.toLowerCase()
        return topic.title.toLowerCase().indexOf(s) !== -1
            || topic.section.toLowerCase().indexOf(s) !== -1
            || topic.body.toLowerCase().indexOf(s) !== -1
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // Content pane (left), like a Wikipedia article.
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 100
            color: help.panel

            ScrollView {
                anchors.fill: parent
                clip: true
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                Column {
                    width: help.width - sidebar.width - 48
                    x: 24; y: 24
                    spacing: 12

                    Text {
                        textFormat: Text.PlainText
                        width: parent.width
                        text: help.current ? help.current.title : ""
                        color: help.primary; font.pixelSize: 26; font.bold: true
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        textFormat: Text.PlainText
                        text: help.current ? help.current.section : ""
                        color: help.accent; font.pixelSize: 13; font.bold: true
                    }
                    Rectangle { width: parent.width; height: 1; color: help.divider }
                    Text {
                        width: parent.width
                        text: help.current ? help.current.body : ""
                        textFormat: Text.RichText
                        color: help.label; font.pixelSize: 14
                        wrapMode: Text.WordWrap
                        lineHeight: 1.25
                        onLinkActivated: function(link) { Qt.openUrlExternally(link) }
                    }
                    AppButton {
                        objectName: "helpShowMe"
                        visible: help.current !== null && help.current.guide !== undefined
                        text: qsTr("Show me")
                        tip: qsTr("Opens the Photo viewer with a guide that shows you how, one step at a time.")
                        onClicked: help.shell.startGuide(help.current.guide)
                    }
                    Repeater {
                        model: help.current && help.current.guides === true ? help.guided : []
                        Rectangle {
                            id: guideRow
                            required property var modelData
                            readonly property bool finished: appSettings.tipsSeen.indexOf("done-" + modelData.key) >= 0
                            width: parent.width
                            height: Math.max(guideText.implicitHeight, guideStart.implicitHeight) + 20
                            radius: Theme.radiusS
                            color: help.card
                            Text {
                                textFormat: Text.PlainText
                                id: guideTick
                                objectName: "guideTick-" + guideRow.modelData.key
                                anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter }
                                width: 18
                                text: guideRow.finished ? "\u2713" : ""
                                property string tip: guideRow.finished ? qsTr("You have finished this guide.") : ""
                                Accessible.description: tip
                                color: help.accent
                                font.pixelSize: 16
                                font.bold: true
                            }
                            Column {
                                id: guideText
                                anchors { left: guideTick.right; right: guideStart.left; margins: 8; verticalCenter: parent.verticalCenter }
                                spacing: 2
                                Text {
                                    textFormat: Text.PlainText
                                    width: parent.width
                                    text: guideRow.modelData.label
                                    color: help.primary
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.WordWrap
                                }
                                Text {
                                    textFormat: Text.PlainText
                                    width: parent.width
                                    visible: text !== ""
                                    text: help.shell.tips.goalOf(guideRow.modelData.key)
                                    color: help.label
                                    font.pixelSize: 13
                                    wrapMode: Text.WordWrap
                                }
                            }
                            AppButton {
                                id: guideStart
                                objectName: "startGuide-" + guideRow.modelData.key
                                anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                                text: qsTr("Start")
                                Accessible.name: guideRow.modelData.label + ": " + text
                                tip: qsTr("Opens the page with its guide. If you left it halfway, it goes on from there.")
                                Accessible.description: guideRow.finished ? qsTr("Finished") + ". " + tip : tip
                                onClicked: help.shell.startGuide(guideRow.modelData.key)
                            }
                        }
                    }
                    Item { width: 1; height: 24 }
                }
            }
        }

        Rectangle { Layout.fillHeight: true; width: 1; color: help.divider }

        // Topic list (right).
        Rectangle {
            id: sidebar
            Layout.fillHeight: true
            Layout.preferredWidth: Math.min(280, help.width * 0.42)
            Layout.maximumWidth: Layout.preferredWidth
            color: Theme.surface

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 10

                Text { text: qsTr("Help Topics"); color: help.primary; font.pixelSize: 15; font.bold: true }

                TextField {
                    id: search
                    Layout.fillWidth: true
                    implicitHeight: 36
                    leftPadding: 10
                    placeholderText: qsTr("Search help…")
                    property string tip: qsTr("Shows only the topics with this word in them.")
                    Accessible.description: tip
                    color: help.primary
                    font.pixelSize: 13
                    background: Rectangle {
                        color: Theme.background; radius: 4
                        border.color: search.activeFocus ? help.accent : help.divider; border.width: 1
                    }
                }

                ListView {
                    id: topicList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: help.topics
                    currentIndex: help.currentIndex

                    section.property: "section"
                    section.criteria: ViewSection.FullString
                    section.delegate: Text {
                        textFormat: Text.PlainText
                        width: topicList.width
                        text: section
                        color: help.muted; font.pixelSize: 12; font.bold: true
                        topPadding: 10; bottomPadding: 4
                    }

                    delegate: ItemDelegate {
                        required property int index
                        required property var modelData
                        width: topicList.width
                        height: visible ? Math.max(34, topicTitle.implicitHeight + 14) : 0
                        visible: help.matches(modelData, search.text)
                        highlighted: index === help.currentIndex
                        property string tip: qsTr("Shows this topic on the left.")
                        Accessible.description: tip
                        onClicked: help.currentIndex = index

                        background: Rectangle {
                            color: parent.highlighted ? help.sel
                                 : (parent.hovered ? Theme.surfaceHigh : "transparent")
                            radius: 4
                        }
                        contentItem: Text {
                            textFormat: Text.PlainText
                            id: topicTitle
                            text: modelData.title
                            color: help.primary; font.pixelSize: 13
                            verticalAlignment: Text.AlignVCenter
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }
    }
}
