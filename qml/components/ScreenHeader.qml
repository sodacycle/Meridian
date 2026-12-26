import QtQuick
import QtQuick.Layouts
import Meridian

Item {
    id: header

    property string title: ""
    property string subtitle: ""
    default property alias actions: actionRow.data
    property var slot: null

    readonly property var guide: !slot ? null : slot.guidePage === slot.owner.poppedPage ? slot.owner.popTips : slot.owner.tips
    readonly property bool guideOpen: guide !== null && guide.page === slot.guidePage && guide.shown && !guide.opening

    readonly property bool narrow: width - actionRow.implicitWidth - guideButton.implicitWidth - Theme.spaceS < 230 + 2 * Theme.spaceL

    implicitHeight: Math.max(82, lines.implicitHeight + 2 * Theme.spaceS)

    Component.onCompleted: {
        for (var place = header.parent; place; place = place.parent)
            if (place.guidePage !== undefined) { slot = place; return }
    }

    GridLayout {
        id: lines
        anchors.fill: parent
        anchors.topMargin: Theme.spaceS
        anchors.bottomMargin: Theme.spaceS
        anchors.leftMargin: Theme.spaceL
        anchors.rightMargin: Theme.spaceL
        columns: 3
        columnSpacing: Theme.spaceS
        rowSpacing: Theme.spaceS

        ColumnLayout {
            Layout.row: 0
            Layout.column: 0
            Layout.columnSpan: header.narrow ? 2 : 1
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
            Layout.row: header.narrow ? 1 : 0
            Layout.column: header.narrow ? 0 : 1
            Layout.columnSpan: header.narrow ? 3 : 1
            spacing: Theme.spaceS
        }
        AppButton {
            id: guideButton
            objectName: "guideButton"
            Layout.row: 0
            Layout.column: 2
            visible: header.slot !== null && header.slot.owner.tips.has(header.slot.guidePage)
            quiet: true
            text: qsTr("Guide", "button that explains this page step by step")
            tip: header.guideOpen ? qsTr("Puts the guide away. Press it again to go on at the same step.") : qsTr("Shows what to do on this page, one step at a time.")
            onClicked: header.slot.owner.toggleGuide(header.slot.guidePage)
        }
    }
}
