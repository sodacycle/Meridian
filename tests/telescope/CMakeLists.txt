add_library(telescope_visitor SHARED visitor.cpp)
target_include_directories(telescope_visitor PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(telescope_visitor PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Quick Qt6::Qml Qt6::Network Qt6::Test)

qt_add_executable(tst_telescope tst_telescope.cpp)
target_link_libraries(tst_telescope PRIVATE Qt6::Test)
add_test(NAME tst_telescope COMMAND tst_telescope)
add_dependencies(tst_telescope Meridian telescope_visitor)
target_compile_definitions(tst_telescope PRIVATE
    MERIDIAN_PROGRAM="$<TARGET_FILE:Meridian>"
    MERIDIAN_VISITOR="$<TARGET_FILE:telescope_visitor>")
set_tests_properties(tst_telescope PROPERTIES TIMEOUT 900)
