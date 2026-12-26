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
        objectName: "reportPage"
        title: qsTr("Printable report")
        body: qsTr("Every object and night on one page that opens in a web browser.")
        AppButton { text: qsTr("Save…"); primary: true; tip: enabled ? qsTr("Asks where to save the report. Open it in your web browser to read or print it.") : qsTr("There is nothing to save yet. Add some photos first."); enabled: exportService.hasData; onClicked: exportService.exportReportHtml() }
    }
    ToolRow {
        width: parent.width
        glyph: "tools"
        objectName: "reportObjects"
        title: qsTr("Objects as a spreadsheet")
        body: qsTr("Each object with its number of photos and total time (CSV).")
        AppButton { text: qsTr("Save…"); enabled: exportService.hasData; onClicked: exportService.exportTargetSummaryCsv(); tip: enabled ? qsTr("Asks where to save the list. Spreadsheet programs such as LibreOffice and Excel can open it.") : qsTr("There is nothing to save yet. Add some photos first.") }
    }
    ToolRow {
        width: parent.width
        glyph: "tools"
        objectName: "reportPhotos"
        title: qsTr("Every photo as a spreadsheet")
        body: qsTr("All the details stored in each file (CSV).")
        AppButton { text: qsTr("Save…"); enabled: exportService.hasData; onClicked: exportService.exportSessionHistoryCsv(); tip: enabled ? qsTr("Asks where to save the list, with one line for each photo. Spreadsheet programs can open it.") : qsTr("There is nothing to save yet. Add some photos first.") }
    }
    AppText {
        objectName: "reportEmpty"
        visible: !exportService.hasData
        width: parent.width
        soft: true
        text: qsTr("Add some photos first.")
    }
}
