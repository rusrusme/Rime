include(FetchContent)

set_property(GLOBAL PROPERTY USE_FOLDERS ON)
set(CMAKE_FOLDER "Dependencies")

# Helper function
function(fetch_dependency NAME TARGET ALIAS_NAME REPO TAG)
    string(TOUPPER "${NAME}" NAME_UPPER)
    set(FETCHCONTENT_UPDATES_DISCONNECTED_${NAME_UPPER} ON CACHE BOOL "" FORCE)

    FetchContent_Declare(
            ${NAME}
            GIT_REPOSITORY ${REPO}
            GIT_TAG ${TAG}
            GIT_SHALLOW TRUE
            GIT_SUBMODULES ""
    )
    FetchContent_MakeAvailable(${NAME})
    string(TOLOWER "${NAME}" NAME_LOWER)
    set(${NAME_LOWER}_SOURCE_DIR "${${NAME_LOWER}_SOURCE_DIR}" PARENT_SCOPE)
    set(${NAME_LOWER}_BINARY_DIR "${${NAME_LOWER}_BINARY_DIR}" PARENT_SCOPE)
    if (TARGET "${TARGET}" AND NOT "${ALIAS_NAME}" STREQUAL "" AND NOT TARGET "${ALIAS_NAME}")
        add_library(${ALIAS_NAME} ALIAS ${TARGET})
    endif ()
endfunction()

# GLFW
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
fetch_dependency(glfw glfw DEPENDENCY::GLFW https://github.com/glfw/glfw.git 3.5.1)
foreach (target glfw update_mappings)
    if (TARGET ${target})
        set_target_properties(${target} PROPERTIES FOLDER "Dependencies")
    endif ()
endforeach ()

# GLM
set(GLM_BUILD_LIBRARY OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_INSTALL OFF CACHE BOOL "" FORCE)
fetch_dependency(glm glm DEPENDENCY::GLM https://github.com/g-truc/glm.git 1.0.3)

# EnTT
set(ENTT_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(ENTT_BUILD_TESTBED OFF CACHE BOOL "" FORCE)
set(ENTT_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(ENTT_INSTALL OFF CACHE BOOL "" FORCE)
fetch_dependency(entt EnTT DEPENDENCY::ENTT https://github.com/skypjack/entt.git v4.0.0)

# ImGui
fetch_dependency(imgui "" "" https://github.com/ocornut/imgui.git v1.92.9b-docking)
if (NOT TARGET imgui)
    add_library(imgui STATIC
                ${imgui_SOURCE_DIR}/imgui.cpp
                ${imgui_SOURCE_DIR}/imgui_draw.cpp
                ${imgui_SOURCE_DIR}/imgui_tables.cpp
                ${imgui_SOURCE_DIR}/imgui_widgets.cpp
                ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
                ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
    )
    target_include_directories(imgui PUBLIC
                               ${imgui_SOURCE_DIR}
                               ${imgui_SOURCE_DIR}/backends
    )
    target_link_libraries(imgui PUBLIC glfw)
endif ()
add_library(DEPENDENCY::IMGUI ALIAS imgui)

# ImGuizmo
set(IMGUIZMO_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
fetch_dependency(imguizmo imguizmo DEPENDENCY::IMGUIZMO https://github.com/CedricGuillemet/ImGuizmo.git 1.10)
target_link_libraries(imguizmo PUBLIC imgui)

# cgltf
fetch_dependency(cgltf "" "" https://github.com/jkuhlmann/cgltf.git v1.15)
if (NOT TARGET cgltf)
    add_library(cgltf INTERFACE)
    target_include_directories(cgltf INTERFACE ${cgltf_SOURCE_DIR})
endif ()
add_library(DEPENDENCY::CGLTF ALIAS cgltf)

# json
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
fetch_dependency(json nlohmann_json DEPENDENCY::NLOHMANN https://github.com/nlohmann/json.git v3.11.3)

# miniaudio
set(MINIAUDIO_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(MINIAUDIO_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(MINIAUDIO_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(MINIAUDIO_INSTALL OFF CACHE BOOL "" FORCE)
fetch_dependency(miniaudio miniaudio DEPENDENCY::MINIAUDIO https://github.com/mackron/miniaudio.git 0.11.25)

# GLAD
add_library(glad STATIC ${CMAKE_CURRENT_LIST_DIR}/deps/glad/src/glad.c)
target_include_directories(glad PUBLIC ${CMAKE_CURRENT_LIST_DIR}/deps/glad/include)
add_library(DEPENDENCY::GLAD ALIAS glad)

# stb_image
add_library(stb_image INTERFACE)
target_include_directories(stb_image INTERFACE ${CMAKE_CURRENT_LIST_DIR}/deps/stb_image)
add_library(DEPENDENCY::STB_IMAGE ALIAS stb_image)

unset(CMAKE_FOLDER)