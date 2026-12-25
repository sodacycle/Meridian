import QtQuick
import QtQuick.Layouts
import Meridian

Rectangle {
    id: tool

    property string glyph: ""
    property string title: ""
    property string body: ""
    default property alias actions: buttons.data
    property alias below: extra.data

    readonly property bool narrow: buttons.implicitWidth > 0 && width - buttons.implicitWidth < 270

    implicitHeight: column.implicitHeight + 2 * Theme.spaceM
    radius: Theme.radiusM
    color: Theme.surface
    border.color: Theme.line

    ColumnLayout {
        id: column
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.spaceM }
        spacing: extra.visibleChildren.length > 0 ? Theme.spaceM : 0

        GridLayout {
            Layout.fillWidth: true
            columns: 3
            columnSpacing: Theme.spaceM
            rowSpacing: Theme.spaceS
            GlyphIcon {
                Layout.row: 0
                Layout.column: 0
                Layout.alignment: Qt.AlignTop
                implicitWidth: 32
                implicitHeight: 32
                name: tool.glyph
                tint: Theme.accent
            }
            ColumnLayout {
                Layout.row: 0
                Layout.column: 1
                Layout.fillWidth: true
                spacing: 2
                AppText {
                    Layout.fillWidth: true
                    text: tool.title
                    font.pixelSize: 17
                    font.weight: Font.DemiBold
                }
                AppText {
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: tool.body
                    soft: true
                    font.pixelSize: Theme.textS
                }
            }
            RowLayout {
                id: buttons
                Layout.row: tool.narrow ? 1 : 0
                Layout.column: tool.narrow ? 1 : 2
                Layout.columnSpan: tool.narrow ? 2 : 1
                spacing: Theme.spaceS
            }
        }
        ColumnLayout {
            id: extra
            Layout.fillWidth: true
            Layout.leftMargin: 32 + Theme.spaceM
            spacing: Theme.spaceS
        }
    }
}
