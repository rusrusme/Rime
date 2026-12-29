set(SOURCE_DATA "${CMAKE_CURRENT_LIST_DIR}/data")

if (CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    set(RUNTIME_DATA "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/data/editor")
else ()
    set(RUNTIME_DATA "${CMAKE_BINARY_DIR}/data/editor")
endif ()

set(RUNTIME_DATA "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/data/editor")

file(GLOB_RECURSE DATA_FILES
        RELATIVE "${SOURCE_DATA}"
        CONFIGURE_DEPENDS "${SOURCE_DATA}/*"
)

set(SYNCED_DATA "")
foreach (DATA_REL IN LISTS DATA_FILES)
    set(DATA_IN "${SOURCE_DATA}/${DATA_REL}")
    set(DATA_OUT "${RUNTIME_DATA}/${DATA_REL}")
    cmake_path(GET DATA_OUT PARENT_PATH DATA_OUT_DIR)

    add_custom_command(
            OUTPUT "${DATA_OUT}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${DATA_OUT_DIR}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${DATA_IN}" "${DATA_OUT}"
            DEPENDS "${DATA_IN}"
            COMMENT "Syncing editor data: ${DATA_REL}"
            VERBATIM
    )
    list(APPEND SYNCED_DATA "${DATA_OUT}")
endforeach ()

add_custom_target(SyncEditorData ALL DEPENDS ${SYNCED_DATA})
add_dependencies(Editor SyncEditorData)
set_target_properties(SyncEditorData PROPERTIES FOLDER "RimeEngine")