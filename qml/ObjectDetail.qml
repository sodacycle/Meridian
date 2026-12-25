import QtQuick
import QtQuick.Controls
import Meridian

Rectangle {
    id: detail

    required property var planner
    required property var shell
    readonly property var  object: planner.selectedObj
    readonly property bool shown:  object !== null
    readonly property var  info:   planner.wikiData
    readonly property var  hours:  planner.recommendedSessionHours(object ? object.type : "")
    readonly property real spent:  {
        gallery.count
        return object ? planner.secondsOf(object.name) : 0
    }
    readonly property var    picture: object ? objectPictures.pictures[object.name] || null : null
    readonly property string chosenName: object ? object.name : ""
    readonly property bool   moving: object !== null && ["Planet", "Moon", "Comet"].indexOf(object.type) >= 0
    onChosenNameChanged: if (chosenName !== "") objectPictures.want([chosenName])
    readonly property var gallery: shell.gallery

    readonly property var facts: !object ? [] : [
        { label: qsTr("Magnitude"),   value: planner.fmtMag(object.mag) },
        { label: qsTr("Size"),        value: planner.fmtSize(object.sizeArcmin) },
        { label: qsTr("Highest"),     value: object.bestMs > 0 ? planner.fmtAlt(object.peakAlt) : "—" },
        { label: qsTr("Highest at"),  value: planner.fmtTime(object.bestMs) + planner.clockSuffix() },
        { label: qsTr("Up for"),      value: planner.fmtWindow(object.allNight, object.windowH) },
        { label: qsTr("Visible"),     value: planner.fmtVisible(object.allNight, object.fromMs, object.untilMs) + planner.clockSuffix() },
        { label: qsTr("Best window"), value: planner.recommendedWindow(object.fromMs, object.bestMs, object.untilMs) },
        { label: qsTr("RA and Dec"),  value: planner.fmtRA(object.raHours) + ", " + planner.fmtDec(object.decDeg) }
    ]

    signal closed()

    TonightPicksModel { id: names }

    color: Theme.surface

    Flickable {
        id: page
        anchors { left: parent.left; right: parent.right; top: parent.top; bottom: buttons.top; bottomMargin: Theme.spaceS }
        contentWidth: width
        contentHeight: content.height + 2 * Theme.spaceL
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }

        Column {
            id: content
            x: Theme.spaceL
            y: Theme.spaceL
            width: Math.min(page.width - 2 * Theme.spaceL, 640)
            spacing: Theme.spaceM

            Item {
                width: parent.width
                height: 170
                SkyGlyph {
                    anchors.fill: parent
                    visible: !photo.ready
                    kind: detail.object ? names.kindFor(detail.object.type) : ""
                    seed: detail.object ? detail.object.name : ""
                }
                ObjectPicture { id: photo; anchors.fill: parent; picture: detail.picture }
            }
            PictureCredit {
                width: parent.width
                visible: photo.ready && text !== ""
                picture: detail.picture
            }

            Column {
                width: parent.width
                spacing: 4
                SectionHeading {
                    width: parent.width
                    font.pixelSize: 22
                    text: detail.object ? names.titleFor(detail.object.name, detail.object.commonName) : ""
                }
                AppText {
                    width: parent.width
                    soft: true
                    text: {
                        if (!detail.object) return ""
                        var kind = appSettings.advanced ? names.typeText(detail.object.type) : names.kindTextFor(detail.object.type)
                        return detail.object.constellation === "" ? kind
                             : qsTr("%1 in %2", "kind of object, constellation").arg(kind).arg(wikiService.fullConstellation(detail.object.constellation))
                    }
                }
                AppText {
                    width: parent.width
                    soft: true
                    font.pixelSize: Theme.textS
                    visible: !detail.moving
                    text: detail.object ? qsTr("Catalog name %1").arg(detail.object.name) : ""
                }
            }

            Column {
                width: parent.width
                spacing: 6
                AppText {
                    width: parent.width
                    text: detail.moving
                          ? detail.object.type === "Comet"
                            ? qsTr("Comets move between the stars, so photograph it in one night. Then use the comet option under Stacking.")
                            : qsTr("Very bright, so a short video or a few short photos are enough.")
                          : detail.spent > 0
                          ? qsTr("You have %1. Aim for %2 to %3 hours.").arg(detail.planner.fmtTotalTime(detail.spent)).arg(detail.hours.min).arg(detail.hours.max)
                          : qsTr("Aim for %1 to %2 hours of photos.").arg(detail.hours.min).arg(detail.hours.max)
                }
                Rectangle {
                    width: parent.width
                    height: 6
                    radius: 3
                    color: Theme.surfaceTop
                    visible: detail.spent > 0 && !detail.moving
                    Rectangle {
                        height: parent.height
                        radius: 3
                        width: parent.width * Math.min(1, detail.spent / (detail.hours.min * 3600))
                        color: detail.planner.obsProgressColor(detail.spent, detail.object ? detail.object.type : "")
                    }
                }
            }

            Column {
                width: parent.width
                visible: appSettings.advanced
                spacing: Theme.spaceS

                Repeater {
                    model: appSettings.advanced ? detail.facts : []
                    Item {
                        required property var modelData
                        width: content.width
                        height: 22
                        AppText { text: parent.modelData.label; soft: true; font.pixelSize: Theme.textS }
                        AppText { x: 130; width: parent.width - x; text: parent.modelData.value; font.pixelSize: Theme.textS; wrapMode: Text.NoWrap; elide: Text.ElideRight }
                    }
                }
                Item {
                    width: parent.width
                    height: 32
                    AppText {
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Path across your sky")
                        font.pixelSize: Theme.textS
                        font.weight: Font.DemiBold
                    }
                    Row {
                        anchors.right: parent.right
                        Button { text: "−"; flat: true; implicitWidth: 32; implicitHeight: 32; Accessible.name: qsTr("Zoom out"); onClicked: arc.zoom = Math.max(1, arc.zoom / 1.3) }
                        Button { text: "+"; flat: true; implicitWidth: 32; implicitHeight: 32; Accessible.name: qsTr("Zoom in"); onClicked: arc.zoom = Math.min(12, arc.zoom * 1.3) }
                    }
                }
                SkyArc { id: arc; width: parent.width; plan: detail.planner }
            }

            AppText {
                width: parent.width
                text: detail.planner.wikiLoading ? qsTr("Looking up a description…")
                    : detail.info && detail.info["extract"]
                      ? detail.info["extract"] + (detail.info["extract"].length >= 600 ? "…" : "")
                      : qsTr("No description could be loaded.")
                soft: !(detail.info && detail.info["extract"])
            }
            AppText {
                width: parent.width
                visible: !!(detail.info && detail.info["extract"])
                soft: true
                font.pixelSize: Theme.textS
                text: qsTr("Text from Wikipedia.")
            }
        }
    }

    Flow {
        id: buttons
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: Theme.spaceM; leftMargin: Theme.spaceL }
        spacing: Theme.spaceS
        AppButton {
            objectName: "planObject"
            text: detail.planner.selectedPlanned ? qsTr("Remove from plan") : qsTr("Add to plan")
            primary: !detail.planner.selectedPlanned
            onClicked: detail.planner.togglePlanned()
        }
        AppButton { text: qsTr("Sky map"); onClicked: detail.shell.showOnSkyMap() }
        AppButton { text: qsTr("Close"); quiet: true; onClicked: detail.closed() }
    }
}
