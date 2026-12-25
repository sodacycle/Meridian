import QtQuick
import Meridian

AppPage {
    id: page
    required property var shell

    title: qsTr("Reports")
    subtitle: qsTr("Save a record of what you have photographed")
    scrolls: true
    maximumWidth: 900
    spacing: Theme.spaceS

    ToolRow {
        width: parent.width
        glyph: "photos"
        title: qsTr("Printable report")
        body: qsTr("Every object and night on one page that opens in a web browser.")
        AppButton { text: qsTr("Save…"); primary: true; enabled: exportService.hasData; onClicked: exportService.exportReportHtml() }
    }
    ToolRow {
        width: parent.width
        glyph: "tools"
        title: qsTr("Objects as a spreadsheet")
        body: qsTr("Each object with its number of photos and total time (CSV).")
        AppButton { text: qsTr("Save…"); enabled: exportService.hasData; onClicked: exportService.exportTargetSummaryCsv() }
    }
    ToolRow {
        width: parent.width
        glyph: "tools"
        title: qsTr("Every photo as a spreadsheet")
        body: qsTr("All the details stored in each file (CSV).")
        AppButton { text: qsTr("Save…"); enabled: exportService.hasData; onClicked: exportService.exportSessionHistoryCsv() }
    }
    AppText {
        visible: !exportService.hasData
        width: parent.width
        soft: true
        text: qsTr("Add some photos first.")
    }
}
