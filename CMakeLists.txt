cmake_minimum_required(VERSION 3.25)
project(RimeEngine
        LANGUAGES C CXX
        DESCRIPTION "Game Engine in OpenGL"
)

option(ENABLE_SANDBOX "Build Sandbox Demo Project" ${PROJECT_IS_TOP_LEVEL})
option(ENABLE_TESTS "Build Engine Tests" ${PROJECT_IS_TOP_LEVEL})
option(NO_EDITOR "Disable Engine Editor" OFF)

set(CMAKE_CXX_STANDARD 23)

if (PROJECT_IS_TOP_LEVEL)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
endif ()

include(Dependencies.cmake)

set(CMAKE_FOLDER "RimeEngine")

add_subdirectory(engine)
if (NOT NO_EDITOR)
    add_subdirectory(editor)
endif ()
if (ENABLE_SANDBOX)
    add_subdirectory(sandbox)
endif ()
if (ENABLE_TESTS)
    add_subdirectory(test)
endif ()

unset(CMAKE_FOLDER)
