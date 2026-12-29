import QtQuick
import QtQuick.Layouts
import Meridian

Rectangle {
    id: banner

    property string tone: "plain"
    property string glyph: ""
    property string title: ""
    property string body: ""
    default property alias actions: buttons.data
    readonly property color ink: tone === "good" ? Theme.good : tone === "caution" ? Theme.caution
                               : tone === "problem" ? Theme.problem : Theme.accent

    implicitHeight: Math.max(88, row.implicitHeight + 2 * Theme.spaceM)
    radius: Theme.radiusM
    border.width: 1
    border.color: Qt.tint(Theme.surface, Qt.rgba(ink.r, ink.g, ink.b, 0.45))
    gradient: Gradient {
        GradientStop { position: 0; color: Qt.tint(Theme.surface, Qt.rgba(banner.ink.r, banner.ink.g, banner.ink.b, 0.20)) }
        GradientStop { position: 1; color: Qt.tint(Theme.surface, Qt.rgba(banner.ink.r, banner.ink.g, banner.ink.b, 0.07)) }
    }

    RowLayout {
        id: row
        anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; leftMargin: Theme.spaceM; rightMargin: Theme.spaceM }
        spacing: Theme.spaceM

        Rectangle {
            implicitWidth: 52
            implicitHeight: 52
            radius: 26
            color: banner.ink
            GlyphIcon {
                anchors.centerIn: parent
                width: 30
                height: 30
                name: banner.glyph
                tint: Theme.accentInk
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: banner.title
                color: banner.ink
                font.pixelSize: 21
                font.weight: Font.DemiBold
                wrapMode: Text.WordWrap
            }
            AppText {
                Layout.fillWidth: true
                visible: text !== ""
                text: banner.body
            }
        }
        RowLayout {
            id: buttons
            spacing: Theme.spaceS
        }
    }
}
