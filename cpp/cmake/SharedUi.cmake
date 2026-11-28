# Use the Python application's Designer (.ui) files unchanged.
#
# Their promoted widgets name Python modules as headers
# (<header>xmluvation.presentation.widgets.busy_bar</header>). At build time each .ui
# file is copied into the build tree with those headers replaced by C++ headers, and
# uic runs on the copy. Editing a .ui file in Designer therefore updates both apps.
#
#   xmluvation_shared_ui(<out_headers_var>
#       UI_FILES <file.ui>...
#       HEADER_MAP "<python.module>=<c++/header.h>"...)

set(_XMLUVATION_REWRITE_SCRIPT "${CMAKE_CURRENT_LIST_DIR}/RewriteUi.cmake")

function(xmluvation_shared_ui out_var)
    cmake_parse_arguments(ARG "" "" "UI_FILES;HEADER_MAP" ${ARGN})
    set(map_arg "")
    foreach(entry IN LISTS ARG_HEADER_MAP)
        string(APPEND map_arg "${entry};")
    endforeach()
    string(REPLACE ";" "|" map_arg "${map_arg}")

    set(rewritten "")
    foreach(ui IN LISTS ARG_UI_FILES)
        get_filename_component(name "${ui}" NAME)
        set(out "${CMAKE_CURRENT_BINARY_DIR}/shared_ui/${name}")
        add_custom_command(
            OUTPUT "${out}"
            COMMAND ${CMAKE_COMMAND}
                "-DIN=${ui}" "-DOUT=${out}" "-DMAP=${map_arg}"
                -P "${_XMLUVATION_REWRITE_SCRIPT}"
            DEPENDS "${ui}" "${_XMLUVATION_REWRITE_SCRIPT}"
            COMMENT "Preparing ${name} for uic"
            VERBATIM
        )
        list(APPEND rewritten "${out}")
    endforeach()

    qt_wrap_ui(headers ${rewritten})
    set(${out_var} ${headers} PARENT_SCOPE)
endfunction()
