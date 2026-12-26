import QtQuick
import QtQuick.Controls
import Meridian

Rectangle {
    id: credit

    property var picture: null
    property bool overlay: false
    readonly property string tip: leads ? qsTr("Who made this picture, and its licence. Opens the page it came from in your web browser.") : ""
    readonly property string text: !picture ? "" : picture.mine ? qsTr("Your own picture") : qsTr("Photo: %1", "who made it and the licence").arg(picture.credit)
    readonly property bool leads: picture !== null && picture.page !== ""

    implicitHeight: label.implicitHeight + (overlay ? 6 : 0)
    color: overlay ? "#b3080d11" : "transparent"
    activeFocusOnTab: leads && !overlay
    Accessible.role: leads ? Accessible.Link : Accessible.StaticText
    Accessible.name: text
    Accessible.description: tip
    Accessible.onPressAction: open()

    function open() { if (leads) Qt.openUrlExternally(picture.page) }
    Keys.onReturnPressed: open()

    Text {
        id: label
        anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: credit.overlay ? 6 : 0 }
        text: credit.text
        textFormat: Text.PlainText
        color: credit.overlay ? "#e6edf2" : Theme.textSoft
        font.pixelSize: credit.overlay ? 11 : Theme.textS
        font.underline: credit.leads && area.containsMouse || credit.activeFocus
        elide: credit.overlay ? Text.ElideMiddle : Text.ElideRight
        wrapMode: credit.overlay ? Text.NoWrap : Text.WordWrap
        maximumLineCount: credit.overlay ? 1 : 4
    }
    MouseArea {
        id: area
        anchors.fill: parent
        enabled: credit.leads
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: credit.open()
    }
}
