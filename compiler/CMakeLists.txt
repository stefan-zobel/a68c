# The a68c compiler: it translates an Algol 68 program to C.
#
#   cmake -S compiler -B build-compiler -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-compiler
#
# GCC or Clang is needed; on Windows either MinGW-w64 or the Clang of Visual
# Studio (clang-cl).

cmake_minimum_required(VERSION 3.21)
project(a68c LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

file(GLOB sources CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/*.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/front/*.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/mid/*.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/cgen/*.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/support/*.cc")

find_package(Threads REQUIRED)

add_executable(a68c ${sources})
target_include_directories(a68c PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(a68c PRIVATE Threads::Threads)
if(MSVC)
  target_compile_options(a68c PRIVATE /W3 /EHsc)
  target_compile_definitions(a68c PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
  target_compile_options(a68c PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-switch)
endif()
if(MINGW)
  target_link_options(a68c PRIVATE -static)
endif()
