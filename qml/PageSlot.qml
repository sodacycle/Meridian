import QtQuick

Item {
    id: slot

    required property string page
    required property var owner
    readonly property string guidePage: page
    readonly property bool popped: owner.poppedPage === page

    parent: popped ? owner.popHost : owner.stage
    anchors.fill: parent
    visible: popped || owner.page === page
}
