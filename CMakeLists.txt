cmake_minimum_required(VERSION 3.25)
project(RimeEngine
        LANGUAGES C CXX
        DESCRIPTION "Game Engine in OpenGL"
)

option(ENABLE_SANDBOX "Build Sandbox Demo Project" OFF)
option(ENABLE_TESTS "Build Engine Tests" OFF)
option(NO_EDITOR "Disable Engine Editor" OFF)

set(CMAKE_CXX_STANDARD 20)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

include(Dependencies.cmake)

add_subdirectory(engine)
if (NOT NO_EDITOR)
    add_subdirectory(editor)
endif ()

set(CMAKE_FOLDER "RimeEngine")

if (ENABLE_SANDBOX)
    add_subdirectory(sandbox)
endif ()
if (ENABLE_TESTS)
    add_subdirectory(test)
endif ()

unset(CMAKE_FOLDER)
