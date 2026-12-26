import QtQuick
import Meridian

Row {
    id: picker

    required property var plan
    readonly property var shown: plan.nightDate(plan.nightOffset)
    readonly property int ahead: (shown.getFullYear() - plan.tonightDate.getFullYear()) * 12 + shown.getMonth() - plan.tonightDate.getMonth()
    spacing: 0

    function step(by) {
        var to = ahead + by
        var day = new Date(plan.tonightDate.getFullYear(), plan.tonightDate.getMonth() + to, 15)
        plan.nightOffset = to <= 0 ? 0 : plan.daysFromTonight(day.getFullYear(), day.getMonth() + 1, 15)
    }

    MenuButton {
        objectName: "monthBefore"
        width: 36
        height: 36
        glyph: "back"
        label: qsTr("The month before")
        tip: picker.plan.nightOffset > 0 ? qsTr("Shows the month before this one.") : qsTr("This is the current month. Months that are over cannot be planned.")
        showLabel: false
        enabled: picker.plan.nightOffset > 0
        onClicked: picker.step(-1)
    }
    AppText {
        property string tip: qsTr("The list is worked out for the middle of this month.")
        Accessible.description: tip
        width: 132
        height: 36
        text: { picker.plan.clockRevision; return picker.shown.toLocaleDateString(Qt.locale(), qsTr("MMMM yyyy", "date format: month and year")) }
        font.weight: Font.DemiBold
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    MenuButton {
        objectName: "monthAfter"
        width: 36
        height: 36
        glyph: "forward"
        label: qsTr("The next month")
        tip: picker.ahead < 11 ? qsTr("Shows the month after this one.") : qsTr("Meridian looks up to a year ahead, so this is the last month.")
        showLabel: false
        enabled: picker.ahead < 11
        onClicked: picker.step(1)
    }
}
