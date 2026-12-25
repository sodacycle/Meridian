import QtQuick
import Meridian

Text {
    property bool soft: false

    color: soft ? Theme.textSoft : Theme.text
    font.pixelSize: Theme.textM
    lineHeight: 1.25
    wrapMode: Text.WordWrap
    textFormat: Text.PlainText
}
