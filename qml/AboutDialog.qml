import QtQuick
import QtQuick.Controls
import Meridian

AppDialog {
    id: root
    title: qsTr("About Meridian")

    contentItem: Column {
        spacing: 0

        Row {
            width: parent.width
            spacing: 12

            Image {
                source: "qrc:/qt/qml/Meridian/resources/meridian.svg"
                width: 56; height: 56
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: true
                anchors.verticalCenter: parent.verticalCenter
            }

            Column {
                spacing: 4
                anchors.verticalCenter: parent.verticalCenter

                Text {
                    text: "Meridian"
                    font.pixelSize: 22; font.bold: true
                    color: window.sysPal.windowText
                }
                Rectangle {
                    width: versionLabel.implicitWidth + 16; height: 22
                    radius: 11
                    color: window.sysPal.highlight

                    Text {
                        textFormat: Text.PlainText
                        id: versionLabel
                        anchors.centerIn: parent
                        text: "v" + Qt.application.version
                        property string tip: qsTr("The version of Meridian you are using.")
                        Accessible.description: tip
                        color: window.sysPal.highlightedText
                        font.pixelSize: 12; font.bold: true
                    }
                }
            }
        }
        Item { width: 1; height: 14 }

        Rectangle {
            width: parent.width; height: 1
            color: window.sysPal.mid
        }
        Item { width: 1; height: 14 }

        Text {
            width: parent.width
            text: qsTr("Meridian copies the photos from your telescope, sorts them so they can be stacked, and helps you turn them into one clear picture. It also shows what is worth looking at tonight.")
            color: window.sysPal.windowText
            font.pixelSize: 13
            wrapMode: Text.WordWrap
            lineHeight: 1.4
        }
        Item { width: 1; height: 18 }

        Grid {
            width: parent.width
            columns: 2
            columnSpacing: 16
            rowSpacing: 8

            Text { text: qsTr("Creator");         color: window.sysPal.placeholderText; font.pixelSize: 13 }
            Text { text: "sodacycle";       color: window.sysPal.windowText;      font.pixelSize: 13 }

            Text { text: qsTr("Version");         color: window.sysPal.placeholderText; font.pixelSize: 13 }
            Text { textFormat: Text.PlainText; property string tip: qsTr("The version of Meridian you are using."); Accessible.description: tip; text: Qt.application.version; color: window.sysPal.windowText;      font.pixelSize: 13 }

            Text { text: qsTr("Initial Release"); color: window.sysPal.placeholderText; font.pixelSize: 13 }
            Text { text: qsTr("April 2026");      color: window.sysPal.windowText;      font.pixelSize: 13 }

            Text { text: qsTr("Platform");        color: window.sysPal.placeholderText; font.pixelSize: 13 }
            Text { text: "Linux · Windows · macOS (Qt 6)";
                   color: window.sysPal.windowText; font.pixelSize: 13 }
        }
        Item { width: 1; height: 18 }

        Rectangle {
            width: parent.width; height: 1
            color: window.sysPal.mid
        }
        Item { width: 1; height: 12 }

        Row {
            spacing: 8

            Text {
                text: qsTr("Source:")
                color: window.sysPal.placeholderText
                font.pixelSize: 13
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                text: "<a href='https://github.com/sodacycle/Meridian'>" +
                      "github.com/sodacycle/Meridian</a>"
                textFormat: Text.RichText
                property string tip: qsTr("Opens this page in your web browser.")
                Accessible.description: tip
                font.pixelSize: 13
                color: window.sysPal.windowText
                onLinkActivated: function(link) { Qt.openUrlExternally(link) }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }
        }

        Item { width: 1; height: 8 }

        Text {
            width: parent.width
            text: qsTr("Data:") + " <a href='https://github.com/mattiaverga/OpenNGC'>OpenNGC</a> (Mattia Verga, CC BY-SA 4.0), "
                  + "<a href='https://science.nasa.gov/earth/earth-observatory/earth-at-night/maps'>Black Marble</a> (NASA Earth Observatory)"
            textFormat: Text.RichText
            property string tip: qsTr("Where the names of objects and the map of city lights come from. Opens the page in your web browser.")
            Accessible.description: tip
            wrapMode: Text.WordWrap
            font.pixelSize: 13
            color: window.sysPal.windowText
            onLinkActivated: function(link) { Qt.openUrlExternally(link) }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
        }
        Item { width: 1; height: 20 }
        AppButton { anchors.right: parent.right; text: qsTr("Close"); tip: qsTr("Closes this window. Keyboard: Escape."); primary: true; onClicked: root.close() }
    }
}
