import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Meridian

Item {
    id: tonight

    required property var shell
    property bool moving: false

    readonly property var  planner:  shell.plan
    readonly property var  chosen:   planner.selectedObj
    readonly property bool searching: locationService.searching
    property int weatherTick: 0

    readonly property string placeText: {
        if (!shell.hasLocation) return ""
        if (locationService.city !== "" && !appSettings.locationPinned) return locationService.city
        var lat = weatherService.latitude, lon = weatherService.longitude
        return Math.abs(lat).toFixed(1) + "° " + planner.sectorNames[lat < 0 ? 4 : 0] + ", "
             + Math.abs(lon).toFixed(1) + "° " + planner.sectorNames[lon < 0 ? 6 : 2]
    }

    readonly property string weatherText: {
        tonight.weatherTick
        var w = weatherService.weatherForDate(planner.currentNightDateStr)
        return w.valid && w.hasTemp ? qsTr("about %1% cloud, %2").arg(Math.round(w.avgCloud)).arg(planner.fmtTemp(w.nightTemp)) : ""
    }

    Connections {
        target: weatherService
        function onWeatherUpdated() { tonight.weatherTick++ }
    }

    readonly property var picks: moving ? movers : bestPicks
    readonly property bool otherMonth: !moving && !appSettings.advanced && planner.nightOffset > 0

    function wantPictures() {
        if (!visible || !shell.hasLocation) return
        var names = []
        for (var i = 0; i < picks.count; i++) names.push(picks.entryAt(i).name)
        if (names.length > 0) objectPictures.want(names)
    }
    onVisibleChanged: wantPictures()
    Component.onCompleted: wantPictures()

    Connections {
        target: tonight.picks
        function onPicksChanged() { tonight.wantPictures() }
    }

    MovingObjectsModel {
        id: movers
        active: tonight.moving && tonight.visible && tonight.shell.hasLocation
        latitude: weatherService.latitude
        longitude: weatherService.longitude
        nightOffset: tonight.planner.nightOffset
        faintest: appSettings.advanced ? 16 : 12
        viewSectors: tonight.planner.viewSectors
        viewMinAltitude: tonight.planner.viewMinAlt
        viewFilterEnabled: tonight.planner.viewFilterEnabled
    }

    TonightPicksModel {
        id: bestPicks
        catalog: window.objectCatalog
        latitude: weatherService.latitude
        longitude: weatherService.longitude
        nightOffset: tonight.planner.nightOffset
        viewSectors: tonight.planner.viewSectors
        viewMinAltitude: tonight.planner.viewMinAlt
        viewFilterEnabled: tonight.planner.viewFilterEnabled
    }

    Timer {
        interval: 600000
        repeat: true
        running: tonight.visible
        onTriggered: tonight.picks.refresh()
    }

    ScreenHeader {
        id: header
        anchors { left: parent.left; right: parent.right; top: parent.top }
        title: tonight.moving ? qsTr("Planets and comets") : qsTr("Best picks")
        subtitle: tonight.shell.hasLocation
                  ? (tonight.weatherText !== "" ? qsTr("Seen from %1, %2", "place, weather").arg(tonight.placeText).arg(tonight.weatherText)
                                                : qsTr("Seen from %1").arg(tonight.placeText))
                  : tonight.moving ? qsTr("The Moon, the planets and the comets that are up")
                                   : qsTr("Bright, easy things to look at from where you live")

        AppButton {
            visible: tonight.shell.hasLocation && tonight.width >= 720
            text: qsTr("Change location")
            tip: qsTr("Set another place. All times and heights are worked out for it.")
            quiet: true
            onClicked: tonight.shell.askLocation()
        }
        AppButton {
            objectName: "showAll"
            visible: tonight.shell.hasLocation
            text: qsTr("Show all")
            tip: qsTr("Goes to the full list of everything that is up, with search and filters.")
            onClicked: tonight.shell.go("all")
        }
        MonthPicker { objectName: "pickMonth"; visible: tonight.shell.hasLocation && !tonight.moving; plan: tonight.planner }
        NightPicker { objectName: "pickNight"; visible: tonight.shell.hasLocation && (tonight.moving || appSettings.advanced); plan: tonight.planner }
    }

    Item {
        id: body
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom }

        EmptyState {
            anchors.fill: parent
            visible: !tonight.shell.hasLocation
            glyph: "place"
            title: qsTr("Where are you looking from?")
            body: qsTr("The sky is different everywhere. Tell Meridian roughly where you are and it will show what is worth looking at.")
            note: tonight.searching ? qsTr("Looking for your location…")
                : locationService.failed
                  ? qsTr("Your location could not be found. You can enter it instead.") : ""
            AppButton {
                objectName: "findPlace"
                text: qsTr("Find my location")
                tip: enabled ? qsTr("Asks this computer where it is, or else looks it up from your internet connection. It takes a few seconds.") : qsTr("Meridian is looking up where you are.")
                primary: true
                enabled: !tonight.searching
                onClicked: tonight.shell.findLocation()
            }
            AppButton {
                text: qsTr("Enter it myself")
                tip: qsTr("Type the numbers of your town. Any map app shows them.")
                onClicked: tonight.shell.askLocation()
            }
        }

        EmptyState {
            anchors.fill: parent
            objectName: "picksEmpty"
            visible: tonight.shell.hasLocation && tonight.picks.count === 0
            glyph: "tonight"
            title: tonight.picks.getsDark ? (tonight.moving ? qsTr("None of them are up that night") : qsTr("No bright showpieces that night")) : qsTr("It does not get dark enough that night")
            body: tonight.picks.getsDark
                  ? tonight.moving ? qsTr("Try another night. The Moon and the planets move from week to week.") : qsTr("Nothing on the short list of bright, large objects climbs high enough. The full list has everything else that is up.")
                  : qsTr("The Sun does not set there that night. Try another date.")
            AppButton {
                text: qsTr("Show all objects")
                tip: qsTr("Goes to the full list of everything that is up, also small and faint things.")
                primary: true
                visible: tonight.picks.getsDark
                onClicked: tonight.shell.go("all")
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.spaceL - 8
            anchors.bottomMargin: 0
            visible: tonight.shell.hasLocation && tonight.picks.count > 0
            spacing: 0

            GridView {
                id: grid
                objectName: "picksGrid"
                readonly property bool sharesSpace: detail.shown && body.width >= 860
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: !detail.shown || sharesSpace
                clip: true
                activeFocusOnTab: true
                boundsBehavior: Flickable.StopAtBounds
                topMargin: 4
                bottomMargin: Theme.spaceM
                readonly property int columns: Math.max(1, Math.floor((width - 12) / 270))
                cellWidth: Math.floor((width - 14) / columns)
                cellHeight: 272
                model: tonight.picks
                currentIndex: -1
                ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }
                onActiveFocusChanged: if (activeFocus && currentIndex < 0) currentIndex = 0

                function choose(row) {
                    currentIndex = row
                    var pick = tonight.picks.entryAt(row), full = plannerService.objects.find(pick.name)
                    tonight.planner.choose(full.name !== "" ? full : pick)
                }
                Keys.onReturnPressed: if (currentIndex >= 0) choose(currentIndex)
                Keys.onEnterPressed:  if (currentIndex >= 0) choose(currentIndex)
                Keys.onSpacePressed:  if (currentIndex >= 0) choose(currentIndex)

                header: AppText {
                    width: grid.width - 24
                    leftPadding: 8
                    bottomPadding: Theme.spaceM
                    soft: true
                    text: (tonight.moving ? qsTr("Brightest first. Times are when each one stands highest while it is dark enough.")
                           : tonight.otherMonth ? qsTr("Best first. Times are for the middle of the month.")
                           : qsTr("Best first. Times are when each one stands highest."))
                          + (!tonight.moving || movers.showsComets ? ""
                             : " " + (movers.noComets ? qsTr("Comets appear once Meridian has been online.")
                                                      : qsTr("No comet is bright enough that night.")))
                          + (tonight.planner.viewFilterEnabled ? " " + qsTr("Only the directions in My view are used.") : "")
                }

                delegate: Item {
                    id: cell
                    required property int index
                    required property string catalogName
                    required property string title
                    required property string kind
                    required property string kindText
                    required property string constellation
                    required property string bestTime
                    required property string where

                    readonly property var picture: objectPictures.pictures[catalogName] || null

                    objectName: "pick-" + index
                    property string tip: qsTr("Click to read about it, see its path across the sky and add it to your plan.")
                    Accessible.description: tip
                    width: grid.cellWidth
                    height: grid.cellHeight
                    Accessible.role: Accessible.Button
                    Accessible.name: title + ", " + kindText + ", " + bestTime + ", " + where
                    Accessible.onPressAction: grid.choose(index)

                    AppCard {
                        anchors.fill: parent
                        anchors.margins: 8
                        selected: tonight.chosen !== null && tonight.chosen.name === cell.catalogName
                        hovered: mouse.containsMouse
                        focused: grid.activeFocus && cell.GridView.isCurrentItem

                        SkyGlyph {
                            id: art
                            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 8 }
                            height: 120
                            kind: cell.kind
                            seed: cell.catalogName
                        }
                        ObjectPicture { id: photo; anchors.fill: art; picture: cell.picture; crop: ["planet", "moon"].indexOf(cell.kind) < 0 }
                        Column {
                            anchors { left: parent.left; right: parent.right; top: art.bottom; margins: 14; topMargin: 12 }
                            spacing: 3
                            Text {
                                textFormat: Text.PlainText
                                width: parent.width
                                text: cell.title
                                color: Theme.text
                                font.pixelSize: 17
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }
                            AppText {
                                width: parent.width
                                text: cell.kindText
                                soft: true
                                font.pixelSize: Theme.textS
                                wrapMode: Text.NoWrap
                                elide: Text.ElideRight
                            }
                            AppText {
                                width: parent.width
                                topPadding: 5
                                text: cell.bestTime
                                font.pixelSize: Theme.textS
                                wrapMode: Text.NoWrap
                                elide: Text.ElideRight
                            }
                            AppText {
                                width: parent.width
                                text: cell.where.charAt(0).toUpperCase() + cell.where.slice(1)
                                soft: true
                                font.pixelSize: Theme.textS
                                wrapMode: Text.NoWrap
                                elide: Text.ElideRight
                            }
                        }
                    }
                    MouseArea {
                        id: mouse
                        anchors.fill: parent
                        anchors.margins: 8
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: grid.choose(cell.index)
                    }
                    PictureCredit {
                        x: 16
                        y: 16 + 120 - height
                        width: parent.width - 32
                        picture: cell.picture
                        visible: photo.ready && text !== ""
                        overlay: true
                    }
                }
            }

            ObjectDetail {
                id: detail
                objectName: "objectDetail"
                Layout.fillHeight: true
                Layout.fillWidth: shown && !grid.sharesSpace
                Layout.preferredWidth: grid.sharesSpace ? 360 : -1
                visible: shown
                planner: tonight.planner
                shell: tonight.shell
                onClosed: tonight.planner.selectedObj = null
            }
        }
    }
}
