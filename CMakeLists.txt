cmake_minimum_required(VERSION 3.20)

project(liblz)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(lz4 STATIC src/lz77.c)

target_include_directories(lz4 PUBLIC inc)

target_link_libraries(lz4 PRIVATE)

enable_testing()

add_executable(lz77 src/main.c)
target_link_libraries(lz77 PRIVATE lz4)

add_executable(lz77_tests tests/test_lz77.c)
target_link_libraries(lz77_tests PRIVATE lz4)
target_include_directories(lz77_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_test(NAME lz77_tests COMMAND lz77_tests)