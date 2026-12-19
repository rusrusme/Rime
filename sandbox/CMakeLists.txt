file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
     "src/*.cpp"
     "src/*.hpp"
     "src/*.h"
     "include/*.cpp"
     "include/*.hpp"
     "include/*.h"
)

add_executable(Sandbox ${SOURCES})
add_executable(Rime::Sandbox ALIAS Sandbox)

target_include_directories(Sandbox PRIVATE ${CMAKE_SOURCE_DIR}/sandbox/src)
target_link_libraries(Sandbox PUBLIC Engine)