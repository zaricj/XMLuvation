cmake_minimum_required(VERSION 3.25)

project(XMLuvation VERSION 1.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets Concurrent Test)
qt_standard_project_setup()

find_package(LibXml2 REQUIRED)

# The Python application and this port share the Designer files, style sheets and icons.
set(XMLUVATION_PY_RESOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../src/xmluvation/resources")
cmake_path(NORMAL_PATH XMLUVATION_PY_RESOURCES)

include(cmake/SharedUi.cmake)

function(xmluvation_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8 /permissive- /Zc:__cplusplus)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    target_compile_definitions(${target} PRIVATE
        QT_NO_KEYWORDS
        QT_NO_URL_CAST_FROM_STRING
        NOMINMAX
    )
endfunction()

# --------------------------------------------------------------------------- core library
# Domain, infrastructure and application layers: Qt Core + libxml2, no widgets.

add_library(xmluvation_core STATIC
    src/domain/Errors.h
    src/domain/Models.h
    src/domain/PyText.h            src/domain/PyText.cpp
    src/domain/Rows.h              src/domain/Rows.cpp
    src/domain/XPathText.h         src/domain/XPathText.cpp
    src/domain/XPathBuild.h        src/domain/XPathBuild.cpp
    src/infrastructure/CsvWriter.h src/infrastructure/CsvWriter.cpp
    src/infrastructure/XmlEngine.h src/infrastructure/XmlEngine.cpp
    src/infrastructure/SettingsStore.h src/infrastructure/SettingsStore.cpp
    src/application/Cancellation.h
    src/application/ExportXPathCsv.h src/application/ExportXPathCsv.cpp
)
target_include_directories(xmluvation_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(xmluvation_core PUBLIC Qt6::Core Qt6::Concurrent LibXml2::LibXml2)
xmluvation_warnings(xmluvation_core)

# --------------------------------------------------------------------------- application

xmluvation_shared_ui(XMLUVATION_UI_HEADERS
    UI_FILES
        ${XMLUVATION_PY_RESOURCES}/ui/XMLuvation.ui
        ${XMLUVATION_PY_RESOURCES}/ui/ExitDialogBox.ui
    HEADER_MAP
        "xmluvation.presentation.widgets.busy_bar=presentation/widgets/BusyBar.h"
        "xmluvation.presentation.widgets.diff_view=presentation/widgets/DiffView.h"
        "xmluvation.presentation.widgets.data_table=presentation/widgets/DataTableView.h"
)

# Presentation layer as a library, so UI tests can build the real main window.
add_library(xmluvation_gui STATIC
    src/app/AppInfo.h
    src/app/Logging.h                         src/app/Logging.cpp
    src/presentation/TaskRunner.h             src/presentation/TaskRunner.cpp
    src/presentation/Themes.h                 src/presentation/Themes.cpp
    src/presentation/viewmodels/ViewModel.h   src/presentation/viewmodels/ViewModel.cpp
    src/presentation/viewmodels/SettingsViewModel.h       src/presentation/viewmodels/SettingsViewModel.cpp
    src/presentation/viewmodels/ExportViewModel.h         src/presentation/viewmodels/ExportViewModel.cpp
    src/presentation/viewmodels/XPathWorkspaceViewModel.h src/presentation/viewmodels/XPathWorkspaceViewModel.cpp
    src/presentation/widgets/BusyBar.h        src/presentation/widgets/BusyBar.cpp
    src/presentation/widgets/DiffView.h       src/presentation/widgets/DiffView.cpp
    src/presentation/widgets/DataTableView.h  src/presentation/widgets/DataTableView.cpp
    src/presentation/widgets/Icons.h          src/presentation/widgets/Icons.cpp
    src/presentation/widgets/SpinBoxTextInset.h src/presentation/widgets/SpinBoxTextInset.cpp
    src/presentation/views/Common.h           src/presentation/views/Common.cpp
    src/presentation/views/ExitDialog.h       src/presentation/views/ExitDialog.cpp
    src/presentation/views/MainWindow.h       src/presentation/views/MainWindow.cpp
    ${XMLUVATION_UI_HEADERS}
)
# The Python application's .qrc file, compiled by rcc. Themes.cpp calls
# Q_INIT_RESOURCE(xmluvation_resources), which keeps it when the static library is linked.
qt_add_resources(XMLUVATION_RCC_SOURCES "${XMLUVATION_PY_RESOURCES}/qrc/xmluvation_resources.qrc")
target_sources(xmluvation_gui PRIVATE ${XMLUVATION_RCC_SOURCES})
target_include_directories(xmluvation_gui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_BINARY_DIR})
target_compile_definitions(xmluvation_gui PUBLIC XMLUVATION_VERSION="${PROJECT_VERSION}")
target_link_libraries(xmluvation_gui PUBLIC xmluvation_core Qt6::Widgets)
# uic runs through xmluvation_shared_ui (qt_wrap_ui on the rewritten copies), not AUTOUIC.
set_target_properties(xmluvation_gui PROPERTIES AUTOUIC OFF)
xmluvation_warnings(xmluvation_gui)
if(MSVC)
    # uic writes "–4" as "\342\200\2234": correct, but MSVC warns about the digit after \223.
    target_compile_options(xmluvation_gui PRIVATE /wd4125)
endif()

qt_add_executable(XMLuvation WIN32 src/main.cpp)
target_link_libraries(XMLuvation PRIVATE xmluvation_gui)
set_target_properties(XMLuvation PROPERTIES OUTPUT_NAME "XMLuvation")
xmluvation_warnings(XMLuvation)

# Command-line export with the same engine (used by the Python/C++ differential test).
qt_add_executable(xmluvation_export_cli tools/export_cli.cpp)
target_link_libraries(xmluvation_export_cli PRIVATE xmluvation_core)
xmluvation_warnings(xmluvation_export_cli)

# Copy the Qt runtime next to the executable so it starts from the build folder
# (vcpkg already copies libxml2 and its dependencies there).
if(WIN32)
    find_program(XMLUVATION_WINDEPLOYQT windeployqt HINTS "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_BINS}" REQUIRED)
    add_custom_command(TARGET XMLuvation POST_BUILD
        COMMAND "${XMLUVATION_WINDEPLOYQT}" --no-translations --no-compiler-runtime --no-system-d3d-compiler
                --no-opengl-sw --verbose 0 "$<TARGET_FILE:XMLuvation>"
        COMMENT "Deploying Qt runtime next to XMLuvation.exe"
        VERBATIM
    )
endif()

# --------------------------------------------------------------------------- tests

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

# --------------------------------------------------------------------------- deployment

install(TARGETS XMLuvation RUNTIME DESTINATION .)
qt_generate_deploy_app_script(
    TARGET XMLuvation
    OUTPUT_SCRIPT xmluvation_deploy_script
    NO_TRANSLATIONS
)
install(SCRIPT ${xmluvation_deploy_script})
