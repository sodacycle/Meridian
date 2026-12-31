import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import QtQuick.Window
import Meridian

Item {
    id: tips

    required property var shell
    required property Item host
    property string page: ""

    signal pageWanted(string page)
    signal turnedOff()
    signal closed()

    property var    reached: ({})
    property var    begun: ({})
    property string again: ""
    property string hidden: ""

    property var guides: [ready, photos, glow, create, tonight, tools]
    readonly property var guide: guideFor(page)
    readonly property string home: guide && guide.home ? guide.home : page
    readonly property bool started: begun[page] === true
    readonly property bool wanted: guide !== null
                                   && (started || (hidden !== page && !isSeen("guides-off") && !isSeen("guide-" + page)))
    readonly property var all: wanted ? guide.steps(page) : []
    readonly property var steps: all.filter(function(s) { return s.when !== false })
    readonly property var usable: steps.filter(function(s) { return !missing[s.key] })
    readonly property int at: { for (var i = 0; i < usable.length; i++) if (usable[i].key === reached[page]) return i; return -1 }
    readonly property var  step: at >= 0 ? usable[at] : null
    readonly property bool shown: step !== null
    readonly property bool opening: shown && !started && step.lead !== true && step.over !== true
    readonly property string goal: opening ? goalOf(page) : ""
    readonly property string part: step ? step.part || "" : ""
    readonly property var  parts: {
        var names = []
        all.forEach(function(s) { if (s.part && names.indexOf(s.part) < 0) names.push(s.part) })
        return names
    }
    readonly property var  inPart: usable.filter(function(s) { return (s.part || "") === part })
    readonly property string place: page + "/" + part
    property var numbered: ({ place: "", keys: [] })
    property string candidate: ""
    readonly property var  numbers: numbered.place === place ? numbered.keys : numbersNow()
    readonly property int  number: step ? numbers.indexOf(step.key) + 1 : 0
    readonly property int  count: usable.length
    readonly property bool last: at === usable.length - 1
    readonly property bool waiting: last && step !== null && (step.waits === true || step.busy === true)
    readonly property string pointsAt: !step || opening ? "" : step.menu || step.next || ""
    readonly property alias target: outline.target

    property var missing: ({})
    property var known: ({ page: "", busy: {}, done: {} })
    property int doubts: 0
    property int reveals: 0

    ReadyGuide   { id: ready;   shell: tips.shell }
    PhotosGuide  { id: photos;  shell: tips.shell }
    GlowGuide    { id: glow;    shell: tips.shell }
    CreateGuide  { id: create;  shell: tips.shell }
    TonightGuide { id: tonight; shell: tips.shell }
    ToolsGuide   { id: tools;   shell: tips.shell }

    function guideFor(page) {
        for (var i = 0; i < guides.length; i++) if (guides[i].pages.concat(guides[i].topics || []).indexOf(page) >= 0) return guides[i]
        return null
    }
    function has(page) { return guideFor(page) !== null }
    function goalOf(page) { var from = guideFor(page); return from && from.goal ? from.goal(page) : "" }
    function numbersNow() {
        return inPart.filter(function(s) { return s.busy !== true && s.lead !== true }).map(function(s) { return s.key })
    }
    function keepNumbers() {
        if (!step || opening || numbered.place === place) return
        var keys = numbersNow()
        if (keys.length === 0) return
        var seen = place + ":" + keys.join()
        if (seen === candidate) numbered = { place: place, keys: keys }
        else {
            candidate = seen
            looker.restart()
        }
    }
    function clearNumbers() {
        numbered = { place: "", keys: [] }
        candidate = ""
    }
    function setBegun(on) {
        clearNumbers()
        var next = Object.assign({}, begun)
        next[page] = on
        begun = next
    }
    function isSeen(name) { return appSettings.tipsSeen.indexOf(name) >= 0 }
    function remember(name) { if (!isSeen(name)) appSettings.tipsSeen = appSettings.tipsSeen.concat([name]) }

    function move(key) {
        var next = Object.assign({}, reached)
        next[page] = key
        reached = next
        doubts = 0
        reveals = 2
        looker.restart()
    }
    function next() { if (last) finish(); else move(usable[at + 1].key) }
    function back() { if (at > 0) move(usable[at - 1].key) }
    function finish() {
        if (step && step.lead) hidden = page
        else {
            remember("guide-" + page)
            remember("done-" + page)
        }
        setBegun(false)
        forget()
        closed()
    }
    function pause() {
        if (step && step.lead) hidden = page
        else remember("guide-" + page)
        setBegun(false)
        outline.target = null
        known = { page: "", busy: {}, done: {} }
        closed()
    }
    function begin() {
        setBegun(true)
        reveals = 2
        looker.restart()
    }
    function goPart(name) {
        var first = usable.find(function(s) { return s.part === name })
        if (!first) return
        move(first.key)
        if (!started) begin()
    }
    function forget() {
        var next = Object.assign({}, reached)
        delete next[page]
        reached = next
        outline.target = null
        known = { page: "", busy: {}, done: {} }
    }
    function turnOff() {
        remember("guides-off")
        pause()
        turnedOff()
    }
    function toggle() {
        if (shown && !opening) pause()
        else start()
    }
    function start() {
        if (opening) { begin(); return }
        if (started) return
        hidden = ""
        var halfway = reached[page] !== undefined
        if (!halfway) again = page
        setBegun(true)
        look()
        if (!halfway && usable.length > 0) move(usable[0].key)
        settle()
    }
    function showPage() {
        var to = step.next
        if (last && !step.lead) finish()
        pageWanted(to)
    }

    function firstFrom(index) {
        for (var i = Math.max(0, index); i < usable.length; i++) if (usable[i].done !== true) return usable[i].key
        return usable[usable.length - 1].key
    }
    function settle() {
        if (!wanted || usable.length === 0) {
            outline.target = null
            return
        }
        var fresh = known.page !== page
        var now = { page: page, busy: {}, done: {} }
        var urgent = ""
        usable.forEach(function(s) {
            now.busy[s.key] = s.busy === true || s.arrived === true
            now.done[s.key] = s.done === true
            if (s.busy === true && (fresh || !known.busy[s.key])) urgent = s.key
            else if (s.arrived === true && !fresh && !known.busy[s.key]) urgent = s.key
        })
        var here = reached[page]
        var before = known
        known = now
        if (urgent !== "") { if (urgent !== here) move(urgent); return }
        if (at < 0) {
            var order = all.map(function(s) { return s.key })
            var past = order.indexOf(here)
            var place = usable.findIndex(function(s) { return order.indexOf(s.key) > past })
            move(firstFrom(place < 0 ? usable.length : place))
        }
        else if (step.done === true && (fresh ? again !== page : before.done[step.key] === false)) move(firstFrom(at + 1))
    }

    function slot() {
        for (var i = 0; i < host.children.length; i++) {
            var child = host.children[i]
            if (child.guidePage === home && child.visible) return child
        }
        return null
    }
    function find(root, names) {
        var found = {}
        var items = [root]
        while (items.length > 0) {
            var item = items.pop()
            if (!item.visible) continue
            if (item.objectName !== "" && names[item.objectName] && item.width > 0 && item.height > 0) found[item.objectName] = item
            for (var i = 0; i < item.children.length; i++) items.push(item.children[i])
        }
        return found
    }
    function look() {
        if (!wanted) { outline.target = null; return }
        var root = slot()
        if (!root) { outline.target = null; return }
        var names = {}
        steps.forEach(function(s) { [].concat(s.point || []).forEach(function(name) { names[name] = true }) })
        var found = find(root, names)
        var gone = {}
        var target = null
        steps.forEach(function(s) {
            var points = [].concat(s.point || [])
            if (points.length === 0) return
            var first = points.find(function(name) { return found[name] !== undefined })
            if (first === undefined) gone[s.key] = true
            else if (s.key === reached[page]) target = found[first]
        })
        var here = reached[page]
        if (here && gone[here] && !missing[here] && doubts < 1) {
            doubts++
            delete gone[here]
            looker.restart()
        }
        else doubts = 0
        if (JSON.stringify(gone) !== JSON.stringify(missing)) missing = gone
        keepNumbers()
        outline.target = target
        if (target && reveals > 0) {
            reveals--
            reveal(target)
            if (reveals > 0) looker.restart()
        }
    }
    function reveal(item) {
        for (var view = item.parent; view && view !== host; view = view.parent) {
            if (view.contentItem === undefined || view.contentY === undefined || view.contentHeight <= view.height) continue
            var top = item.mapToItem(view.contentItem, 0, 0).y
            var room = Math.min(70, Math.max(0, (view.height - item.height) / 2))
            if (top - 8 >= view.contentY && top + item.height + 8 <= view.contentY + view.height) continue
            var y = item.height + 16 > view.height || top - 8 < view.contentY ? top - room : top + item.height + room - view.height
            view.contentY = Math.max(0, Math.min(view.contentHeight - view.height, y))
        }
    }

    onPageChanged: {
        again = ""
        hidden = ""
        clearNumbers()
        missing = ({})
        outline.target = null
        known = { page: "", busy: {}, done: {} }
        reveals = 2
        Qt.callLater(look)
        Qt.callLater(settle)
    }
    onUsableChanged: Qt.callLater(settle)
    onStepsChanged: looker.start()
    onWantedChanged: { looker.start(); Qt.callLater(settle) }
    Component.onCompleted: { looker.start(); Qt.callLater(settle) }

    Connections {
        target: appSettings
        function onTipsSeenChanged() { if (appSettings.tipsSeen.length === 0) { tips.reached = ({}); tips.begun = ({}); tips.hidden = "" } }
    }

    Timer { id: looker; interval: 250; onTriggered: tips.look() }
    Connections {
        target: tips.wanted ? tips.Window.window : null
        function onAfterAnimating() {
            outline.follow()
            if (!looker.running) looker.start()
        }
    }

    GuideOutline {
        id: outline
        parent: tips.host
        z: 100
        shown: tips.shown && !tips.opening
    }

    Shortcut {
        sequences: ["Escape"]
        enabled: tips.shown && !board.lifted && tips.step.busy !== true
        onActivated: tips.pause()
    }

    visible: shown
    implicitHeight: shown ? lines.implicitHeight + (lines.narrow ? Theme.spaceS : 2 * Theme.spaceS) : 0

    Rectangle {
        id: board
        readonly property string keepClear: "always"
        readonly property bool lifted: tips.shown && tips.step.over === true
        parent: lifted ? T.Overlay.overlay : tips
        x: lifted ? tips.mapToItem(null, 0, 0).x : 0
        y: lifted ? tips.mapToItem(null, 0, 0).y : 0
        z: lifted ? 1000 : 0
        width: tips.width
        height: tips.height
        visible: tips.shown
        enabled: !lifted
        color: Theme.accentTint
        Accessible.role: Accessible.Grouping
        Accessible.name: title.text + ". " + body.text

        Rectangle {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 1
            color: Theme.accentLow
        }

        GridLayout {
            id: lines
            readonly property real others: {
                var sum = 0
                for (var i = 0; i < buttons.children.length; i++) {
                    var one = buttons.children[i]
                    if (one !== offButton && one.visible) sum += one.implicitWidth + (sum > 0 ? buttons.spacing : 0)
                }
                return sum
            }
            readonly property real together: others + buttons.spacing + offButton.implicitWidth
            readonly property bool narrow: board.width - together < 460
            readonly property bool parted: narrow && partRow.visible && title.implicitWidth + columnSpacing + together > width
            readonly property bool stacked: narrow && (parted ? others + columnSpacing + 220 > width : title.implicitWidth + columnSpacing + together > width)
            anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter
                      leftMargin: Theme.spaceL; rightMargin: Theme.spaceM }
            columns: 2
            columnSpacing: Theme.spaceM
            rowSpacing: 2

            AppText {
                id: title
                objectName: "tipsTitle"
                Layout.row: 0
                Layout.column: 0
                Layout.columnSpan: lines.stacked ? 2 : 1
                Layout.fillWidth: true
                text: !tips.step ? "" : tips.opening ? qsTr("New here?")
                    : (tips.step.done === true ? "\u2713 " : "")
                      + (tips.number > 0 && tips.numbers.length > 1 ? qsTr("%1 (%2 of %3)", "title of a tip, its number, and how many there are")
                                                  .arg(tips.step.title).arg(tips.number).arg(tips.numbers.length)
                                                : tips.step.title)
                color: Theme.accentHigh
                font.weight: Font.DemiBold
                lineHeight: lines.narrow ? 1.1 : 1.25
            }
            AppText {
                id: body
                objectName: "tipsBody"
                Layout.row: 1
                Layout.column: 0
                Layout.columnSpan: lines.narrow ? 2 : 1
                Layout.fillWidth: true
                text: !tips.step ? "" : tips.opening ? tips.goal : tips.step.body
                font.pixelSize: Theme.textS
                lineHeight: lines.narrow ? 1.1 : 1.25
            }
            RowLayout {
                id: buttons
                visible: !board.lifted
                Layout.row: lines.stacked ? 2 : 0
                Layout.column: lines.stacked ? 0 : 1
                Layout.columnSpan: lines.stacked ? 2 : 1
                Layout.rowSpan: lines.narrow ? 1 : 2
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                spacing: Theme.spaceXs
                AppButton {
                    id: offButton
                    objectName: "tipsOff"
                    visible: !lines.parted
                    quiet: true
                    text: qsTr("Turn off guides")
                    tip: qsTr("Guides no longer open by themselves. Guide, at the top of a page, still opens one.")
                    onClicked: tips.turnOff()
                }
                AppButton {
                    objectName: "tipsBack"
                    quiet: true
                    visible: tips.at > 0 && !tips.opening
                    text: qsTr("Back", "show the previous step")
                    tip: qsTr("Shows the step before this one. Nothing on the page is undone.")
                    onClicked: tips.back()
                }
                AppButton {
                    objectName: "tipsShow"
                    visible: tips.step !== null && !tips.opening && tips.step.next !== undefined
                    text: qsTr("Show me")
                    tip: qsTr("Opens the page this step is about.")
                    onClicked: tips.showPage()
                }
                AppButton {
                    objectName: "tipsNext"
                    visible: !tips.opening
                    enabled: !tips.waiting
                    text: tips.last && !tips.waiting ? qsTr("Got it") : qsTr("Next", "show the next tip")
                    tip: tips.waiting ? qsTr("The guide goes on by itself when you have done this step on the page.")
                       : !tips.last ? qsTr("Shows the next step. It does not press anything for you.")
                       : tips.step && tips.step.lead === true ? qsTr("Puts the guide away for now.") : qsTr("Closes the guide. It gets a tick in the list in Help.")
                    onClicked: tips.next()
                }
                AppButton {
                    objectName: "tipsClose"
                    quiet: true
                    visible: !tips.opening && (!tips.last || tips.waiting)
                    text: "\u2715"
                    Accessible.name: qsTr("Close this guide")
                    tip: qsTr("Puts the guide away. Guide, at the top of the page, opens it again at this step. Keyboard: Escape.")
                    onClicked: tips.pause()
                }
                AppButton {
                    objectName: "tipsLater"
                    visible: tips.opening
                    text: qsTr("Not now")
                    tip: qsTr("Puts the guide away. Guide, at the top of the page, opens it when you want it.")
                    onClicked: tips.pause()
                }
                AppButton {
                    objectName: "tipsBegin"
                    visible: tips.opening
                    primary: true
                    text: qsTr("Show me how")
                    tip: qsTr("Leads you through this page one step at a time. You press every button yourself.")
                    onClicked: tips.begin()
                }
            }
            Flow {
                id: partRow
                objectName: "tipsParts"
                visible: tips.parts.length > 1 && !board.lifted
                Layout.row: 3
                Layout.column: 0
                Layout.columnSpan: 2
                Layout.fillWidth: true
                Layout.topMargin: 2
                spacing: Theme.spaceXs
                Repeater {
                    model: tips.parts
                    T.AbstractButton {
                        id: partButton
                        required property string modelData
                        required property int index
                        readonly property bool here: !tips.opening && modelData === tips.part
                        objectName: "part-" + index
                        width: partName.implicitWidth + 16
                        height: 24
                        enabled: tips.usable.some(function(s) { return s.part === modelData })
                        hoverEnabled: true
                        text: modelData
                        property string tip: !enabled ? qsTr("There is nothing to do in this part yet.") : here ? qsTr("You are in this part of the guide.") : qsTr("Goes straight to this part of the guide.")
                        Accessible.description: tip
                        Accessible.name: text
                        Accessible.checked: here
                        Keys.onReturnPressed: click()
                        onClicked: tips.goPart(modelData)
                        contentItem: AppText {
                            id: partName
                            text: partButton.text
                            color: !partButton.enabled ? Theme.lineStrong : partButton.here ? Theme.accentHigh : Theme.text
                            font.pixelSize: Theme.textS
                            font.weight: partButton.here ? Font.DemiBold : Font.Normal
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            radius: 12
                            color: partButton.hovered ? Theme.surfaceTop : "transparent"
                            border.width: partButton.here ? 1 : 0
                            border.color: Theme.accentLow
                            FocusRing { shown: partButton.visualFocus; anchors.margins: 0 }
                        }
                    }
                }
                AppButton {
                    objectName: "tipsOffBelow"
                    visible: lines.parted
                    height: 24
                    font.pixelSize: Theme.textS
                    quiet: true
                    text: offButton.text
                    tip: offButton.tip
                    onClicked: tips.turnOff()
                }
            }
        }
    }
}
