find_package(Qt6 REQUIRED COMPONENTS Test Qml Quick QuickControls2)

set(CMAKE_AUTOUIC OFF)
set(MERIDIAN_SRC "${CMAKE_SOURCE_DIR}/src")

qt_add_library(meridian_backend STATIC
    ${MERIDIAN_SRC}/fitsparser.h          ${MERIDIAN_SRC}/fitsparser.cpp
    ${MERIDIAN_SRC}/fitsscanner.h         ${MERIDIAN_SRC}/fitsscanner.cpp
    ${MERIDIAN_SRC}/sessionstore.h        ${MERIDIAN_SRC}/sessionstore.cpp
    ${MERIDIAN_SRC}/fitspixelreader.h     ${MERIDIAN_SRC}/fitspixelreader.cpp
    ${MERIDIAN_SRC}/starfinder.h          ${MERIDIAN_SRC}/starfinder.cpp
    ${MERIDIAN_SRC}/framecullingservice.h ${MERIDIAN_SRC}/framecullingservice.cpp
    ${MERIDIAN_SRC}/stackingservice.h     ${MERIDIAN_SRC}/stackingservice.cpp
    ${MERIDIAN_SRC}/fitswriter.h          ${MERIDIAN_SRC}/fitswriter.cpp
    ${MERIDIAN_SRC}/skyplacement.h        ${MERIDIAN_SRC}/skyplacement.cpp
    ${MERIDIAN_SRC}/skymosaic.h        ${MERIDIAN_SRC}/skymosaic.cpp
    ${MERIDIAN_SRC}/fitsimageprovider.h   ${MERIDIAN_SRC}/fitsimageprovider.cpp
    ${MERIDIAN_SRC}/picturemaker.h        ${MERIDIAN_SRC}/picturemaker.cpp
    ${MERIDIAN_SRC}/emptyborder.h
    ${MERIDIAN_SRC}/skyglow.h             ${MERIDIAN_SRC}/skyglow.cpp
    ${MERIDIAN_SRC}/skyglowstore.h        ${MERIDIAN_SRC}/skyglowstore.cpp
    ${MERIDIAN_SRC}/skyglowservice.h      ${MERIDIAN_SRC}/skyglowservice.cpp
    ${MERIDIAN_SRC}/pictureservice.h      ${MERIDIAN_SRC}/pictureservice.cpp
    ${MERIDIAN_SRC}/starmatch.h        ${MERIDIAN_SRC}/starmatch.cpp
    ${MERIDIAN_SRC}/seestarservice.h      ${MERIDIAN_SRC}/seestarservice.cpp
    ${MERIDIAN_SRC}/fileorganizer.h       ${MERIDIAN_SRC}/fileorganizer.cpp
    ${MERIDIAN_SRC}/photointake.h         ${MERIDIAN_SRC}/photointake.cpp
    ${MERIDIAN_SRC}/metadatamodel.h       ${MERIDIAN_SRC}/metadatamodel.cpp
    ${MERIDIAN_SRC}/catalogservice.h      ${MERIDIAN_SRC}/catalogservice.cpp
    ${MERIDIAN_SRC}/plannerservice.h      ${MERIDIAN_SRC}/plannerservice.cpp
    ${MERIDIAN_SRC}/appsettings.h         ${MERIDIAN_SRC}/appsettings.cpp
    ${MERIDIAN_SRC}/tonightpicksmodel.h   ${MERIDIAN_SRC}/tonightpicksmodel.cpp
    ${MERIDIAN_SRC}/photogallerymodel.h   ${MERIDIAN_SRC}/photogallerymodel.cpp
    ${MERIDIAN_SRC}/objectorder.h         ${MERIDIAN_SRC}/objectorder.cpp
    ${MERIDIAN_SRC}/worldclock.h          ${MERIDIAN_SRC}/worldclock.cpp
    ${MERIDIAN_SRC}/language.h            ${MERIDIAN_SRC}/language.cpp
    ${MERIDIAN_SRC}/sirilservice.h        ${MERIDIAN_SRC}/sirilservice.cpp
    ${MERIDIAN_SRC}/schedulerservice.h    ${MERIDIAN_SRC}/schedulerservice.cpp
    ${MERIDIAN_SRC}/exportservice.h       ${MERIDIAN_SRC}/exportservice.cpp
    ${MERIDIAN_SRC}/weatherservice.h      ${MERIDIAN_SRC}/weatherservice.cpp
    ${MERIDIAN_SRC}/webstore.h            ${MERIDIAN_SRC}/webstore.cpp
    ${MERIDIAN_SRC}/updateservice.h       ${MERIDIAN_SRC}/updateservice.cpp
    ${MERIDIAN_SRC}/solarsystem.h         ${MERIDIAN_SRC}/solarsystem.cpp
    ${MERIDIAN_SRC}/movingobjectsmodel.h  ${MERIDIAN_SRC}/movingobjectsmodel.cpp
    ${MERIDIAN_SRC}/lightcurvereader.h    ${MERIDIAN_SRC}/lightcurvereader.cpp
    ${MERIDIAN_SRC}/lightcurves.h         ${MERIDIAN_SRC}/lightcurves.cpp
    ${MERIDIAN_SRC}/lightcurveview.h      ${MERIDIAN_SRC}/lightcurveview.cpp
    ${MERIDIAN_SRC}/objectpictures.h      ${MERIDIAN_SRC}/objectpictures.cpp
    ${MERIDIAN_SRC}/librarypictures.h     ${MERIDIAN_SRC}/librarypictures.cpp
    ${MERIDIAN_SRC}/wikiservice.h         ${MERIDIAN_SRC}/wikiservice.cpp
    ${MERIDIAN_SRC}/locationservice.h     ${MERIDIAN_SRC}/locationservice.cpp
    ${MERIDIAN_SRC}/lightpollutionservice.h ${MERIDIAN_SRC}/lightpollutionservice.cpp
)
target_include_directories(meridian_backend PUBLIC ${MERIDIAN_SRC})
target_link_libraries(meridian_backend PUBLIC
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Concurrent Qt6::Sql Qt6::Qml Qt6::Quick Qt6::Network Qt6::Positioning)

if(NOT WIN32)
    set(MERIDIAN_TEST_ZONE ";TZ=UTC")
endif()

function(meridian_add_test name)
    qt_add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE meridian_backend Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen${MERIDIAN_TEST_ZONE};QT_FORCE_STDERR_LOGGING=1"
        TIMEOUT 180)
endfunction()

meridian_add_test(tst_library)
meridian_add_test(tst_pictures)
meridian_add_test(tst_planner)
meridian_add_test(tst_roadmap)
meridian_add_test(tst_schedule)
meridian_add_test(tst_worldwide)
meridian_add_test(tst_imaging)
meridian_add_test(tst_culling)
meridian_add_test(tst_stacking)
meridian_add_test(tst_fitswriter)
meridian_add_test(tst_finishing)
meridian_add_test(tst_autolook)
meridian_add_test(tst_skyglow)
meridian_add_test(tst_skyglowservice)
meridian_add_test(tst_fileorganizer)
meridian_add_test(tst_intake)
meridian_add_test(tst_frontdoor)
meridian_add_test(tst_objectorder)
meridian_add_test(tst_welcome)
meridian_add_test(tst_language)
meridian_add_test(tst_features)
meridian_add_test(tst_webstore)
meridian_add_test(tst_moving)
meridian_add_test(tst_updates)
meridian_add_test(tst_lightcurves)
meridian_add_test(tst_outside)
set_tests_properties(tst_features tst_stacking tst_worldwide PROPERTIES TIMEOUT 300)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_subdirectory(telescope)
endif()

target_compile_definitions(tst_autolook PRIVATE MERIDIAN_QML_DIR="${CMAKE_SOURCE_DIR}/qml")
qt_add_resources(tst_autolook tst_autolook_catalog
    PREFIX "/"
    BASE "${CMAKE_SOURCE_DIR}"
    FILES
        "${MERIDIAN_SRC}/ngc-ic-messier-catalog.json"
        "${MERIDIAN_SRC}/bright-stars.json"
)
qt_add_resources(tst_skyglow tst_skyglow_catalog
    PREFIX "/"
    BASE "${CMAKE_SOURCE_DIR}"
    FILES
        "${MERIDIAN_SRC}/ngc-ic-messier-catalog.json"
)
qt_add_resources(tst_skyglowservice tst_skyglowservice_catalog
    PREFIX "/"
    BASE "${CMAKE_SOURCE_DIR}"
    FILES
        "${MERIDIAN_SRC}/ngc-ic-messier-catalog.json"
)
target_compile_definitions(tst_features PRIVATE MERIDIAN_QM_DIR="${CMAKE_BINARY_DIR}/i18n")
add_dependencies(tst_features Meridian)
qt_add_resources(tst_features tst_features_catalog
    PREFIX "/"
    BASE "${CMAKE_SOURCE_DIR}"
    FILES
        "${MERIDIAN_SRC}/ngc-ic-messier-catalog.json"
        "${MERIDIAN_SRC}/bright-stars.json"
)

target_compile_definitions(tst_language PRIVATE
    MERIDIAN_I18N_DIR="${CMAKE_SOURCE_DIR}/i18n")
foreach(name tst_language tst_welcome)
    qt_add_resources(${name} ${name}_data
        PREFIX "/test-i18n"
        BASE "${CMAKE_CURRENT_SOURCE_DIR}/i18n"
        FILES
            i18n/meridian_de.qm
            i18n/meridian_es.qm
    )
endforeach()

qt_add_resources(tst_planner tst_planner_catalog
    PREFIX "/"
    BASE "${CMAKE_SOURCE_DIR}"
    FILES
        "${MERIDIAN_SRC}/ngc-ic-messier-catalog.json"
        "${MERIDIAN_SRC}/bright-stars.json"
)

qt_add_resources(tst_worldwide tst_worldwide_catalog
    PREFIX "/"
    BASE "${CMAKE_SOURCE_DIR}"
    FILES
        "${MERIDIAN_SRC}/ngc-ic-messier-catalog.json"
        "${MERIDIAN_SRC}/bright-stars.json"
)

qt_add_resources(tst_schedule tst_schedule_catalog
    PREFIX "/"
    BASE "${CMAKE_SOURCE_DIR}"
    FILES
        "${MERIDIAN_SRC}/ngc-ic-messier-catalog.json"
        "${MERIDIAN_SRC}/bright-stars.json"
)

qt_add_resources(tst_webstore tst_webstore_lights
    PREFIX "/"
    BASE "${CMAKE_SOURCE_DIR}"
    FILES
        "${MERIDIAN_SRC}/night-lights.bin"
)

qt_add_resources(tst_pictures tst_pictures_catalog
    PREFIX "/"
    BASE "${CMAKE_SOURCE_DIR}"
    FILES
        "${MERIDIAN_SRC}/ngc-ic-messier-catalog.json"
)

qt_add_resources(tst_frontdoor tst_frontdoor_catalog
    PREFIX "/"
    BASE "${CMAKE_SOURCE_DIR}"
    FILES
        "${MERIDIAN_SRC}/ngc-ic-messier-catalog.json"
)

qt_add_resources(tst_objectorder tst_objectorder_catalog
    PREFIX "/"
    BASE "${CMAKE_SOURCE_DIR}"
    FILES
        "${MERIDIAN_SRC}/ngc-ic-messier-catalog.json"
)

set(MERIDIAN_WELCOME_QML)
foreach(file
    Theme SettingsPage SettingsView PrivacyView WelcomeView UpdateDialog FileDetailsView
    components/AppButton components/AppCard components/AppDialog components/Choice components/AppScrollBar components/AppText
    components/ChoiceCard components/FocusRing components/GlyphIcon components/ScreenHeader components/ScrollPage
    components/SectionHeading)
    set(path "${CMAKE_SOURCE_DIR}/qml/${file}.qml")
    set_source_files_properties("${path}" PROPERTIES QT_RESOURCE_ALIAS "qml/${file}.qml")
    list(APPEND MERIDIAN_WELCOME_QML "${path}")
endforeach()
set_source_files_properties("${CMAKE_SOURCE_DIR}/qml/Theme.qml" PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(tst_welcome
    URI Meridian
    VERSION 1.0
    NO_CACHEGEN
    QML_FILES ${MERIDIAN_WELCOME_QML}
)
target_link_libraries(tst_welcome PRIVATE Qt6::Quick Qt6::QuickControls2)

add_subdirectory(skypath)
add_subdirectory(guides)
add_subdirectory(tips)
