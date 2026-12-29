import QtQuick
import QtQuick.Controls
import Meridian

Rectangle {
    id: root
    objectName: "totalsByObject"
    width: 520
    implicitHeight: 16
                    + (root.rowCount > 0 ? (32 + 10 + root.listContentH) : placeholder.implicitHeight)
                    + 16
    color:  window.sysPal.base
    radius: Theme.radiusM

    property int    rowCount: 0
    property string sortCol:  ""
    property bool   sortAsc:  true
    signal targetSelected(string targetName)

    readonly property var colW: [0.5, 0.19, 0.31].map(function(part) { return Math.floor((width - 32) * part) })
    property var colL: ["Target","FITS Count","Total Integration Time"]
    readonly property int listContentH: root.rowCount > 0 ? Math.min(300, root.rowCount * 36 + 2) : 0

    function columnLabel(key) {
        return ({ "Target": qsTr("Object"), "FITS Count": qsTr("Photos"), "Total Integration Time": qsTr("Total time") })[key] || key
    }

    function headerClicked(col) {
        if (sortCol === col) {
            sortAsc = !sortAsc
        } else {
            sortCol = col
            sortAsc = (col === "Target")
        }
        targetSummaryModel.sortBy(sortCol, sortAsc)
    }

    Connections {
        target: targetSummaryModel
        function onModelReset()   { root.rowCount = targetSummaryModel.rowCount() }
        function onRowsInserted() { root.rowCount = targetSummaryModel.rowCount() }
        function onRowsRemoved()  { root.rowCount = targetSummaryModel.rowCount() }
    }

    Row {
        id: headerRow
        anchors { top: parent.top; topMargin: 16; left: parent.left; leftMargin: 16 }
        spacing: 0
        height: 32
        visible: root.rowCount > 0
        Repeater {
            model: root.colL
            Rectangle {
                required property string modelData
                required property int    index
                width: root.colW[index]; height: 32
                property string tip: (modelData === "Target" ? qsTr("What was photographed.") : modelData === "FITS Count" ? qsTr("How many photos you have of it.") : qsTr("How long the camera collected light, all photos added up."))
                                       + " " + qsTr("Click to sort by this. Click again to turn the order round.")
                Accessible.description: tip
                color: root.sortCol === modelData
                       ? Qt.rgba(window.sysPal.highlight.r, window.sysPal.highlight.g,
                                 window.sysPal.highlight.b, 0.22)
                       : window.sysPal.alternateBase
                Row {
                    anchors { fill: parent; leftMargin: 8 }
                    spacing: 3
                    Text {
                        textFormat: Text.PlainText
                        text: root.columnLabel(modelData)
                        color: root.sortCol === modelData
                               ? window.sysPal.highlight : window.sysPal.windowText
                        font.pixelSize: 13; font.bold: true
                        verticalAlignment: Text.AlignVCenter
                        height: parent.height
                        elide: Text.ElideRight
                    }
                    Text {
                        textFormat: Text.PlainText
                        text: root.sortAsc ? "▲" : "▼"
                        color: window.sysPal.highlight
                        font.pixelSize: 11
                        verticalAlignment: Text.AlignVCenter
                        height: parent.height
                        visible: root.sortCol === modelData
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.headerClicked(modelData)
                }
            }
        }
    }

    Item {
        id: listArea
        anchors {
            top: headerRow.bottom; topMargin: 10
            left: parent.left; leftMargin: 16
            right: parent.right; rightMargin: 16
            bottom: parent.bottom; bottomMargin: 16
        }
        visible: root.rowCount > 0

        ListView {
            id: targetList
            anchors.fill: parent
            clip: true
            model: targetSummaryModel
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            Keys.onReturnPressed: {
                if (currentIndex >= 0 && currentItem)
                    root.targetSelected(currentItem.targetName)
            }
            Keys.onEnterPressed: Keys.returnPressed(event)

            delegate: Rectangle {
                required property int    index
                required property string targetName
                required property int    fitsCount
                required property string integrationTime

                readonly property bool isCurrent: ListView.isCurrentItem
                property string tip: qsTr("Click to see only the nights and files of %1.").arg(targetName)
                Accessible.description: tip
                Accessible.role: Accessible.Button
                Accessible.name: targetName

                width: targetList.width; height: 36
                color: (rowMouse.containsMouse || isCurrent)
                       ? window.sysPal.highlight
                       : (index % 2 === 0 ? window.sysPal.alternateBase : "transparent")
                radius: 3

                Row {
                    anchors.fill: parent

                    Rectangle {
                        width: root.colW[0]; height: parent.height; color: "transparent"
                        Text {
                            textFormat: Text.PlainText
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 4
                            text: targetName
                            color: (rowMouse.containsMouse || isCurrent) ? window.sysPal.highlightedText : window.sysPal.windowText
                            font.pixelSize: 13
                            verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
                        }
                    }
                    Rectangle {
                        width: root.colW[1]; height: parent.height; color: "transparent"
                        Text {
                            textFormat: Text.PlainText
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 4
                            text: fitsCount
                            color: (rowMouse.containsMouse || isCurrent) ? window.sysPal.highlightedText : window.sysPal.windowText
                            font.pixelSize: 13
                            verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
                        }
                    }
                    Rectangle {
                        width: root.colW[2]; height: parent.height; color: "transparent"
                        Text {
                            textFormat: Text.PlainText
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 4
                            text: integrationTime
                            color: (rowMouse.containsMouse || isCurrent) ? window.sysPal.highlightedText : window.sysPal.windowText
                            font.pixelSize: 13
                            verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
                        }
                    }
                }

                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        targetList.currentIndex = index
                        targetList.forceActiveFocus()
                        root.targetSelected(targetName)
                    }
                }
            }
        }
    }

    Text {
        id: placeholder
        anchors { top: parent.top; topMargin: 16; left: parent.left; leftMargin: 16; right: parent.right; rightMargin: 16 }
        text: qsTr("Scan your folders to fill the target summary.")
        color: window.sysPal.placeholderText; font.pixelSize: 13
        visible: root.rowCount === 0
    }
}
