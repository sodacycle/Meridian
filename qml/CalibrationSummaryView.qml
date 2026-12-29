import QtQuick
import QtQuick.Controls
import Meridian

Rectangle {
    id: root
    objectName: "calibrationTable"
    height: rowCount > 0 ? col.height + 32 : 0
    visible: rowCount > 0
    color:        window.sysPal.base
    radius: Theme.radiusM

    property int rowCount: 0
    property var colW: [110, 130, 80, 80, 130, 60, 200]
    property var colL: [qsTr("Frame Type"),qsTr("Exposure Time s"),qsTr("Gain"),qsTr("Binning"),
                        qsTr("Sensor Temp C"),qsTr("Count"),qsTr("Most Recent")]

    property var tips: [qsTr("What kind of frame it is. Darks show the glow of the camera itself, flats show dust and dark corners, bias frames show what the camera adds to every photo."),
                        qsTr("How long each frame was exposed, in seconds. Darks have to match your photos."),
                        qsTr("How strongly the camera boosted the light. It has to match your photos."),
                        qsTr("How many pixels were joined into one. 1 means none were. It has to match your photos."),
                        qsTr("How warm the camera chip was. Darks work best at the same temperature as your photos."),
                        qsTr("How many frames of this kind you have. More frames give a cleaner result."),
                        qsTr("When the newest of them was taken.")]

    Connections {
        target: calibrationSummaryModel
        function onModelReset()   { root.rowCount = calibrationSummaryModel.rowCount() }
        function onRowsInserted() { root.rowCount = calibrationSummaryModel.rowCount() }
        function onRowsRemoved()  { root.rowCount = calibrationSummaryModel.rowCount() }
    }

    Column {
        id: col
        anchors.top:     parent.top
        anchors.left:    parent.left
        anchors.right:   parent.right
        anchors.margins: 16
        spacing: 10

        Rectangle {
            width: parent.width; height: 32
            color: window.sysPal.alternateBase
            visible: root.rowCount > 0
        Row {
            spacing: 0
            Repeater {
                model: root.colL
                Rectangle {
                    width: root.colW[index]; height: 32
                    property string tip: root.tips[index]
                    Accessible.description: tip
                    color: window.sysPal.alternateBase
                    Text {
                        textFormat: Text.PlainText
                        anchors.fill: parent; anchors.leftMargin: 8
                        text: modelData; color: window.sysPal.windowText
                        font.pixelSize: 13; font.bold: true
                        verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
                    }
                }
            }
        }
        }
        Item {
            width: parent.width
            height: root.rowCount > 0 ? Math.min(300, root.rowCount * 36 + 2) : 0
            visible: root.rowCount > 0

        ListView {
            id: calList
            anchors.fill: parent
            clip: true
            model: calibrationSummaryModel
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
            delegate: Rectangle {
                required property int    index
                required property string frameType
                required property var    exposureTime
                required property string gain
                required property string binning
                required property string sensorTemp
                required property var    count
                required property string mostRecent

                readonly property bool isCurrent: ListView.isCurrentItem

                width: ListView.view.width; height: 36
                color: isCurrent
                       ? Qt.rgba(window.sysPal.highlight.r, window.sysPal.highlight.g,
                                 window.sysPal.highlight.b, 0.25)
                       : (index % 2 === 0 ? window.sysPal.alternateBase : "transparent")

                property string tip: qsTr("%1: %2 frames of the same kind.").arg(frameType).arg(count !== undefined ? count : 0)
                Accessible.description: tip

                Row {
                    anchors.fill: parent

                    Rectangle {
                        width: root.colW[0]; height: 36; color: "transparent"
                        Text {
                            textFormat: Text.PlainText
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 4
                            text: frameType
                            color: frameType === "DARK" ? "#6ea8fe"
                                 : frameType === "FLAT" ? "#a3cfbb"
                                 : frameType === "BIAS" ? "#e2a069"
                                 : window.sysPal.windowText
                            font.pixelSize: 13; font.bold: true
                            verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
                        }
                    }
                    Rectangle {
                        width: root.colW[1]; height: 36; color: "transparent"
                        Text {
                            textFormat: Text.PlainText
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 4
                            text: exposureTime !== undefined ? Number(exposureTime).toFixed(1) + "s" : ""
                            color: window.sysPal.windowText; font.pixelSize: 13
                            verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
                        }
                    }
                    Rectangle {
                        width: root.colW[2]; height: 36; color: "transparent"
                        Text {
                            textFormat: Text.PlainText
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 4
                            text: gain; color: window.sysPal.windowText; font.pixelSize: 13
                            verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
                        }
                    }
                    Rectangle {
                        width: root.colW[3]; height: 36; color: "transparent"
                        Text {
                            textFormat: Text.PlainText
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 4
                            text: binning; color: window.sysPal.windowText; font.pixelSize: 13
                            verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
                        }
                    }
                    Rectangle {
                        width: root.colW[4]; height: 36; color: "transparent"
                        Text {
                            textFormat: Text.PlainText
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 4
                            text: sensorTemp; color: window.sysPal.windowText; font.pixelSize: 13
                            verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
                        }
                    }
                    Rectangle {
                        width: root.colW[5]; height: 36; color: "transparent"
                        Text {
                            textFormat: Text.PlainText
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 4
                            text: count !== undefined ? count : ""
                            color: window.sysPal.windowText; font.pixelSize: 13
                            verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
                        }
                    }
                    Rectangle {
                        width: root.colW[6]; height: 36; color: "transparent"
                        Text {
                            textFormat: Text.PlainText
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 4
                            text: mostRecent; color: window.sysPal.windowText; font.pixelSize: 13
                            verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
                        }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        calList.currentIndex = index
                        calList.forceActiveFocus()
                    }
                }
            }
        }
        }
        Item { width: 1; height: 4 }
    }
}
