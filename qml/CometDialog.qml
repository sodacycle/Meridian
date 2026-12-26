import QtQuick
import QtQuick.Layouts
import Meridian

AppDialog {
    id: dialog

    property var photos: []
    property int firstIndex: 0
    property int lastIndex: 0
    property var firstMark: null
    property var lastMark: null
    readonly property bool ready: firstMark !== null && lastMark !== null && firstIndex !== lastIndex

    signal marked(var first, var last)

    function begin(list) {
        photos = list
        firstIndex = 0
        lastIndex = Math.max(0, list.length - 1)
        firstMark = null
        lastMark = null
        open()
    }

    width: Math.min(900, parent ? parent.width - 2 * Theme.spaceL : 900)
    title: qsTr("Where is the comet?")

    contentItem: ColumnLayout {
        spacing: Theme.spaceM

        AppText {
            Layout.fillWidth: true
            text: dialog.photos.length > 0 && dialog.firstIndex === dialog.lastIndex ? qsTr("Choose two different photos first.") : qsTr("Click the comet's bright head in both photos. The small window shows it closer up: click there to correct it.")
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceM

            Repeater {
                model: 2

                ColumnLayout {
                    id: side
                    required property int index
                    readonly property bool early: index === 0
                    readonly property int  at: early ? dialog.firstIndex : dialog.lastIndex
                    readonly property string path: dialog.photos[at] || ""
                    readonly property var  mark: early ? dialog.firstMark : dialog.lastMark
                    readonly property string source: dialog.visible && path !== "" ? "image://fitsprovider/" + encodeURIComponent(path) : ""

                    function put(x, y) {
                        var point = { path: path, x: Math.max(0, Math.min(1, x)), y: Math.max(0, Math.min(1, y)) }
                        if (early) dialog.firstMark = point
                        else dialog.lastMark = point
                    }
                    function step(by) {
                        var next = Math.max(0, Math.min(dialog.photos.length - 1, at + by))
                        if (next === at) return
                        if (early) { dialog.firstIndex = next; dialog.firstMark = null }
                        else { dialog.lastIndex = next; dialog.lastMark = null }
                    }

                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    spacing: Theme.spaceS

                    RowLayout {
                        Layout.fillWidth: true
                        AppText { Layout.fillWidth: true; font.weight: Font.DemiBold; text: side.early ? qsTr("Early in the night") : qsTr("Late in the night") }
                        AppButton { quiet: true; text: "\u2039"; enabled: side.at > 0; Accessible.name: qsTr("Previous photo"); tip: side.at > 0 ? qsTr("Shows the photo before this one. The mark in this one is removed.") : qsTr("This is the first photo."); onClicked: side.step(-1) }
                        AppText { text: (side.at + 1) + " / " + dialog.photos.length; property string tip: qsTr("Which photo of the night this is, and how many there are."); Accessible.description: tip; soft: true; font.pixelSize: Theme.textS }
                        AppButton { quiet: true; text: "\u203a"; enabled: side.at < dialog.photos.length - 1; Accessible.name: qsTr("Next photo"); tip: side.at < dialog.photos.length - 1 ? qsTr("Shows the photo after this one. The mark in this one is removed.") : qsTr("This is the last photo."); onClicked: side.step(1) }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.max(220, Math.min(430, (dialog.parent ? dialog.parent.height : 700) - 330))
                        color: "#111111"

                        Image {
                            id: photo
                            objectName: side.early ? "cometFirst" : "cometLast"
                            property string tip: side.mark ? qsTr("Click elsewhere to move the mark.") : qsTr("Click the bright head of the comet.")
                            Accessible.description: tip
                            anchors.fill: parent
                            source: side.source
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                            readonly property real insetX: (width - paintedWidth) / 2
                            readonly property real insetY: (height - paintedHeight) / 2

                            MouseArea {
                                anchors.fill: parent
                                enabled: photo.status === Image.Ready
                                cursorShape: Qt.CrossCursor
                                onClicked: function(mouse) { side.put((mouse.x - photo.insetX) / photo.paintedWidth, (mouse.y - photo.insetY) / photo.paintedHeight) }
                            }
                            Rectangle {
                                visible: side.mark !== null
                                width: 26; height: 26; radius: 13
                                color: "transparent"
                                border.color: Theme.accent; border.width: 2
                                x: side.mark ? photo.insetX + side.mark.x * photo.paintedWidth - 13 : 0
                                y: side.mark ? photo.insetY + side.mark.y * photo.paintedHeight - 13 : 0
                            }
                        }

                        Rectangle {
                            id: loupe
                            readonly property real zoom: 5
                            property string tip: qsTr("The same place, five times larger. Click here to put the mark exactly on the comet.")
                            Accessible.description: tip
                            visible: side.mark !== null
                            anchors { right: side.mark && side.mark.x > 0.5 ? undefined : parent.right; left: side.mark && side.mark.x > 0.5 ? parent.left : undefined; bottom: parent.bottom; margins: 6 }
                            width: 150; height: 150
                            color: "#111111"
                            border.color: Theme.lineStrong
                            Item {
                                anchors { fill: parent; margins: 1 }
                                clip: true
                                Image {
                                    source: side.source
                                    asynchronous: true
                                    width: photo.paintedWidth * loupe.zoom
                                    height: photo.paintedHeight * loupe.zoom
                                    x: side.mark ? 74 - side.mark.x * width : 0
                                    y: side.mark ? 74 - side.mark.y * height : 0
                                }
                                Rectangle { anchors.centerIn: parent; width: 1; height: 28; color: Theme.accent }
                                Rectangle { anchors.centerIn: parent; width: 28; height: 1; color: Theme.accent }
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.CrossCursor
                                onClicked: function(mouse) {
                                    side.put(side.mark.x + (mouse.x - 75) / (photo.paintedWidth * loupe.zoom),
                                             side.mark.y + (mouse.y - 75) / (photo.paintedHeight * loupe.zoom))
                                }
                            }
                        }
                    }
                }
            }
        }

        Row {
            Layout.alignment: Qt.AlignRight
            spacing: Theme.spaceS
            AppButton { objectName: "cometCancel"; tip: qsTr("Goes back without changing any marks."); text: qsTr("Cancel"); onClicked: dialog.close() }
            AppButton {
                objectName: "cometDone"
                tip: enabled ? qsTr("Keeps both marks. The photos are then lined up on the comet, not on the stars.")
               : dialog.firstIndex === dialog.lastIndex ? qsTr("Choose two different photos first.") : qsTr("Click the comet in both photos first.")
                text: qsTr("Follow the comet")
                primary: true
                enabled: dialog.ready
                onClicked: { dialog.marked(dialog.firstMark, dialog.lastMark); dialog.close() }
            }
        }
    }
}
