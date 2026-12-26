import QtQuick
import Meridian

Row {
    id: picker

    required property var plan
    spacing: 0

    MenuButton {
        width: 36
        height: 36
        glyph: "back"
        label: qsTr("The night before")
        tip: picker.plan.nightOffset > 0 ? qsTr("Shows the night before this one.") : qsTr("This is tonight. Nights that are over cannot be planned.")
        showLabel: false
        enabled: picker.plan.nightOffset > 0
        onClicked: picker.plan.nightOffset--
    }
    AppText {
        property string tip: qsTr("The night you are looking at. The times and heights on this page are for this night.")
        Accessible.description: tip
        width: 104
        height: 36
        text: picker.plan.nightLabel()
        font.weight: Font.DemiBold
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    MenuButton {
        width: 36
        height: 36
        glyph: "forward"
        label: qsTr("The next night")
        tip: picker.plan.nightOffset < 366 ? qsTr("Shows the night after this one.") : qsTr("Meridian looks up to a year ahead, so this is the last night.")
        showLabel: false
        enabled: picker.plan.nightOffset < 366
        onClicked: picker.plan.nightOffset++
    }
}
