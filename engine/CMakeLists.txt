file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
     "src/*.cpp"
     "src/*.hpp"
     "src/*.h"
     "include/*.cpp"
     "include/*.hpp"
     "include/*.h"
)

add_library(Engine ${SOURCES})
add_library(Rime::Engine ALIAS Engine)

target_include_directories(Engine
                           PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
                           PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)

find_package(OpenGL REQUIRED)
target_compile_definitions(Engine PUBLIC GLFW_INCLUDE_NONE)
target_link_libraries(Engine PUBLIC
                      DEPENDENCY::STB_IMAGE
                      DEPENDENCY::GLM
                      DEPENDENCY::ENTT
                      DEPENDENCY::CGLTF
                      DEPENDENCY::MINIAUDIO
                      DEPENDENCY::NLOHMANN
                      DEPENDENCY::IMGUI
                      DEPENDENCY::GLFW
                      DEPENDENCY::GLAD
                      OpenGL::GL
)

target_compile_definitions(Engine PRIVATE
                           ENGINE_DATA_DIRECTORY="${CMAKE_CURRENT_SOURCE_DIR}/data"
)

#target_precompile_headers(Engine PRIVATE src/core/core_pch.hpp)
