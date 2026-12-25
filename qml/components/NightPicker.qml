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
        showLabel: false
        enabled: picker.plan.nightOffset > 0
        onClicked: picker.plan.nightOffset--
    }
    AppText {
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
        showLabel: false
        enabled: picker.plan.nightOffset < 366
        onClicked: picker.plan.nightOffset++
    }
}
