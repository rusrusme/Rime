file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
        "src/*.cpp"
        "src/*.hpp"
        "src/*.h"
        "include/*.cpp"
        "include/*.hpp"
        "include/*.h"
)

add_executable(Editor ${SOURCES})
add_executable(Rime::Editor ALIAS Editor)

target_include_directories(Editor PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(Editor PRIVATE
        Engine
        imguizmo::imguizmo
)

target_compile_definitions(Editor PRIVATE
        EDITOR_DATA_DIRECTORY="data/editor"
        # TODO Hardcoded to /assets. Use relative editor project path in Project.hpp
        EDITOR_ASSETS_DIRECTORY="${PROJECT_SOURCE_DIR}/assets"
)

#target_precompile_headers(Editor PRIVATE src/editor_pch.hpp)

include(SyncData.cmake)
