import QtQuick
import QtQuick.Controls
import Meridian

Rectangle {
    id: root
    height: col.height + 32
    color:        window.sysPal.base
    radius: Theme.radiusM

    property int    rowCount:       0
    property string selectedTarget: ""

    signal catalogSelected(string catalogName)

    Connections {
        target: catalogModel
        function onModelReset()   { root.rowCount = catalogModel.rowCount() }
        function onRowsInserted() { root.rowCount = catalogModel.rowCount() }
        function onRowsRemoved()  { root.rowCount = catalogModel.rowCount() }
    }

    function classifyCatalog(name) {
        var n = name.toUpperCase()
                    .replace(/MOSAIC/g, "").replace(/PANEL/g, "")
                    .replace(/-/g, " ").trim().replace(/\s+/g, " ")
        if (n.startsWith("M "))       return "Messier"
        if (n.startsWith("NGC"))      return "NGC"
        if (n.startsWith("IC"))       return "IC"
        if (n.startsWith("CALDWELL")) return "Caldwell"
        if (n.startsWith("SH2") || n.startsWith("SH ")) return "Sharpless"
        if (n.startsWith("BARNARD") || n.startsWith("B ")) return "Barnard"
        if (n.startsWith("LDN"))      return "LDN"
        if (n.startsWith("LBN"))      return "LBN"
        if (n.startsWith("ABELL"))    return "Abell"
        if (n.startsWith("PGC"))      return "PGC"
        if (n.startsWith("UGC"))      return "UGC"
        return "Other"
    }

    function catalogLabel(name) {
        return name === "Other" ? qsTr("Other", "catalog") : name
    }

    function fmtExpKey(seconds) {
        var n = Number(seconds)
        return (n === Math.floor(n) ? String(Math.floor(n)) : n.toFixed(1)) + "s"
    }

    function fmtHMS(s) {
        var h = Math.floor(s / 3600)
        var m = Math.round((s % 3600) / 60)
        if (m === 60) { h++; m = 0 }
        if (h === 0) return m + "m"
        return h + "h" + (m > 0 ? " " + m + "m" : "")
    }

    property var targetDetails: {
        var name = root.selectedTarget
        if (!name) return null
        if (metadataModel.revision < 0 || metadataModel.totalCount === 0) return null

        var history = metadataModel.historyOf(name)
        var expGroups = {}
        for (var i = 0; i < history.exposures.length; i++) {
            var key = root.fmtExpKey(history.exposures[i].seconds)
            expGroups[key] = (expGroups[key] || 0) + history.exposures[i].count
        }

        var expList = []
        for (var k in expGroups) expList.push({ key: k, count: expGroups[k] })
        expList.sort(function(a, b) { return parseFloat(a.key) - parseFloat(b.key) })

        return {
            catalog:         root.classifyCatalog(name),
            expList:         expList,
            lastDate:        history.lastDate || "—",
            lastSessionSecs: history.lastSeconds
        }
    }

    Column {
        id: col
        anchors.top:     parent.top
        anchors.left:    parent.left
        anchors.right:   parent.right
        anchors.margins: 16
        spacing: 10

        Grid {
            id: catalogGrid
            objectName: "totalsByCatalog"
            width: parent.width
            visible: root.rowCount > 0
            readonly property int minChipW: 100
            readonly property int gap: 8
            columns: Math.max(1, Math.floor((width + gap) / (minChipW + gap)))
            columnSpacing: gap
            rowSpacing:    gap

            Repeater {
                model: catalogModel
                delegate: Rectangle {
                    required property var model
                    width:  Math.floor((catalogGrid.width
                                        - (catalogGrid.columns - 1) * catalogGrid.gap)
                                       / catalogGrid.columns)
                    height: 36; radius: 6
                    property string tip: qsTr("%1 of your objects are from this list of the sky. Click to see only their files.").arg(model.catalogCount || 0)
                    Accessible.role: Accessible.Button
                    Accessible.name: root.catalogLabel(model.catalogName || "")
                    Accessible.description: tip
                    color: ma.containsMouse ? window.sysPal.highlight : window.sysPal.alternateBase
                    border.color: ma.containsMouse ? window.sysPal.highlight : window.sysPal.mid
                    border.width: 1
                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left:    parent.left
                        anchors.right:   parent.right
                        anchors.margins: 8
                        spacing: 4
                        Text {
                            textFormat: Text.PlainText
                            text: root.catalogLabel(model.catalogName || "")
                            color: ma.containsMouse ? window.sysPal.highlightedText : window.sysPal.windowText
                            font.pixelSize: 13
                            width: parent.width - 36
                            elide: Text.ElideRight
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Rectangle {
                            width: 28; height: 20; radius: 10
                            color: model.catalogCount > 0 ? Theme.accent : "transparent"
                            anchors.verticalCenter: parent.verticalCenter
                            Text {
                                textFormat: Text.PlainText
                                anchors.centerIn: parent
                                text: model.catalogCount || "0"
                                color: model.catalogCount > 0 ? Theme.accentInk : Theme.textSoft
                                font.pixelSize: 12; font.bold: true
                            }
                        }
                    }
                    MouseArea {
                        id: ma; anchors.fill: parent
                        hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                        onClicked: root.catalogSelected(model.catalogName)
                    }
                }
            }
        }

        Text {
            text: qsTr("Scan your folders to see catalog breakdown.")
            color: window.sysPal.placeholderText; font.pixelSize: 13
            visible: root.rowCount === 0; width: parent.width
        }

        Rectangle {
            width: parent.width; height: 1
            color: window.sysPal.mid
            visible: root.targetDetails !== null
        }

        Column {
            width: parent.width
            spacing: 8
            visible: root.targetDetails !== null

            Row {
                spacing: 8
                Text {
                    textFormat: Text.PlainText
                    text: root.selectedTarget
                    font.pixelSize: 14; font.bold: true
                    color: window.sysPal.windowText
                    anchors.verticalCenter: parent.verticalCenter
                }
                Rectangle {
                    height: 20; radius: 10
                    width: catalogBadge.implicitWidth + 16
                    property string tip: qsTr("The list of the sky this object is from.")
                    Accessible.description: tip
                    color: window.sysPal.highlight
                    anchors.verticalCenter: parent.verticalCenter
                    Text {
                        textFormat: Text.PlainText
                        id: catalogBadge
                        anchors.centerIn: parent
                        text: root.targetDetails ? root.catalogLabel(root.targetDetails.catalog) : ""
                        color: window.sysPal.highlightedText
                        font.pixelSize: 12; font.bold: true
                    }
                }
            }

            Row {
                width: parent.width
                spacing: 6
                Text {
                    text: qsTr("Exposures")
                    font.pixelSize: 12; font.bold: true
                    color: window.sysPal.placeholderText
                    width: 72
                    anchors.top: parent.top; topPadding: 3
                }
                Flow {
                    width: parent.width - 78
                    spacing: 4
                    Repeater {
                        model: root.targetDetails ? root.targetDetails.expList : []
                        delegate: Rectangle {
                            required property var modelData
                            height: 22; radius: 4
                            property string tip: qsTr("%1 photos of %2 each.").arg(modelData.count).arg(modelData.key)
                            Accessible.description: tip
                            width: expLabel.implicitWidth + 16
                            color: window.sysPal.alternateBase
                            border.color: window.sysPal.mid; border.width: 1
                            Text {
                                textFormat: Text.PlainText
                                id: expLabel
                                anchors.centerIn: parent
                                text: modelData.key + " × " + modelData.count
                                font.pixelSize: 12
                                color: window.sysPal.windowText
                            }
                        }
                    }
                    Text {
                        text: qsTr("No exposure data")
                        font.pixelSize: 12; color: window.sysPal.placeholderText
                        visible: !root.targetDetails || root.targetDetails.expList.length === 0
                    }
                }
            }

            Row {
                spacing: 6
                Text {
                    text: qsTr("Last session")
                    font.pixelSize: 12; font.bold: true
                    color: window.sysPal.placeholderText
                    width: 72
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    textFormat: Text.PlainText
                    text: root.targetDetails ? root.targetDetails.lastDate : "—"
                    property string tip: qsTr("The last night you photographed it.")
                    Accessible.description: tip
                    font.pixelSize: 13; color: window.sysPal.windowText
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    text: "·"
                    font.pixelSize: 13; color: window.sysPal.placeholderText
                    anchors.verticalCenter: parent.verticalCenter
                    visible: root.targetDetails && root.targetDetails.lastSessionSecs > 0
                }
                Text {
                    textFormat: Text.PlainText
                    property string tip: qsTr("How long you photographed it that night.")
                    Accessible.description: tip
                    text: root.targetDetails && root.targetDetails.lastSessionSecs > 0
                          ? qsTr("%1 observed").arg(root.fmtHMS(root.targetDetails.lastSessionSecs))
                          : ""
                    font.pixelSize: 13; color: window.sysPal.windowText
                    anchors.verticalCenter: parent.verticalCenter
                    visible: root.targetDetails && root.targetDetails.lastSessionSecs > 0
                }
            }
        }

        Item { width: 1; height: 4 }
    }
}
