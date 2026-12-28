import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Meridian

Item {
    id: photos

    required property var shell

    readonly property var  gallery:  shell.gallery
    readonly property var  chosen:   shell.currentTarget !== "" && gallery.count > 0
                                     ? gallery.get(gallery.rowOf(shell.currentTarget)) : ({})
    readonly property bool hasChosen: chosen.targetName !== undefined
    readonly property bool lookedInVain: gallery.hasResult && scanner.directories.length > 0

    readonly property bool needsPlace: appSettings.objectOrder === "tonight" && !shell.hasLocation
    readonly property var orders: [
        { value: "newest",  label: qsTr("Newest first"),    tip: qsTr("The objects you photographed last come first.") },
        { value: "photos",  label: qsTr("Most photos"),     tip: qsTr("The objects with the most photos come first.") },
        { value: "space",   label: qsTr("Most disk space"), tip: qsTr("The objects whose photos take up the most space come first. JPEGs and combined pictures are not counted.") },
        { value: "tonight", label: qsTr("Best tonight"),    tip: qsTr("The objects that climb highest tonight come first.") },
        { value: "known",   label: qsTr("Best known"),      tip: qsTr("Famous objects come first, such as the Andromeda Galaxy.") },
        { value: "bright",  label: qsTr("Brightest"),       tip: qsTr("The objects that look brightest in the sky come first. A smaller magnitude is brighter.") }
    ]

    ObjectOrder {
        id: sorted
        objectName: "objectOrder"
        gallery: photos.gallery
        catalog: catalogService
        order: appSettings.objectOrder
        latitude: weatherService.latitude
        longitude: weatherService.longitude
        viewSectors: photos.shell.plan.viewSectors
        viewMinAltitude: photos.shell.plan.viewMinAlt
        viewFilterEnabled: photos.shell.plan.viewFilterEnabled
        onOrderChanged: { grid.currentIndex = -1; grid.positionViewAtBeginning() }
    }
    onVisibleChanged: if (visible) sorted.refresh()
    Timer {
        interval: 600000
        repeat: true
        running: photos.visible && appSettings.objectOrder === "tonight"
        onTriggered: sorted.refresh()
    }

    ScreenHeader {
        id: header
        anchors { left: parent.left; right: parent.right; top: parent.top }
        title: qsTr("Objects")
        subtitle: photos.gallery.count > 0
                  ? needsPlace ? qsTr("Set your location first to see what is best tonight.")
                  : (photos.gallery.count === 1 ? qsTr("%1 object") : qsTr("%1 objects")).arg(photos.gallery.count)
                  : qsTr("Everything you have photographed, by object")
        ComboBox {
            id: orderChoice
            objectName: "objectSort"
            readonly property int wanted: Math.max(0, photos.orders.findIndex(function(one) { return one.value === appSettings.objectOrder }))
            readonly property string tip: photos.orders[wanted].tip
            visible: photos.gallery.count > 1
            implicitWidth: 220
            Layout.fillWidth: true
            Layout.minimumWidth: 130
            Layout.maximumWidth: implicitWidth
            implicitHeight: 40
            model: photos.orders.map(function(one) { return one.label })
            displayText: qsTr("Sort: %1").arg(photos.orders[wanted].label)
            onWantedChanged: currentIndex = wanted
            onModelChanged: Qt.callLater(function() { orderChoice.currentIndex = orderChoice.wanted })
            Component.onCompleted: currentIndex = wanted
            Accessible.name: qsTr("Sort the objects")
            Accessible.description: tip
            onActivated: function(row) {
                appSettings.objectOrder = photos.orders[row].value
                if (photos.needsPlace) photos.shell.askLocation()
            }
        }
        AppButton {
            objectName: "lookForNew"
            visible: scanner.directories.length > 0
            enabled: !photos.shell.busy
            text: qsTr("Look for new")
            tip: enabled ? qsTr("Looks through your folders for photos that were added or removed.") : photos.shell.waitTip
            quiet: true
            onClicked: scanner.scanDirectories()
        }
        AppButton {
            visible: photos.gallery.count > 0
            enabled: !scanner.running
            text: qsTr("Add a folder")
            tip: enabled ? qsTr("Choose another folder with photos. Meridian reads them, and changes nothing.") : qsTr("Meridian is reading your photos. You can add a folder when it is finished.")
            onClicked: photos.shell.addFolder()
        }
    }

    ColumnLayout {
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom }
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.spaceL
            Layout.rightMargin: Theme.spaceL
            objectName: "seestarBar"
            Layout.bottomMargin: Theme.spaceM
            implicitHeight: 60
            visible: seestarService.hasMyWorks
            radius: Theme.radiusM
            color: Theme.surface
            border.color: Theme.line

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.spaceM
                anchors.rightMargin: Theme.spaceS
                spacing: Theme.spaceS
                GlyphIcon { name: "telescope"; tint: Theme.good }
                AppText {
                    Layout.fillWidth: true
                    text: qsTr("Your Seestar is connected.")
                    elide: Text.ElideRight
                    wrapMode: Text.NoWrap
                }
                AppButton {
                    text: qsTr("Show its photos")
                    tip: enabled ? qsTr("Reads the photos on the telescope and shows them here. Nothing on it is copied or changed.") : qsTr("Meridian is reading your photos.")
                    visible: scanner.directories.indexOf(seestarService.mountPath + "/MyWorks") < 0
                    enabled: !scanner.running
                    onClicked: { photos.shell.addSeestarFolder(); scanner.scanDirectories() }
                }
                AppButton {
                    text: qsTr("Copy and sort…")
                    tip: qsTr("Goes to the page that copies photos from the telescope to this computer.")
                    primary: true
                    onClicked: photos.shell.go("ready")
                }
            }
        }

        EmptyState {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: photos.gallery.count === 0
            glyph: "photos"
            title: scanner.running ? qsTr("Reading your photos…")
                 : photos.lookedInVain ? qsTr("No telescope photos found there")
                 : qsTr("Your photos will appear here")
            body: photos.lookedInVain && !scanner.running
                  ? qsTr("Meridian reads the FITS files that telescopes save, ending in .fit or .fits. Try a different folder, or the one your telescope's app saves to.")
                  : qsTr("Copy them from your telescope and sort them for stacking, or just show a folder you already have without changing anything in it.")
            note: seestarService.connected || photos.lookedInVain ? ""
                : qsTr("Have a Seestar? Connect it to this computer and Meridian will notice it.")
            AppButton {
                text: qsTr("Copy and sort photos")
                tip: qsTr("Goes to three short questions. Nothing is copied or moved until you press the button there.")
                primary: true
                onClicked: photos.shell.go("ready")
            }
            AppButton {
                text: qsTr("Just show a folder")
                tip: enabled ? qsTr("Choose a folder with photos. Meridian reads them, and changes nothing.") : qsTr("Meridian is reading your photos.")
                enabled: !scanner.running
                onClicked: photos.shell.addFolder()
            }
        }

        GridView {
            id: grid
            objectName: "photoGrid"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: Theme.spaceL - 8
            visible: photos.gallery.count > 0
            clip: true
            activeFocusOnTab: true
            boundsBehavior: Flickable.StopAtBounds
            topMargin: 4
            bottomMargin: Theme.spaceM
            readonly property int columns: Math.max(1, Math.floor((width - 12) / 270))
            cellWidth: Math.floor((width - 14) / columns)
            cellHeight: 262
            model: sorted
            currentIndex: -1
            ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }
            onActiveFocusChanged: if (activeFocus && currentIndex < 0) currentIndex = 0

            function choose(row, name) {
                currentIndex = row
                photos.shell.choosePhotosTarget(name)
            }
            Keys.onReturnPressed: if (currentItem) choose(currentIndex, currentItem.targetName)
            Keys.onEnterPressed:  if (currentItem) choose(currentIndex, currentItem.targetName)
            Keys.onSpacePressed:  if (currentItem) choose(currentIndex, currentItem.targetName)

            delegate: Item {
                id: cell
                required property int index
                required property string targetName
                required property int photoCount
                required property string totalTime
                required property string fact

                objectName: "photo-" + index
                property string tip: qsTr("Click to choose this object. Double-click to look at its photos. Photos marked as rejected are counted too.")
                Accessible.description: tip
                width: grid.cellWidth
                height: grid.cellHeight
                Accessible.role: Accessible.Button
                Accessible.name: targetName + ", " + qsTr("%1 photos").arg(photoCount)
                Accessible.onPressAction: grid.choose(index, targetName)

                AppCard {
                    anchors.fill: parent
                    anchors.margins: 8
                    selected: photos.shell.currentTarget === cell.targetName
                    hovered: mouse.containsMouse
                    focused: grid.activeFocus && cell.GridView.isCurrentItem

                    TargetThumbnail {
                        id: thumb
                        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 8 }
                        height: 140
                        name: cell.targetName
                    }
                    Column {
                        anchors { left: parent.left; right: parent.right; top: thumb.bottom; margins: 14; topMargin: 10 }
                        spacing: 2
                        Text {
                            width: parent.width
                            text: cell.targetName
                            textFormat: Text.PlainText
                            color: Theme.text
                            font.pixelSize: 17
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        AppText {
                            width: parent.width
                            text: (cell.photoCount === 1 ? qsTr("%1 photo") : qsTr("%1 photos")).arg(cell.photoCount)
                                  + (cell.totalTime !== "" ? ", " + qsTr("%1 in total").arg(cell.totalTime) : "")
                            font.pixelSize: Theme.textS
                            wrapMode: Text.NoWrap
                            elide: Text.ElideRight
                        }
                        AppText {
                            width: parent.width
                            text: cell.fact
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
                    onClicked: grid.choose(cell.index, cell.targetName)
                    onDoubleClicked: photos.shell.viewerManager.openTarget(cell.targetName, 0)
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 68
            visible: photos.gallery.count > 0 && photos.hasChosen
            color: Theme.surfaceHigh

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.spaceL
                anchors.rightMargin: Theme.spaceM
                spacing: Theme.spaceS
                SectionHeading {
                    Layout.fillWidth: true
                    text: photos.hasChosen ? photos.chosen.targetName : ""
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                }
                AppButton {
                    objectName: "automaticPicture"
                    visible: photos.hasChosen && libraryPictures.choices[photos.chosen.targetName] !== undefined
                    quiet: true
                    text: qsTr("Automatic picture")
                    tip: qsTr("Stop using the picture you picked for this object.\nMeridian picks one again.")
                    onClicked: libraryPictures.automatic(photos.chosen.targetName)
                }
                AppButton {
                    objectName: "lookAtPhotos"
                    text: qsTr("Look at the photos")
                    tip: qsTr("Opens the photos of this object one by one in the photo viewer.")
                    onClicked: photos.shell.viewerManager.openTarget(photos.shell.currentTarget, 0)
                }
                AppButton {
                    objectName: "makeOnePicture"
                    text: qsTr("Make one picture")
                    tip: qsTr("Goes to Make a picture with this object chosen. Nothing is combined yet.")
                    primary: true
                    onClicked: photos.shell.openCreate(photos.shell.currentTarget)
                }
            }
        }
    }
}
