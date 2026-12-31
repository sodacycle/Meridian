file(GLOB_RECURSE MERIDIAN_GUIDE_QML CONFIGURE_DEPENDS RELATIVE "${CMAKE_SOURCE_DIR}/qml" "${CMAKE_SOURCE_DIR}/qml/*.qml")
list(FILTER MERIDIAN_GUIDE_QML EXCLUDE REGEX "^style/")
set(MERIDIAN_GUIDE_FILES)
foreach(file ${MERIDIAN_GUIDE_QML})
    set(path "${CMAKE_SOURCE_DIR}/qml/${file}")
    set_source_files_properties("${path}" PROPERTIES QT_RESOURCE_ALIAS "qml/${file}")
    list(APPEND MERIDIAN_GUIDE_FILES "${path}")
endforeach()
set_source_files_properties("${CMAKE_SOURCE_DIR}/qml/Theme.qml" PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

file(GLOB MERIDIAN_GUIDE_STYLE CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/qml/style/*.qml" "${CMAKE_SOURCE_DIR}/qml/style/qmldir")

foreach(test tst_guides tst_pageguides tst_curvepage tst_menus tst_glowpanel tst_glowjoint)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${test}.cpp")
        continue()
    endif()
    meridian_add_test(${test})
    set_tests_properties(${test} PROPERTIES TIMEOUT 600)
    qt_add_qml_module(${test}
        URI Meridian
        VERSION 1.0
        NO_CACHEGEN
        OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/${test}"
        QML_FILES ${MERIDIAN_GUIDE_FILES} GuideStage.qml
    )
    target_link_libraries(${test} PRIVATE Qt6::Quick Qt6::QuickControls2)
    if(test STREQUAL "tst_pageguides")
        target_sources(${test} PRIVATE glowstandin.h)
        set_tests_properties(${test} PROPERTIES TIMEOUT 900)
    endif()
    if(test STREQUAL "tst_glowpanel")
        target_sources(${test} PRIVATE glowstandin.h ${MERIDIAN_SRC}/tips.h ${MERIDIAN_SRC}/tips.cpp)
    endif()
    target_compile_definitions(${test} PRIVATE MERIDIAN_QM_DIR="${CMAKE_BINARY_DIR}/i18n" MERIDIAN_QML_DIR="${CMAKE_SOURCE_DIR}/qml")

    qt_add_resources(${test} ${test}_data
        PREFIX "/"
        BASE "${CMAKE_SOURCE_DIR}"
        FILES
            "${MERIDIAN_SRC}/ngc-ic-messier-catalog.json"
            "${MERIDIAN_SRC}/bright-stars.json"
    )
    qt_add_resources(${test} ${test}_style
        PREFIX "/MeridianStyle"
        BASE "${CMAKE_SOURCE_DIR}/qml/style"
        FILES ${MERIDIAN_GUIDE_STYLE}
    )
    qt_add_resources(${test} ${test}_icon
        PREFIX "/qt/qml/Meridian"
        BASE "${CMAKE_SOURCE_DIR}"
        FILES "${CMAKE_SOURCE_DIR}/resources/meridian.svg"
    )
endforeach()
