import QtQuick
import QtQuick.Controls
import Meridian

ApplicationWindow {
    id: window
    width: 800
    height: 600
    visible: true

    property alias tips: tips
    property alias page: tips.page
    property alias host: host
    property alias question: question
    property alias list: list
    property alias field: field
    property bool picked: false
    property bool split: false
    property bool job: false
    property bool ready: false
    property bool empty: false
    property bool extra: false
    property bool away: false
    property bool second: true
    property var wanted: []
    property int turnedOff: 0

    QtObject {
        id: words
        property var shell
        readonly property var pages: ["one", "two", "none"]
        function goal(page) { return "At the end, it is done." }
        function steps(page) {
            var first = window.split ? "First part" : "", second = window.split ? "Second part" : ""
            if (page === "none") return [{ key: "gone", title: "Gone", body: "Gone", point: "nowhere" }]
            if (page === "two") return [{ key: "only", title: "Only", body: "Only one step", point: "other" }]
            return window.empty ? [
                { key: "empty", title: "Nothing yet", body: "Bring something first", next: "two", lead: true }
            ] : [
                { key: "pick", part: first,   title: "Pick",   body: "Pick one",      point: "first", done: window.picked },
                { key: "second", part: first, title: "Second", body: "Second thing",  point: "second" },
                { key: "extra", part: first,  title: "Extra",  body: "Only at times", point: "far", when: window.extra },
                { key: "absent", part: first, title: "Absent", body: "Never there",   point: "absent" },
                { key: "ask",    title: "Asks",   body: "A question",    busy: question.opened, when: question.opened, over: true },
                { key: "far", part: second,    title: "Far",    body: "Far down",      point: ["absent", "far"] },
                { key: "go", part: second,     title: "Go",     body: "Press it",      point: "second", done: window.job },
                { key: "wait",   title: "Wait",   body: "It is running", when: window.job, busy: window.job },
                { key: "result", part: window.split ? "Later" : "", title: "Result", body: "It is there",   when: window.ready && !window.job, arrived: window.ready && !window.job },
                { key: "end", part: second,    title: "End",    body: "That was all",  next: "two" }
            ]
        }
    }

    SectionTips {
        id: tips
        width: parent.width
        height: implicitHeight
        shell: null
        host: host
        guides: [words]
        onPageWanted: function(page) { window.wanted = window.wanted.concat([page]) }
        onTurnedOff: window.turnedOff++
    }

    Item {
        id: host
        anchors { left: parent.left; right: parent.right; top: tips.bottom; bottom: parent.bottom }

        Item {
            readonly property string guidePage: "one"
            anchors.fill: parent
            visible: tips.page === "one" && !window.away
            Flickable {
                id: list
                anchors.fill: parent
                contentHeight: 2000
                clip: true
                Rectangle { objectName: "first"; x: 30; y: 20; width: 120; height: 40 }
                Row {
                    objectName: "second"
                    visible: window.second
                    x: 30
                    y: 100
                    Rectangle { width: 60; height: 40 }
                    Rectangle { width: 60; height: 40 }
                }
                TextField { id: field; objectName: "field"; x: 300; y: 20; width: 120 }
                Rectangle { objectName: "absent"; visible: false; width: 50; height: 50 }
                Rectangle { objectName: "far"; x: 30; y: 1500; width: 120; height: 40 }
            }
        }
        Item {
            readonly property string guidePage: "two"
            anchors.fill: parent
            visible: tips.page === "two"
            Rectangle { objectName: "other"; width: 80; height: 30 }
        }
        Item {
            readonly property string guidePage: "none"
            anchors.fill: parent
            visible: tips.page === "none"
        }
    }

    Dialog { id: question; modal: true; anchors.centerIn: parent; width: 200; height: 120 }
}
