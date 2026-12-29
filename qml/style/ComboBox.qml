import QtQuick
import QtQuick.Templates as T
import Meridian

T.ComboBox {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight, implicitContentHeight + topPadding + bottomPadding)
    leftPadding: 10
    rightPadding: 28
    font.pixelSize: Theme.textS

    delegate: T.ItemDelegate {
        id: option
        required property var model
        required property int index
        width: ListView.view ? ListView.view.width : 0
        height: 32
        leftPadding: 10
        rightPadding: 10
        highlighted: control.highlightedIndex === index
        contentItem: Text {
            textFormat: Text.PlainText
            text: control.textRole !== "" ? (option.model[control.textRole] ?? option.model.modelData?.[control.textRole] ?? "")
                                          : (option.model.modelData ?? "")
            font: control.font
            color: Theme.text
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle { radius: 4; color: option.highlighted ? Theme.surfaceTop : "transparent" }
    }
    indicator: Text {
        x: control.width - width - 10
        y: (control.height - height) / 2
        text: "▾"
        color: control.enabled ? Theme.textSoft : Theme.lineStrong
        font.pixelSize: 12
    }
    contentItem: Text {
        textFormat: Text.PlainText
        text: control.displayText
        font: control.font
        color: control.enabled ? Theme.text : Theme.lineStrong
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        implicitWidth: 120
        implicitHeight: 32
        radius: Theme.radiusS
        color: control.hovered && control.enabled ? Theme.surfaceTop : Theme.surfaceHigh
        border.width: control.visualFocus ? Theme.focusWidth : 1
        border.color: control.visualFocus ? Theme.focus : Theme.line
    }
    popup: T.Popup {
        y: control.height + 2
        width: control.width
        height: Math.min(contentItem.implicitHeight + 8, 320)
        padding: 4
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.delegateModel
            currentIndex: control.highlightedIndex
            T.ScrollBar.vertical: AppScrollBar { policy: T.ScrollBar.AsNeeded }
        }
        background: Rectangle { radius: Theme.radiusS; color: Theme.surfaceHigh; border.color: Theme.lineStrong }
    }
}
