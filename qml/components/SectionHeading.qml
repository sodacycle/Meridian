import QtQuick
import Meridian

Text {
    color: Theme.text
    font.pixelSize: Theme.textL
    font.weight: Font.DemiBold
    wrapMode: Text.WordWrap
    textFormat: Text.PlainText
    Accessible.role: Accessible.Heading
    Accessible.name: text
}
