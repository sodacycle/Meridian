import QtQuick
import QtQuick.Controls
import QtQuick.Window
import QtCore
import Meridian

ApplicationWindow {
    id: window
    title: "Meridian"
    width: 1200
    height: 800
    minimumWidth: 800
    minimumHeight: 600
    visible: false

    color: Theme.background


    property string seestarAutoAddedPath: ""
    property bool   seestarImportPrompted: false
    readonly property string lastTelescope: telescopeSettings.folder

    readonly property QtObject photoScanner:  scanner
    readonly property QtObject objectCatalog: catalogService
    readonly property SystemPalette sysPal: sysPalette
    readonly property var shell: shellLoader.item

    property bool   entered: false
    property string page:    ""

    readonly property int  privacyVersion: 3
    readonly property bool agreed: consentSettings.consentAccepted && consentSettings.consentVersion >= privacyVersion

    function rememberTelescope(path) {
        window.seestarAutoAddedPath = path
        telescopeSettings.folder = path
    }
    function openWelcome() { appSettings.welcomePending = true }
    function openPrivacy() { window.page = "privacy" }

    function start() {
        if (!window.agreed)                   window.page = "privacy"
        else if (appSettings.welcomePending)  window.page = "welcome"
        else                                  window.entered = true
        if (Screen.height < window.height + 90 || Screen.width < window.width) window.showMaximized()
        else window.visible = true
        window.raise()
        window.requestActivate()
    }

    function agree() {
        var known = consentSettings.consentAccepted
        consentSettings.consentAccepted = true
        consentSettings.consentVersion = window.privacyVersion
        consentSettings.sync()
        if (known && !appSettings.welcomePending) {
            window.entered = true
            window.page = ""
            return
        }
        appSettings.welcomePending = true
        window.page = "welcome"
    }

    function skipWelcome() {
        if (!window.entered) {
            if (appSettings.lastScreen === "") appSettings.lastScreen = "ready"
            window.entered = true
        }
        window.page = ""
    }

    function begin(choice) {
        var place = choice === "nothing" ? "best" : "ready"
        appSettings.lastScreen = place
        window.page = ""
        if (window.entered) window.shell.go(place)
        else window.entered = true
        if (choice === "photos") window.shell.readyPage.from = "computer"
        else if (choice === "telescope") window.shell.readyPage.from = "telescope"
    }

    SystemPalette {
        id: sysPalette
        colorGroup: SystemPalette.Active
    }

    Settings {
        id: consentSettings
        category: "firstRun"
        property bool consentAccepted: false
        property int  consentVersion: 0
    }

    Settings {
        id: telescopeSettings
        category: "telescope"
        property string folder: ""
    }

    Component.onCompleted: {
        Theme.desktop = appSettings.desktopThemeActive
        window.start()
    }

    menuBar: Loader {
        active: window.entered && window.shell !== null
        visible: active
        enabled: window.page === ""
        sourceComponent: MainMenu { shell: window.shell }
    }

    Loader {
        id: shellLoader
        anchors.fill: parent
        active: window.entered
        enabled: window.page === ""
        sourceComponent: AppShell {}
    }

    Connections {
        target: appSettings
        function onWelcomePendingChanged() {
            if (!window.entered || !appSettings.welcomePending) return
            window.page = "welcome"
            window.raise()
            window.requestActivate()
        }
    }

    Loader {
        anchors.fill: parent
        focus: active
        active: window.page !== ""
        sourceComponent: window.page === "welcome"  ? welcomePage
                       : window.page === "declined" ? declinedPage
                       :                              privacyPage
        onLoaded: item.forceActiveFocus()
    }

    Component {
        id: privacyPage
        PrivacyView {
            review: window.agreed
            changed: consentSettings.consentAccepted && !window.agreed
            updates: updateService.mode
            onAccepted: { updateService.mode = updates; window.agree() }
            onDeclined: window.page = "declined"
            onClosed:   window.page = ""
        }
    }

    Component {
        id: welcomePage
        WelcomeView {
            onFinished: function(choice) { window.begin(choice) }
            onSkipped:  window.skipWelcome()
        }
    }

    Component {
        id: declinedPage
        Rectangle {
            color: Theme.background
            EmptyState {
                anchors.fill: parent
                glyph: "folder"
                title: qsTr("Meridian cannot continue without this")
                body: qsTr("Meridian needs access to the folders you choose, or it cannot find and sort your photos. The internet features are optional, but the app cannot start until you agree to the terms. Nothing has been changed on your computer.")
                AppButton {
                    text: qsTr("Go back")
                    tip: qsTr("Shows the privacy page again, so you can still agree.")
                    primary: true
                    focus: true
                    onClicked: window.page = "privacy"
                }
                AppButton {
                    text: qsTr("Close Meridian")
                    tip: qsTr("Closes the program. Nothing on your computer has been changed.")
                    onClicked: Qt.quit()
                }
            }
        }
    }
}
