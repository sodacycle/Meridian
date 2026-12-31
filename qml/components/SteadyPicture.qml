import QtQuick

Item {
    id: picture

    property string file: ""
    property string source: ""
    property bool failed: false
    property int turn: 0
    readonly property Image front: turn ? second : first
    readonly property Image back: turn ? first : second
    readonly property size sourceSize: front.sourceSize
    readonly property bool ready: front.status === Image.Ready
    readonly property bool loading: back.status === Image.Loading
    readonly property bool current: ready && front.asked === source

    signal arrived()

    function load() {
        if (source === "") {
            first.asked = ""
            second.asked = ""
            failed = false
        } else if (current) {
            back.asked = ""
        } else if (!loading) {
            back.asked = source
        }
    }
    function landed(half) {
        if (half !== back || half.asked === "" || (half.status !== Image.Ready && half.status !== Image.Error)) return
        failed = half.status === Image.Error
        turn = 1 - turn
        back.asked = ""
        if (!failed) arrived()
        if (front.asked !== source) Qt.callLater(load)
    }

    onSourceChanged: Qt.callLater(load)
    onFileChanged: {
        first.asked = ""
        second.asked = ""
        failed = false
        Qt.callLater(load)
    }

    Image {
        id: first
        property string asked: ""
        anchors.fill: parent
        visible: picture.turn === 0
        source: asked
        fillMode: Image.Stretch
        smooth: picture.smooth
        mipmap: true
        asynchronous: true
        cache: false
        onStatusChanged: picture.landed(this)
    }
    Image {
        id: second
        property string asked: ""
        anchors.fill: parent
        visible: picture.turn === 1
        source: asked
        fillMode: Image.Stretch
        smooth: picture.smooth
        mipmap: true
        asynchronous: true
        cache: false
        onStatusChanged: picture.landed(this)
    }
}
