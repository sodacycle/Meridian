meridian_add_test(tst_skypath)

set(MERIDIAN_SKYPATH_QML)
foreach(file Theme SkyArc SkyPlan components/AppText)
    set(path "${CMAKE_SOURCE_DIR}/qml/${file}.qml")
    set_source_files_properties("${path}" PROPERTIES QT_RESOURCE_ALIAS "qml/${file}.qml")
    list(APPEND MERIDIAN_SKYPATH_QML "${path}")
endforeach()
set_source_files_properties("${CMAKE_SOURCE_DIR}/qml/Theme.qml" PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(tst_skypath
    URI Meridian
    VERSION 1.0
    NO_CACHEGEN
    QML_FILES ${MERIDIAN_SKYPATH_QML} SkyArcStage.qml
)
target_link_libraries(tst_skypath PRIVATE Qt6::Quick)

qt_add_resources(tst_skypath tst_skypath_catalog
    PREFIX "/"
    BASE "${CMAKE_SOURCE_DIR}"
    FILES
        "${MERIDIAN_SRC}/ngc-ic-messier-catalog.json"
        "${MERIDIAN_SRC}/bright-stars.json"
)
