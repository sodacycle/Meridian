import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Meridian

AppPage {
    id: blink

    required property var shell

    property var    allFrames: []
    property string night: ""
    property bool   hideRejected: false
    property int    at: 0
    property bool   playing: false
    property real   perSecond: 3
    property real   zoom: 1

    readonly property var manager: shell.viewerManager
    readonly property var nights: {
        var seen = []
        for (var i = 0; i < allFrames.length; i++)
            if (allFrames[i].night !== "" && seen.indexOf(allFrames[i].night) < 0) seen.push(allFrames[i].night)
        return seen
    }
    readonly property var frames: allFrames.filter(function(f) {
        return (night === "" || f.night === night) && (!hideRejected || !manager.rejectedSet[f.path])
    })
    readonly property var  current: frames.length > 0 ? frames[Math.min(at, frames.length - 1)] : null
    readonly property bool currentRejected: current !== null && !!manager.rejectedSet[current.path]
    readonly property int  slots: zoom > 1 ? 8 : 20

    function reload() {
        playing = false
        at = 0
        night = ""
        allFrames = shell.currentTarget === "" ? [] : metadataModel.framesForTarget(shell.currentTarget)
    }
    function step(by) {
        if (frames.length === 0) return
        at = (at + by + frames.length) % frames.length
    }
    function togglePlay() { if (frames.length > 1) playing = !playing }
    function toggleReject() { if (current) manager.toggleReject(current.path) }
    function nightText(text) {
        var parts = text.split("-")
        return new Date(parts[0], parts[1] - 1, parts[2]).toLocaleDateString(Qt.locale(), Locale.ShortFormat)
    }

    onFramesChanged: if (at >= frames.length) at = Math.max(0, frames.length - 1)
    onVisibleChanged: {
        if (!visible) { playing = false; allFrames = []; return }
        reload()
        view.forceActiveFocus()
    }

    Connections {
        target: blink.shell
        function onCurrentTargetChanged() { if (blink.visible) blink.reload() }
    }
    Connections {
        target: metadataModel
        function onViewChanged() { if (blink.visible) blink.reload() }
    }

    title: qsTr("Flip through")
    subtitle: qsTr("Play your photos one after another. Trails, clouds and blurry stars jump out.")
    actions: ComboBox {
        objectName: "blinkObject"
        width: 230
        model: blink.shell.gallery
        textRole: "targetName"
        displayText: blink.shell.currentTarget !== "" ? blink.shell.currentTarget : qsTr("Pick an object")
        Accessible.name: qsTr("Pick an object")
        property string tip: qsTr("Whose photos to play.")
        Accessible.description: tip
        onActivated: blink.shell.currentTarget = currentText
    }

    area: ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spaceS

        Rectangle {
            id: view
            objectName: "blinkView"
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: "black"
            radius: Theme.radiusS
            clip: true
            focus: true
            Accessible.role: Accessible.Graphic
            Accessible.name: blink.current ? blink.current.name : qsTr("No photo")
            property string tip: blink.current && !blink.playing ? qsTr("Click to play or pause. Keyboard: Space plays, the arrows step, X rejects or keeps.") : ""
            Accessible.description: tip

            Keys.onPressed: function(event) {
                if (event.key === Qt.Key_Space) blink.togglePlay()
                else if (event.key === Qt.Key_Left) { blink.playing = false; blink.step(-1) }
                else if (event.key === Qt.Key_Right) { blink.playing = false; blink.step(1) }
                else if (event.key === Qt.Key_X) blink.toggleReject()
                else return
                event.accepted = true
            }

            Flickable {
                id: pan
                anchors.fill: parent
                contentWidth: width * blink.zoom
                contentHeight: height * blink.zoom
                boundsBehavior: Flickable.StopAtBounds
                onContentWidthChanged: {
                    contentX = (contentWidth - width) / 2
                    contentY = (contentHeight - height) / 2
                }

                Repeater {
                    id: ring
                    model: blink.visible ? blink.slots : 0
                    Image {
                        required property int index
                        readonly property int count: blink.frames.length
                        readonly property int ahead: ((index - blink.at) % blink.slots + blink.slots) % blink.slots
                        readonly property int frame: count === 0 ? -1
                                                   : count <= blink.slots ? (index < count ? index : -1)
                                                   : (blink.at + ahead) % count
                        readonly property bool shown: frame === blink.at && frame >= 0
                        width: pan.contentWidth
                        height: pan.contentHeight
                        source: blink.frames[frame] ? "image://fitsprovider/" + encodeURIComponent(blink.frames[frame].path) : ""
                        sourceSize: Qt.size(1280 * blink.zoom, 1280 * blink.zoom)
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        opacity: shown ? 1 : 0
                    }
                }
            }

            BusyIndicator {
                anchors.centerIn: parent
                running: blink.current !== null && !view.ready(blink.at) && !view.broken(blink.at)
            }
            AppText {
                anchors.centerIn: parent
                visible: blink.current !== null && view.broken(blink.at)
                text: qsTr("This photo could not be opened.")
            }
            EmptyState {
                anchors.fill: parent
                visible: blink.frames.length === 0
                glyph: "photos"
                title: blink.shell.currentTarget === "" ? qsTr("Pick an object to begin") : qsTr("No photos to show")
            }
            Rectangle {
                anchors { right: parent.right; top: parent.top; margins: Theme.spaceM }
                visible: blink.currentRejected
                property string tip: qsTr("This photo is marked as rejected, so it is left out of the picture. The file stays.")
                Accessible.description: tip
                width: badge.implicitWidth + 24
                height: 32
                radius: 16
                color: Theme.problemTint
                border.color: Theme.problem
                AppText { id: badge; anchors.centerIn: parent; text: qsTr("Rejected") }
            }

            function slotOf(frame) {
                for (var i = 0; i < ring.count; i++) {
                    var item = ring.itemAt(i)
                    if (item && item.frame === frame) return item
                }
                return null
            }
            function ready(frame)  { var item = slotOf(frame); return item !== null && item.status === Image.Ready }
            function broken(frame) { var item = slotOf(frame); return item !== null && item.status === Image.Error }

            Timer {
                interval: 1000 / blink.perSecond
                repeat: true
                running: blink.playing && blink.visible
                onTriggered: {
                    var next = (blink.at + 1) % Math.max(1, blink.frames.length)
                    if (view.ready(next) || view.broken(next)) blink.at = next
                }
            }
            MouseArea {
                anchors.fill: parent
                enabled: blink.zoom === 1
                property string tip: blink.playing ? qsTr("Click to pause.") : qsTr("Click to play.")
                onClicked: { view.forceActiveFocus(); blink.togglePlay() }
            }
        }

        Slider {
            objectName: "blinkPosition"
            Layout.fillWidth: true
            from: 0
            to: Math.max(1, blink.frames.length - 1)
            stepSize: 1
            value: blink.at
            enabled: blink.frames.length > 1
            Accessible.name: qsTr("Position")
            property string tip: enabled ? qsTr("Drag to go to any photo. Playing pauses.") : qsTr("You need at least two photos to flip through.")
            Accessible.description: tip
            onMoved: { blink.playing = false; blink.at = Math.round(value) }
        }

        AppText {
            Layout.fillWidth: true
            wrapMode: Text.NoWrap
            elide: Text.ElideMiddle
            soft: true
            font.pixelSize: Theme.textS
            text: blink.current ? qsTr("%1 of %2", "files done so far, and all files").arg(blink.at + 1).arg(blink.frames.length) + "   " + (blink.frames.length === 1 ? qsTr("You need at least two photos to flip through.") : blink.current.name) : ""
        }

        Flow {
            Layout.fillWidth: true
            spacing: Theme.spaceS

            AppButton { objectName: "blinkBack"; text: qsTr("Previous"); tip: enabled ? qsTr("Pauses and goes one photo back. Keyboard: left arrow.") : qsTr("You need at least two photos to flip through."); enabled: blink.frames.length > 1; onClicked: { blink.playing = false; blink.step(-1) } }
            AppButton { objectName: "blinkPlay"; primary: true; text: blink.playing ? qsTr("Pause") : qsTr("Play"); tip: !enabled ? qsTr("You need at least two photos to flip through.") : blink.playing ? qsTr("Stops at this photo. Keyboard: Space.") : qsTr("Shows the photos one after another, again and again. Keyboard: Space."); enabled: blink.frames.length > 1; onClicked: blink.togglePlay() }
            AppButton { objectName: "blinkNext"; text: qsTr("Next"); tip: enabled ? qsTr("Pauses and goes one photo on. Keyboard: right arrow.") : qsTr("You need at least two photos to flip through."); enabled: blink.frames.length > 1; onClicked: { blink.playing = false; blink.step(1) } }
            AppButton {
                objectName: "blinkReject"
                text: blink.currentRejected ? qsTr("Keep this photo") : qsTr("Reject this photo")
                tip: !enabled ? qsTr("Pick an object first.") : blink.currentRejected ? qsTr("Takes the mark off, so the photo is used again. Keyboard: X.") : qsTr("Marks this photo as weak, so it is left out of the picture. The file stays. Keyboard: X.")
                enabled: blink.current !== null
                onClicked: blink.toggleReject()
            }
            ChipRow {
                objectName: "blinkSpeed"
                choices: [{ label: qsTr("Slow"), tip: qsTr("One photo each second."), value: "1" }, { label: qsTr("Medium", "speed"), tip: qsTr("Three photos each second."), value: "3" }, { label: qsTr("Fast"), tip: qsTr("Eight photos each second."), value: "8" }]
                value: String(blink.perSecond)
                onChosen: function(value) { blink.perSecond = Number(value) }
            }
            ChipRow {
                objectName: "blinkZoom"
                choices: [{ label: "1×", tip: qsTr("Shows the whole photo."), value: "1" }, { label: "2×", tip: qsTr("Shows the photo twice as large. Drag to move it."), value: "2" }, { label: "4×", tip: qsTr("Shows the photo four times as large. Drag to move it."), value: "4" }]
                value: String(blink.zoom)
                onChosen: function(value) { blink.zoom = Number(value) }
            }
            CheckBox {
                objectName: "blinkHide"
                text: qsTr("Skip rejected photos")
                property string tip: qsTr("Leaves out photos you have rejected while playing.")
                Accessible.description: tip
                checked: blink.hideRejected
                onToggled: blink.hideRejected = checked
            }
            ComboBox {
                objectName: "blinkNight"
                visible: appSettings.advanced && blink.nights.length > 1
                width: 180
                model: [qsTr("Every night")].concat(blink.nights.map(blink.nightText))
                currentIndex: blink.nights.indexOf(blink.night) + 1
                Accessible.name: qsTr("Night")
                property string tip: qsTr("Plays only the photos of one night.")
                Accessible.description: tip
                onActivated: function(index) { blink.night = index === 0 ? "" : blink.nights[index - 1]; blink.at = 0 }
            }
        }
    }
}
