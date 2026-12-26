string(REPLACE ";" "," MERIDIAN_TIPS_LANGUAGES "${MERIDIAN_LANGUAGES}")

qt_add_executable(tst_tips
    tst_tips.cpp
    ${MERIDIAN_SRC}/main.cpp
    ${MERIDIAN_SRC}/appearance.h ${MERIDIAN_SRC}/appearance.cpp
    ${MERIDIAN_SRC}/tips.h       ${MERIDIAN_SRC}/tips.cpp
)
target_compile_definitions(tst_tips PRIVATE
    MERIDIAN_VERSION="${PROJECT_VERSION}"
    MERIDIAN_QML_DIR="${CMAKE_SOURCE_DIR}/qml"
    MERIDIAN_LANGUAGES="${MERIDIAN_TIPS_LANGUAGES}")
target_link_libraries(tst_tips PRIVATE meridian_backend Qt6::Test Qt6::QuickControls2)
target_include_directories(tst_tips PRIVATE "${CMAKE_SOURCE_DIR}/tests")
add_test(NAME tst_tips COMMAND tst_tips)
set_tests_properties(tst_tips PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software${MERIDIAN_TEST_ZONE};QT_FORCE_STDERR_LOGGING=1"
    TIMEOUT 1200)

file(GLOB MERIDIAN_TIPS_QML RELATIVE "${CMAKE_SOURCE_DIR}" CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/qml/*.qml" "${CMAKE_SOURCE_DIR}/qml/components/*.qml" "${CMAKE_SOURCE_DIR}/qml/guides/*.qml")
set(MERIDIAN_TIPS_FILES)
foreach(file IN LISTS MERIDIAN_TIPS_QML)
    set_source_files_properties("${CMAKE_SOURCE_DIR}/${file}" PROPERTIES QT_RESOURCE_ALIAS "${file}")
    list(APPEND MERIDIAN_TIPS_FILES "${CMAKE_SOURCE_DIR}/${file}")
endforeach()
set_source_files_properties("${CMAKE_SOURCE_DIR}/qml/Theme.qml" PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(tst_tips
    URI Meridian
    VERSION 1.0
    NO_CACHEGEN
    QML_FILES ${MERIDIAN_TIPS_FILES}
)

file(GLOB MERIDIAN_TIPS_STYLE CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/qml/style/*")
qt_add_resources(tst_tips tst_tips_style
    PREFIX "/MeridianStyle"
    BASE "${CMAKE_SOURCE_DIR}/qml/style"
    FILES ${MERIDIAN_TIPS_STYLE}
)
qt_add_resources(tst_tips tst_tips_data
    PREFIX "/qt/qml/Meridian"
    BASE "${CMAKE_SOURCE_DIR}"
    FILES
        "${MERIDIAN_SRC}/ngc-ic-messier-catalog.json"
        "${MERIDIAN_SRC}/bright-stars.json"
        "${MERIDIAN_SRC}/night-lights.bin"
        "${CMAKE_SOURCE_DIR}/resources/meridian.svg"
)
if(MERIDIAN_QM_FILES)
    set_source_files_properties(${MERIDIAN_QM_FILES} PROPERTIES GENERATED TRUE)
    add_dependencies(tst_tips Meridian)
    qt_add_resources(tst_tips tst_tips_translations
        PREFIX "/i18n"
        BASE "${MERIDIAN_QM_DIR}"
        FILES ${MERIDIAN_QM_FILES})
endif()
