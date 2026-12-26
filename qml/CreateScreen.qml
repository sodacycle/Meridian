import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Meridian

Item {
    id: create

    required property var shell

    readonly property var  gallery:  shell.gallery
    readonly property bool advanced: appSettings.advanced
    readonly property var  chosen:   shell.currentTarget !== "" && gallery.count > 0
                                     ? gallery.get(gallery.rowOf(shell.currentTarget)) : ({})
    readonly property bool hasChosen: chosen.targetName !== undefined
    readonly property int  usable: {
        shell.viewerManager.rejectedSet
        return hasChosen ? shell.viewerManager.usableCount(chosen.targetName) : 0
    }

    ScreenHeader {
        id: header
        anchors { left: parent.left; right: parent.right; top: parent.top }
        title: qsTr("Make a picture")
        subtitle: create.advanced ? qsTr("Every step of making a picture, with all its settings")
                                  : qsTr("Turn many photos of one object into a single, clearer picture")
    }

    EmptyState {
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom }
        visible: create.gallery.count === 0 && !stackingService.stacking
        glyph: "create"
        title: qsTr("First, bring in some photos")
        body: qsTr("A picture of the night sky is built from many photos of the same object. Bring yours in, then come back here.")
        AppButton {
            text: qsTr("Copy and sort photos")
            tip: qsTr("Goes to three short questions. Nothing is copied or moved until you press the button there.")
            primary: true
            onClicked: create.shell.go("ready")
        }
    }

    RowLayout {
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom }
        anchors.leftMargin: Theme.spaceL - 6
        visible: create.gallery.count > 0 || stackingService.stacking
        spacing: 0

        ListView {
            id: list
            objectName: "createList"
            Layout.fillHeight: true
            Layout.preferredWidth: Math.max(270, Math.min(400, create.width * 0.34))
            clip: true
            activeFocusOnTab: true
            boundsBehavior: Flickable.StopAtBounds
            bottomMargin: Theme.spaceM
            model: create.gallery
            currentIndex: -1
            ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }
            onActiveFocusChanged: if (activeFocus && currentIndex < 0) currentIndex = 0

            function choose(row, name) {
                currentIndex = row
                create.shell.currentTarget = name
            }
            Keys.onReturnPressed: if (currentItem) choose(currentIndex, currentItem.targetName)
            Keys.onEnterPressed:  if (currentItem) choose(currentIndex, currentItem.targetName)
            Keys.onSpacePressed:  if (currentItem) choose(currentIndex, currentItem.targetName)

            header: AppText {
                x: 6
                text: qsTr("1. Pick an object")
                bottomPadding: Theme.spaceS
                font.weight: Font.DemiBold
            }

            delegate: Item {
                id: cell
                required property int index
                required property string targetName
                required property int photoCount
                required property string totalTime

                objectName: "create-" + index
                property string tip: qsTr("Click to choose this object. The steps on the right are then about its photos.")
                Accessible.description: tip
                width: list.width - 14
                height: 84
                Accessible.role: Accessible.RadioButton
                Accessible.name: targetName + ", " + qsTr("%1 photos").arg(photoCount)
                Accessible.checked: card.selected
                Accessible.onPressAction: list.choose(index, targetName)

                AppCard {
                    id: card
                    anchors.fill: parent
                    anchors.margins: 6
                    selected: create.shell.currentTarget === cell.targetName
                    hovered: mouse.containsMouse
                    focused: list.activeFocus && cell.ListView.isCurrentItem

                    TargetThumbnail {
                        id: thumb
                        anchors { left: parent.left; top: parent.top; bottom: parent.bottom; margins: 7 }
                        width: 84
                        name: cell.targetName
                    }
                    Column {
                        anchors { left: thumb.right; right: parent.right; margins: 12; verticalCenter: parent.verticalCenter }
                        spacing: 2
                        Text {
                            width: parent.width
                            text: cell.targetName
                            textFormat: Text.PlainText
                            color: Theme.text
                            font.pixelSize: Theme.textM
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        AppText {
                            width: parent.width
                            text: (cell.photoCount === 1 ? qsTr("%1 photo") : qsTr("%1 photos")).arg(cell.photoCount)
                                  + (cell.totalTime !== "" ? ", " + cell.totalTime : "")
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
                    anchors.margins: 6
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: list.choose(cell.index, cell.targetName)
                }
            }
        }

        Flickable {
            id: page
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: steps.height + 2 * Theme.spaceL
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }

            Column {
                id: steps
                x: Theme.spaceL
                width: Math.min(620, page.width - 2 * Theme.spaceL)
                spacing: Theme.spaceM

                AppText {
                    text: qsTr("2. Combine its photos")
                    font.weight: Font.DemiBold
                }
                AppText {
                    width: parent.width
                    visible: !create.hasChosen
                    soft: true
                    text: qsTr("Pick an object on the left to begin.")
                }

                Column {
                    objectName: "createSteps"
                    width: parent.width
                    visible: create.hasChosen
                    spacing: Theme.spaceM

                    SectionHeading {
                        width: parent.width
                        font.pixelSize: 22
                        text: create.hasChosen ? create.chosen.targetName : ""
                    }
                    AppText {
                        width: parent.width
                        text: create.usable < 2
                              ? qsTr("This object needs at least two usable photos before they can be combined.")
                              : qsTr("%1 photos are ready. Meridian lines them up on the stars and averages them, so faint detail comes through and the grain fades. Your originals are not changed.").arg(create.usable)
                    }
                    AppText {
                        width: parent.width
                        visible: !create.advanced && create.usable >= 2
                        soft: true
                        text: qsTr("The next screen is already set up for these photos. Just press Combine the photos.")
                    }
                    AppButton {
                        objectName: "openStacking"
                        visible: !create.advanced
                        enabled: create.usable >= 2 && !stackingService.stacking
                        text: qsTr("Continue to combining")
                        tip: enabled ? qsTr("Opens Stacking, already set up for these photos. Combining starts when you press the button there.") : stackingService.stacking ? qsTr("Meridian is still combining other photos. Wait until that is finished, or stop it.") : qsTr("You need at least two photos that are not rejected.")
                        primary: true
                        onClicked: create.shell.viewerManager.openTarget(create.shell.currentTarget, 3)
                    }

                    SirilButton {
                        objectName: "createSiril"
                        offTip: stackingService.stacking ? qsTr("Meridian is still combining photos. Wait until that is finished, or stop it.") : qsTr("This object has no photos that can be used.")
                        enabled: sirilService.opening || (create.usable >= 1 && !stackingService.stacking)
                        quiet: true
                        photos: function() { return create.shell.viewerManager.usablePaths(create.chosen.targetName) }
                        target: create.hasChosen ? create.chosen.targetName : ""
                    }

                    Repeater {
                        model: create.advanced ? [
                            { section: 0, title: qsTr("View the frames"), button: qsTr("Open viewer"),
                              body: qsTr("Step through the frames, adjust the stretch, and reject or delete by hand."),
                              tip: qsTr("Opens the photos of this object one by one.") },
                            { section: 1, title: qsTr("File list"), button: qsTr("Open file list"),
                              body: qsTr("Every scanned file, with its rejected state."),
                              tip: qsTr("Shows only the files of this object in All files.") },
                            { section: 2, title: qsTr("Cull weak frames"), button: qsTr("Open culling"),
                              body: qsTr("Star count, brightness, FWHM, eccentricity and noise against a control image, with your own thresholds."),
                              tip: qsTr("Opens Check photos with these photos. FWHM says how sharp the stars are, eccentricity how round they are.") },
                            { section: 3, title: qsTr("Stack"), button: qsTr("Open stacking"),
                              body: qsTr("Alignment, average or sigma-clipped combine, output channels, calibration frames and mosaics."),
                              tip: qsTr("Opens Stacking with these photos. Nothing is combined until you press the button there.") }
                        ] : []

                        Rectangle {
                            required property var modelData
                            width: steps.width
                            height: stepRow.implicitHeight + 2 * Theme.spaceM
                            radius: Theme.radiusM
                            color: Theme.surface
                            border.color: Theme.line

                            RowLayout {
                                id: stepRow
                                anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: Theme.spaceM }
                                spacing: Theme.spaceM
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    AppText { Layout.fillWidth: true; text: modelData.title; font.weight: Font.DemiBold }
                                    AppText { Layout.fillWidth: true; text: modelData.body; soft: true; font.pixelSize: Theme.textS }
                                }
                                AppButton {
                                    text: modelData.button
                                    tip: modelData.tip
                                    onClicked: {
                                        if (modelData.section === 1) create.shell.openFiles(create.shell.currentTarget, "")
                                        else create.shell.viewerManager.openTarget(create.shell.currentTarget, modelData.section)
                                    }
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    objectName: "createProgress"
                    width: parent.width
                    height: progress.height + 2 * Theme.spaceM
                    visible: stackingService.stacking || stackingService.resultPath !== "" || stackingService.lastError !== ""
                    radius: Theme.radiusM
                    color: Theme.surface
                    border.color: stackingService.lastError !== "" && !stackingService.stopped ? Theme.problem : Theme.line

                    Column {
                        id: progress
                        anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.spaceM }
                        spacing: Theme.spaceS
                        AppText {
                            width: parent.width
                            text: stackingService.stacking
                                  ? qsTr("Combining: %1 %2 of %3", "%1 is the step, such as Aligning")
                                    .arg(stackingService.phase).arg(stackingService.progressDone).arg(stackingService.progressTotal)
                                  : stackingService.stopped ? qsTr("Stopped. No picture was made.")
                                  : stackingService.lastError !== "" ? qsTr("Combining did not finish: %1").arg(stackingService.lastError)
                                  : qsTr("Your picture is ready, made from %1 photos.").arg(stackingService.framesUsed)
                        }
                        AppButton {
                            objectName: "stopCombining"
                            visible: stackingService.stacking
                            text: qsTr("Stop")
                            tip: qsTr("Stops combining. No picture is made, and your photos stay as they are.")
                            onClicked: stackingService.cancel()
                        }
                        AppText {
                            objectName: "resultWarning"
                            width: parent.width
                            visible: stackingService.lastWarning !== "" && stackingService.resultPath !== "" && !stackingService.stacking
                            color: Theme.caution
                            text: stackingService.lastWarning
                        }
                        AppText {
                            width: parent.width
                            visible: stackingService.resultPath !== "" && !stackingService.stacking
                            soft: true
                            font.pixelSize: Theme.textS
                            text: stackingService.resultPath
                            wrapMode: Text.WrapAnywhere
                        }
                        AppButton {
                            objectName: "openPicture"
                            visible: stackingService.resultPath !== "" && !stackingService.stacking
                            text: qsTr("Open the picture")
                            tip: qsTr("Opens the finished picture in the photo viewer, where you can brighten it and save it.")
                            onClicked: create.shell.viewerManager.openFile(stackingService.resultPath)
                        }
                    }
                }
            }
        }
    }
}
