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

target_include_directories(Editor PRIVATE ${CMAKE_SOURCE_DIR}/editor/src)
target_link_libraries(Editor PUBLIC
                      Engine
                      imguizmo::imguizmo
)

target_compile_definitions(Editor PRIVATE
        EDITOR_DATA_DIRECTORY="data/editor"
        EDITOR_ASSETS_DIRECTORY="${PROJECT_SOURCE_DIR}/assets"
)

#target_precompile_headers(Editor PRIVATE src/editor_pch.hpp)

include(SyncData.cmake)
