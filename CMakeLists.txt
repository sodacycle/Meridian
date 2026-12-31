cmake_minimum_required(VERSION 3.16)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR
        "In-source builds are not supported.\n"
        "Run cmake with an explicit build directory:\n"
        "  cmake -S \"${CMAKE_SOURCE_DIR}\" -B \"${CMAKE_SOURCE_DIR}/build\"\n"
        "Or use the provided build.sh script.")
endif()

project(Meridian VERSION 1.4.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Widgets Quick QuickControls2 Network Concurrent Positioning Sql)
find_package(Qt6 QUIET OPTIONAL_COMPONENTS LinguistTools)

# Adopt the modern Qt QML policies to silence the configure-time author warnings:
# QTP0001 -> the ":/qt/qml/Meridian/..." resource prefix, QTP0004 -> auto-generated
# qmldir files for the qml/components subdirectory. Resource lookups in C++ already
# try this prefix (catalogservice) or search the resource tree (main.cpp); the About
# dialog icon uses the matching qrc path. Guards keep this valid on Qt versions that
# predate each policy.
foreach(_qt_policy QTP0001 QTP0004)
    if(QT_KNOWN_POLICY_${_qt_policy})
        qt_policy(SET ${_qt_policy} NEW)
    endif()
endforeach()

# Qt's QML module machinery creates a staging directory named after the target
# in CMAKE_BINARY_DIR.  Without this, the linker output path collides with that
# directory when the target and the QML URI share the same name ("Meridian").
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# WIN32 prevents a console window appearing behind the app on Windows.
# On Linux/macOS this flag is ignored.
qt_add_executable(Meridian WIN32
    src/main.cpp
    src/fitsparser.h        src/fitsparser.cpp
    src/fitsscanner.h       src/fitsscanner.cpp
    src/fileorganizer.h     src/fileorganizer.cpp
    src/fitsimageprovider.h src/fitsimageprovider.cpp
    src/fitspixelreader.h   src/fitspixelreader.cpp
    src/starfinder.h        src/starfinder.cpp
    src/framecullingservice.h src/framecullingservice.cpp
    src/stackingservice.h     src/stackingservice.cpp
    src/fitswriter.h          src/fitswriter.cpp
    src/skyplacement.h        src/skyplacement.cpp
    src/skymosaic.h        src/skymosaic.cpp
    src/starmatch.h        src/starmatch.cpp
    src/picturemaker.h     src/picturemaker.cpp
    src/emptyborder.h
    src/skyglow.h          src/skyglow.cpp
    src/skyglowstore.h     src/skyglowstore.cpp
    src/skyglowservice.h   src/skyglowservice.cpp
    src/pictureservice.h   src/pictureservice.cpp
    src/weatherservice.h    src/weatherservice.cpp
    src/metadatamodel.h     src/metadatamodel.cpp
    src/catalogservice.h    src/catalogservice.cpp
    src/plannerservice.h    src/plannerservice.cpp
    src/schedulerservice.h  src/schedulerservice.cpp
    src/locationservice.h         src/locationservice.cpp
    src/lightpollutionservice.h   src/lightpollutionservice.cpp
    src/wikiservice.h             src/wikiservice.cpp
    src/seestarservice.h          src/seestarservice.cpp
    src/exportservice.h           src/exportservice.cpp
    src/sessionstore.h            src/sessionstore.cpp
    src/appsettings.h             src/appsettings.cpp
    src/photogallerymodel.h       src/photogallerymodel.cpp
    src/objectorder.h             src/objectorder.cpp
    src/appearance.h              src/appearance.cpp
    src/coarselocation.h
    src/bundlepaths.h
    src/pathrules.h
    src/workers.h
    src/objectpictures.h          src/objectpictures.cpp
    src/librarypictures.h         src/librarypictures.cpp
    src/webstore.h                src/webstore.cpp
    src/updateservice.h           src/updateservice.cpp
    src/solarsystem.h             src/solarsystem.cpp
    src/movingobjectsmodel.h      src/movingobjectsmodel.cpp
    src/lightcurvereader.h        src/lightcurvereader.cpp
    src/lightcurves.h             src/lightcurves.cpp
    src/lightcurveview.h          src/lightcurveview.cpp
    src/phototime.h
    src/objectnames.h
    src/worldclock.h              src/worldclock.cpp
    src/language.h                src/language.cpp
    src/tips.h                    src/tips.cpp
    src/photointake.h             src/photointake.cpp
    src/sirilservice.h            src/sirilservice.cpp
    src/tonightpicksmodel.h       src/tonightpicksmodel.cpp
)
target_include_directories(Meridian PRIVATE src)
target_compile_definitions(Meridian PRIVATE MERIDIAN_VERSION="${PROJECT_VERSION}")

if(APPLE)
    set(MERIDIAN_ICNS "${CMAKE_CURRENT_SOURCE_DIR}/resources/macos/meridian.icns")
    set_source_files_properties("${MERIDIAN_ICNS}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    target_sources(Meridian PRIVATE "${MERIDIAN_ICNS}")
    set_target_properties(Meridian PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME "Meridian"
        MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.meridian"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_ICON_FILE "meridian.icns")
endif()

if(WIN32)
    configure_file(resources/windows/meridian.rc.in "${CMAKE_CURRENT_BINARY_DIR}/meridian.rc" @ONLY)
    target_sources(Meridian PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/meridian.rc")
    if(MSVC)
        target_sources(Meridian PRIVATE resources/windows/meridian.manifest)
    else()
        set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/meridian.rc"
            PROPERTIES COMPILE_DEFINITIONS MERIDIAN_EMBED_MANIFEST)
    endif()
endif()

set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(Meridian
    URI Meridian
    VERSION 1.0
    QML_FILES
        qml/main.qml
        qml/AboutDialog.qml
        qml/ActivityLog.qml
        qml/ActivityPage.qml
        qml/AllObjectsScreen.qml
        qml/AppShell.qml
        qml/CalibrationSummaryView.qml
        qml/CatalogBreakdown.qml
        qml/CometDialog.qml
        qml/CreateScreen.qml
        qml/CullingView.qml
        qml/FileDetailsView.qml
        qml/FileToolsPage.qml
        qml/FilesPage.qml
        qml/FitsImageViewer.qml
        qml/FitsViewerManager.qml
        qml/FoldersPage.qml
        qml/HelpPage.qml
        qml/HorizonPage.qml
        qml/ImagingCalendar.qml
        qml/LightCurvesPage.qml
        qml/LocationDialog.qml
        qml/MainMenu.qml
        qml/ObjectDetail.qml
        qml/ObservedSkyDome.qml
        qml/PageSlot.qml
        qml/PhotosScreen.qml
        qml/PlanCalendar.qml
        qml/PlanTimes.qml
        qml/PrivacyView.qml
        qml/ReadyPage.qml
        qml/ReportsPage.qml
        qml/BlinkPage.qml
        qml/SettingsPage.qml
        qml/SettingsView.qml
        qml/SideMenu.qml
        qml/SkyArc.qml
        qml/SkyMap.qml
        qml/SkyPlan.qml
        qml/StackingView.qml
        qml/TargetSummaryView.qml
        qml/Theme.qml
        qml/TonightScreen.qml
        qml/SectionTips.qml
        qml/UpdateDialog.qml
        qml/WelcomeView.qml
        qml/guides/CreateGuide.qml
        qml/guides/GlowGuide.qml
        qml/guides/PhotosGuide.qml
        qml/guides/ReadyGuide.qml
        qml/guides/TonightGuide.qml
        qml/guides/ToolsGuide.qml
        qml/components/AdvancedSwitch.qml
        qml/components/AppButton.qml
        qml/components/AppCard.qml
        qml/components/AppDialog.qml
        qml/components/AppMenu.qml
        qml/components/AppMenuItem.qml
        qml/components/AppMenuSeparator.qml
        qml/components/AppPage.qml
        qml/components/AppScrollBar.qml
        qml/components/AppText.qml
        qml/components/AppTextField.qml
        qml/components/ChipRow.qml
        qml/components/Choice.qml
        qml/components/ChoiceCard.qml
        qml/components/EmptyState.qml
        qml/components/FocusRing.qml
        qml/components/GlowChoice.qml
        qml/components/GlowOverlay.qml
        qml/components/GlowPanel.qml
        qml/components/GlowShare.qml
        qml/components/GlyphIcon.qml
        qml/components/GuideOutline.qml
        qml/components/MoonGlyph.qml
        qml/components/MenuButton.qml
        qml/components/NightPicker.qml
        qml/components/MonthPicker.qml
        qml/components/FocusImage.qml
        qml/components/ObjectPicture.qml
        qml/components/PictureCredit.qml
        qml/components/ProgressIndicator.qml
        qml/components/ScreenHeader.qml
        qml/components/ScrollPage.qml
        qml/components/SectionHeading.qml
        qml/components/SirilButton.qml
        qml/components/SkyGlyph.qml
        qml/components/StatusBanner.qml
        qml/components/SteadyPicture.qml
        qml/components/TargetThumbnail.qml
        qml/components/TipBubble.qml
        qml/components/ToolRow.qml
        qml/components/WeatherStrip.qml
    RESOURCES
        src/ngc-ic-messier-catalog.json
        src/bright-stars.json
        src/night-lights.bin
        resources/meridian.svg
)

target_link_libraries(Meridian PRIVATE
    Qt6::Core
    Qt6::Widgets
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Network
    Qt6::Concurrent
    Qt6::Positioning
    Qt6::Sql
)

install(TARGETS Meridian
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

qt_add_resources(Meridian meridian_style
    PREFIX "/MeridianStyle"
    BASE qml/style
    FILES
        qml/style/qmldir
        qml/style/Button.qml
        qml/style/CheckBox.qml
        qml/style/ComboBox.qml
        qml/style/ProgressBar.qml
        qml/style/RadioButton.qml
        qml/style/ScrollBar.qml
        qml/style/Slider.qml
        qml/style/SpinBox.qml
        qml/style/TextField.qml
        qml/style/ToolButton.qml
        qml/style/ToolTip.qml
)

set(MERIDIAN_LANGUAGES es fr de pt_BR it ja zh_CN)

if(TARGET Qt6::lrelease AND TARGET Qt6::lupdate)
    set(MERIDIAN_TS_FILES)
    set(MERIDIAN_QM_FILES)
    set(MERIDIAN_QM_DIR "${CMAKE_CURRENT_BINARY_DIR}/i18n")
    file(MAKE_DIRECTORY "${MERIDIAN_QM_DIR}")

    set(MERIDIAN_QT_TRANSLATIONS "${QT6_INSTALL_TRANSLATIONS}")
    if(NOT IS_ABSOLUTE "${MERIDIAN_QT_TRANSLATIONS}")
        set(MERIDIAN_QT_TRANSLATIONS "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_TRANSLATIONS}")
    endif()

    foreach(code IN LISTS MERIDIAN_LANGUAGES)
        set(ts "${CMAKE_CURRENT_SOURCE_DIR}/i18n/meridian_${code}.ts")
        set(qm "${MERIDIAN_QM_DIR}/meridian_${code}.qm")
        list(APPEND MERIDIAN_TS_FILES "${ts}")
        list(APPEND MERIDIAN_QM_FILES "${qm}")
        add_custom_command(
            OUTPUT "${qm}"
            COMMAND Qt6::lrelease -silent "${ts}" -qm "${qm}"
            DEPENDS "${ts}"
            VERBATIM)
        foreach(catalog qtbase qtdeclarative)
            set(source "${MERIDIAN_QT_TRANSLATIONS}/${catalog}_${code}.qm")
            if(EXISTS "${source}")
                set(copy "${MERIDIAN_QM_DIR}/${catalog}_${code}.qm")
                configure_file("${source}" "${copy}" COPYONLY)
                list(APPEND MERIDIAN_QM_FILES "${copy}")
            endif()
        endforeach()
    endforeach()

    qt_add_resources(Meridian meridian_translations
        PREFIX "/i18n"
        BASE "${MERIDIAN_QM_DIR}"
        FILES ${MERIDIAN_QM_FILES})

    add_custom_target(update_translations
        COMMAND Qt6::lupdate -extensions qml,cpp,h qml src -ts ${MERIDIAN_TS_FILES}
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        VERBATIM)
else()
    message(STATUS "Qt LinguistTools not found: Meridian will be built in English only")
endif()

option(MERIDIAN_BUILD_TESTS "Build the Meridian test suite" OFF)
if(MERIDIAN_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
