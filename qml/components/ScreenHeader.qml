import QtQuick
import QtQuick.Layouts
import Meridian

Item {
    id: header

    property string title: ""
    property string subtitle: ""
    default property alias actions: actionRow.data

    readonly property bool narrow: width - actionRow.implicitWidth < 230 + 2 * Theme.spaceL

    implicitHeight: Math.max(82, lines.implicitHeight + 2 * Theme.spaceS)

    GridLayout {
        id: lines
        anchors.fill: parent
        anchors.topMargin: Theme.spaceS
        anchors.bottomMargin: Theme.spaceS
        anchors.leftMargin: Theme.spaceL
        anchors.rightMargin: Theme.spaceL
        columns: header.narrow ? 1 : 2
        columnSpacing: Theme.spaceS
        rowSpacing: Theme.spaceS

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Text {
                Layout.fillWidth: true
                text: header.title
                textFormat: Text.PlainText
                color: Theme.text
                font.pixelSize: Theme.textXl
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
            AppText {
                Layout.fillWidth: true
                visible: text !== ""
                text: header.subtitle
                soft: true
                font.pixelSize: Theme.textS
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
        }
        RowLayout {
            id: actionRow
            spacing: Theme.spaceS
        }
    }
}
