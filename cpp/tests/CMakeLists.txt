# Qt Test suites. The export tests compare against the Python project's golden files
# (tests/golden, tests/fixtures), so both implementations are held to the same output.

set(XMLUVATION_PY_TESTS "${CMAKE_CURRENT_SOURCE_DIR}/../../tests")
cmake_path(NORMAL_PATH XMLUVATION_PY_TESTS)

function(xmluvation_test name)
    qt_add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE xmluvation_core Qt6::Test)
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
    target_compile_definitions(${name} PRIVATE XMLUVATION_PY_TESTS_DIR="${XMLUVATION_PY_TESTS}")
    xmluvation_warnings(${name})
    add_test(NAME ${name} COMMAND ${name})
    # Qt and libxml2 DLLs must be found when ctest runs the test.
    # windeployqt puts a Qt6Core.dll next to XMLuvation.exe in the same build folder,
    # which would make Qt look for plugins there (only "windows" is deployed); point
    # the tests at the Qt installation's plugins so "offscreen" is found.
    set_tests_properties(${name} PROPERTIES ENVIRONMENT_MODIFICATION
        "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>;PATH=path_list_prepend:$<TARGET_FILE_DIR:${name}>;QT_QPA_PLATFORM=set:offscreen;QT_PLUGIN_PATH=set:${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}")
endfunction()

xmluvation_test(tst_domain tst_domain.cpp)
xmluvation_test(tst_csvwriter tst_csvwriter.cpp)
xmluvation_test(tst_export tst_export.cpp)
xmluvation_test(tst_taskrunner tst_taskrunner.cpp)
target_link_libraries(tst_taskrunner PRIVATE xmluvation_gui)
xmluvation_test(tst_mainwindow tst_mainwindow.cpp)
target_link_libraries(tst_mainwindow PRIVATE xmluvation_gui)
