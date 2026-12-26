import QtQuick

QtObject {
    id: guide

    property var shell

    readonly property var pages: ["best", "moving", "all", "plan", "view", "sky"]

    function goal(page) {
        return page === "best"   ? qsTr("At the end, you have something good to photograph in your plan.")
             : page === "moving" ? qsTr("At the end, you know which planets and comets are up, and one of them is in your plan.")
             : page === "all"    ? qsTr("At the end, you have found the object you want and put it in your plan.")
             : page === "plan"   ? qsTr("At the end, a night is planned: what to photograph, and from when to when.")
             : page === "view"   ? qsTr("At the end, Meridian leaves out what trees and houses hide from you.")
                                 : qsTr("At the end, you can find your way around the sky of any night.")
    }
    function steps(page) {
        return page === "best" ? picks(false) : page === "moving" ? picks(true) : page === "all" ? all()
             : page === "plan" ? plan() : page === "view" ? view() : page === "sky" ? sky() : []
    }

    function adding(part) {
        var chosen = shell.plan.selectedObj, planned = shell.plan.selectedPlanned
        return [
            { key: "read", part: part, title: qsTr("Read about it"), point: "objectDetail", when: chosen !== null,
              body: !chosen ? "" : chosen.type === "Comet" ? qsTr("Photograph it in one night, because it moves between the stars.")
                  : chosen.type === "Planet" || chosen.type === "Moon" ? qsTr("It is very bright, so a short video or a few short photos are enough.")
                  : appSettings.advanced ? qsTr("The panel says how many hours of photos to aim for. Further down, it draws the object's path across your sky.")
                                         : qsTr("The panel says what it is and how many hours of photos to aim for.") },
            { key: "add", part: part, title: qsTr("Add it to your plan"), point: "planObject", when: chosen !== null, done: planned,
              body: qsTr("Press Add to plan at the bottom of the panel. The night is: %1.", "%1 is a night, such as Tonight or Fri 5 Dec").arg(shell.plan.nightLabel()) },
            { key: "end", part: part, title: qsTr("Give it a time"), next: "plan", when: shell.hasLocation,
              body: planned ? qsTr("It is in your plan. Next, set its times under Plan ahead.") : qsTr("Under Plan ahead, you choose the night and the times.") }
        ]
    }

    function picks(moving) {
        var choose = qsTr("Choose"), placed = shell.hasLocation
        return [
            { key: "place", part: choose, title: qsTr("Say where you are"), point: "findPlace", when: !placed, lead: true,
              body: qsTr("Press Find my location in the middle of the page, or Enter it myself beside it. A nearby town is close enough.") },
            { key: "month", part: choose, title: qsTr("Choose the month"), point: "pickMonth", when: placed,
              body: qsTr("The arrows at the top change the month. The list shows what suits it.") },
            { key: "night", part: choose, title: qsTr("Choose the night"), point: "pickNight", when: placed,
              body: moving ? qsTr("The arrows at the top change the night. Planets and comets move from night to night.")
                           : qsTr("The arrows beside the month change the night.") },
            { key: "none", part: choose, title: qsTr("Nothing is up"), point: "picksEmpty", when: placed,
              body: moving ? qsTr("Try another night with the arrows at the top.") : qsTr("Try another month with the arrows at the top.") },
            { key: "choose", part: choose, title: qsTr("Choose an object"), point: "picksGrid", when: placed, done: shell.plan.selectedObj !== null,
              body: moving ? qsTr("Click a card to read about it. The brightest ones come first.") : qsTr("Click a card to read about it. The best ones come first.") }
        ].concat(adding(qsTr("Add it to your plan")))
    }

    function all() {
        var find = qsTr("Find it"), placed = shell.hasLocation
        return [
            { key: "place", part: find, title: qsTr("Say where you are"), point: "setPlace", when: !placed, lead: true,
              body: qsTr("Press Set my location in the middle of the page. A nearby town is close enough.") },
            { key: "night", part: find, title: qsTr("Choose the night"), point: "allNight", when: placed,
              body: qsTr("The arrows at the top change the night. The list shows what is up then.") },
            { key: "search", part: find, title: qsTr("Search"), point: "objectSearch", when: placed,
              body: qsTr("Type a name in the box above the list, such as M 31.") },
            { key: "hidden", part: find, title: qsTr("Leave out what is hidden"), point: "moreFilters", when: placed && appSettings.advanced,
              body: qsTr("Above the list, Only my view leaves out what trees and houses hide.") },
            { key: "sort", part: find, title: qsTr("Sort the list"), point: "listHeads", when: placed,
              body: qsTr("Click a heading at the top of the list to sort by it. Click it again to turn the order around.") },
            { key: "choose", part: qsTr("Add it to your plan"), title: qsTr("Choose an object"), point: "allObjects", when: placed, done: shell.plan.selectedObj !== null,
              body: qsTr("Click the object in the list to read about it.") }
        ].concat(adding(qsTr("Add it to your plan")))
    }

    function plan() {
        var plan = shell.plan, chosen = plan.selectedObj, planned = plan.selectedPlanned, label = plan.nightLabel()
        plan.scheduleRevision
        plan.weatherRevision
        var forecast = weatherService.weatherForDate(plan.planDateStr(plan.tonightDate)).valid === true
        var times = schedulerService.timesForDate(plan.currentNightDateStr)
        var mine = chosen ? times.filter(function(t) { return t.object === chosen.name }) : []
        var id = mine.length > 0 ? mine[0].id : times.length > 0 ? times[0].id : 0
        var row = "t" + id
        var night = qsTr("Choose the night"), object = qsTr("Choose the object"), set = qsTr("Set the times"), drag = qsTr("Drag the times")
        var three = plan.calendarDensity === "Detailed"
        return [
            { key: "place", part: night, title: qsTr("Say where you are"), point: "planPlace", when: !shell.hasLocation, done: shell.hasLocation, lead: true,
              body: qsTr("Press Set my location above the calendar. Meridian needs it to know when it gets dark.") },
            { key: "night", part: night, title: qsTr("Choose a night"), point: "planGrid",
              body: qsTr("Click a night in the calendar. It gets a coloured border.") },
            { key: "weather", part: night, title: qsTr("Look at the weather"), point: "planGrid", when: forecast,
              body: qsTr("In each box, the first number is how much of the sky is cloudy. Lower is better. It is known for about two weeks.") },
            { key: "moon", part: night, title: qsTr("Look at the Moon"), point: "planGrid",
              body: qsTr("The round mark in each box is the Moon. A bright Moon hides faint objects.") },
            { key: "choose", part: object, title: qsTr("Choose an object"), point: "planChoose", next: "all", done: chosen !== null,
              body: qsTr("Press Choose an object above the calendar and click one in the list. Then come back here.") },
            { key: "notUp", part: object, title: qsTr("Try another night"), point: "planGrid", when: chosen !== null && !planned && plan.selectedNote !== "",
              body: qsTr("The object you chose cannot be photographed that night. Click another night in the calendar.") },
            { key: "add", part: object, title: qsTr("Add it to the night"), point: "planAdd", when: chosen !== null, done: planned,
              body: qsTr("Press Add to %1 above the calendar.", "%1 is a night, such as Tonight or Fri 5 Dec").arg(label) },
            { key: "time", part: set, title: qsTr("Set a time"), point: "add-time", when: chosen !== null, done: mine.length > 0,
              body: qsTr("At the bottom of the page, press Set a time. Meridian suggests one that suits the object.") },
            { key: "minute", part: set, title: qsTr("Change it to the minute"), point: "start-" + row, when: id > 0,
              body: qsTr("Under the calendar, type a start time and press Enter. − and + change it by one minute.") },
            { key: "dark", part: set, title: qsTr("Keep it dark"), point: "night-limits", when: id > 0,
              body: qsTr("Times in daylight are not taken. The line above the times says from when to when you can plan.") },
            { key: "remove", part: set, title: qsTr("Remove a time"), point: "remove-" + row, when: id > 0,
              body: qsTr("Remove, beside a time, takes that time away. The object stays in the night until you remove it too.") },
            { key: "days", part: drag, title: qsTr("Show three days"), point: "planDensity", when: id > 0, done: three,
              body: qsTr("Choose 3 days in the list above the calendar to see each night as a bar.") },
            { key: "drag", part: drag, title: qsTr("Drag a time"), point: "planGrid", when: id > 0 && three,
              body: qsTr("Drag a coloured bar to move it, or drag one end to change only that end.") },
            { key: "end", part: appSettings.advanced && id > 0 ? drag : set, title: planned || id > 0 ? qsTr("Your night is planned") : qsTr("When the night comes"), next: "ready",
              body: qsTr("Meridian keeps the plan, but you set the telescope yourself. Afterwards, Copy and sort brings the photos in.") }
        ].filter(function(s) { return appSettings.advanced || s.part !== drag })
    }

    function view() {
        var mine = qsTr("Your view"), placed = shell.hasLocation
        return [
            { key: "place", part: mine, title: qsTr("Say where you are"), point: "viewPlace", when: !placed,
              body: qsTr("In the first box, press Find it, or Change… to enter it yourself.") },
            { key: "directions", part: mine, title: qsTr("Turn off what is blocked"), point: "viewDirections",
              body: qsTr("In the second box, turn off each direction where something is in the way.") },
            { key: "height", part: mine, title: qsTr("Say how low you can see"), point: "viewHeight",
              body: qsTr("Below the directions, set the lowest height. 0 is the horizon, 90 is straight up.") },
            { key: "use", part: mine, title: qsTr("Use it"), point: "viewOnly", done: shell.plan.viewFilterEnabled,
              body: qsTr("Tick Only show objects I can see from here, below the height.") },
            { key: "light", part: qsTr("Your sky"), title: qsTr("How dark is it?"), point: "viewLight", when: placed,
              body: qsTr("In the last box, 1 is a very dark sky and 9 is a big city. If the estimate looks wrong, click what fits.") },
            { key: "end", part: placed ? qsTr("Your sky") : mine, title: qsTr("Your view is set"), next: "best",
              body: shell.plan.viewFilterEnabled ? qsTr("Best picks and All objects now follow it.")
                                                 : qsTr("Best picks and All objects follow it once Only show objects I can see from here is ticked.") }
        ]
    }

    function sky() {
        var placed = shell.hasLocation
        return [
            { key: "place", title: qsTr("Say where you are"), next: "view", when: !placed, lead: true,
              body: qsTr("The map needs your place. Set it in My view, then come back.") },
            { key: "night", title: qsTr("Choose the night"), point: "skyNight", when: placed,
              body: qsTr("The arrows at the top change the night.") },
            { key: "look", title: qsTr("Look around"), point: "skyDome", when: placed,
              body: qsTr("Drag the map to turn the sky. Scroll to zoom.") },
            { key: "choose", title: qsTr("Choose an object"), point: "skyDome", when: placed, done: shell.plan.selectedObj !== null,
              body: qsTr("Click a mark on the map. Its path across the sky is drawn.") },
            { key: "reset", title: qsTr("See the whole sky again"), point: "skyButtons", when: placed,
              body: qsTr("Reset View, above the map, shows the whole sky again.") },
            { key: "end", title: qsTr("Plan it"), next: "plan", when: placed,
              body: qsTr("The object you click is chosen on the other pages too. Next, add it to a night under Plan ahead.") }
        ]
    }
}
