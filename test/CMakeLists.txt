file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
     "src/*.cpp"
     "src/*.hpp"
     "src/*.h"
     "include/*.cpp"
     "include/*.hpp"
     "include/*.h"
)

add_executable(TestBench ${SOURCES})
add_executable(Rime::TestBench ALIAS TestBench)

target_include_directories(TestBench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(TestBench PRIVATE Engine)