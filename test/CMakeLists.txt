file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
     "src/*.cpp"
     "src/*.hpp"
     "src/*.h"
     "include/*.cpp"
     "include/*.hpp"
     "include/*.h"
)

add_executable(TestBench ${SOURCES})

target_include_directories(TestBench PRIVATE ${CMAKE_SOURCE_DIR}/test/src)
target_link_libraries(TestBench PUBLIC Engine)
target_compile_definitions(TestBench PRIVATE TEST_SOURCE_DIRECTORY="${CMAKE_SOURCE_DIR}/test/src")