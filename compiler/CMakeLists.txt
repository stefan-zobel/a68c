# The a68c compiler: it translates an Algol 68 program to C.
#
#   cmake -S compiler -B build-compiler -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-compiler
#
# GCC or Clang is needed; on Windows either MinGW-w64 or the Clang of Visual
# Studio (clang-cl).
#
# The option -fgenie of the compiler uses a tool that is written in Algol 68
# (tools/formats/rewrite.a68).  The build therefore has two steps: a first
# compiler without -fgenie (a68c-bootstrap) translates the tool, and the tool is
# linked into the compiler a68c with the runtime and the garbage collector.
# That needs the source of Whippet (WHIPPET_DIR, see runtime/CMakeLists.txt);
# -DA68C_GENIE=OFF builds a compiler without -fgenie and without Whippet.

cmake_minimum_required(VERSION 3.21)
project(a68c LANGUAGES C CXX)

option(A68C_GENIE "Build the option -fgenie into the compiler" ON)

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

# The options for the sources of the compiler.
function(a68c_options target)
  target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  if(MSVC)
    target_compile_options(${target} PRIVATE /W3 /EHsc)
    target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-switch)
  endif()
endfunction()

# All of the compiler but the rewrite for -fgenie.
add_library(a68c-common OBJECT ${sources})
a68c_options(a68c-common)

function(a68c_program target)
  a68c_options(${target})
  target_link_libraries(${target} PRIVATE Threads::Threads)
  if(MINGW)
    target_link_options(${target} PRIVATE -static)
  endif()
endfunction()

# The export data of the modules that come with the compiler, in the directory
# lib next to it.
function(a68c_modules)
  add_custom_target(a68c-lib ALL
    COMMAND ${CMAKE_COMMAND} "-DA68C=$<TARGET_FILE:a68c>" "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/../backend"
            "-DOUT=$<TARGET_FILE_DIR:a68c>/lib"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/lib.cmake"
    DEPENDS a68c
    VERBATIM)
endfunction()

if(NOT A68C_GENIE)
  add_executable(a68c $<TARGET_OBJECTS:a68c-common> genie/NoRewrite.cc)
  a68c_program(a68c)
  a68c_modules()
  return()
endif()

add_executable(a68c-bootstrap $<TARGET_OBJECTS:a68c-common> genie/NoRewrite.cc)
a68c_program(a68c-bootstrap)

# The runtime and the garbage collector of compiled programs.
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../runtime" runtime)

# The tool and the standard prelude that it uses, translated to C.  The
# files are named as in the other builds, relative to the directory backend.
set(root "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(generated "${CMAKE_CURRENT_BINARY_DIR}/genie")
file(MAKE_DIRECTORY "${generated}")
set(bootstrap ${CMAKE_COMMAND} -E env "A68C_LIB=${root}/backend/lib" $<TARGET_FILE:a68c-bootstrap>)
add_custom_command(OUTPUT "${generated}/standard.c"
  COMMAND ${bootstrap} -fbuilding-libga68 lib/standard.a68 -o "${generated}/standard.c"
  WORKING_DIRECTORY "${root}/backend"
  DEPENDS a68c-bootstrap "${root}/backend/lib/standard.a68" "${root}/backend/lib/ga68.m68"
  VERBATIM)
add_custom_command(OUTPUT "${generated}/genierewrite.c" "${generated}/entry.c"
  COMMAND ${bootstrap} -fstropping=upper ../tools/formats/rewrite-fgenie.a68 -o "${generated}/genierewrite.c"
  COMMAND ${CMAKE_COMMAND} "-DINPUT=${generated}/genierewrite.c" "-DOUTPUT=${generated}/entry.c"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/genie/entry.cmake"
  WORKING_DIRECTORY "${root}/backend"
  DEPENDS a68c-bootstrap "${root}/tools/formats/rewrite-fgenie.a68" "${root}/tools/formats/rewrite.a68"
          "${root}/backend/lib/ga68.m68" "${CMAKE_CURRENT_SOURCE_DIR}/genie/entry.cmake"
  VERBATIM)

# The generated C files, compiled as those of any program.
add_library(a68c-tool OBJECT "${generated}/standard.c" "${generated}/genierewrite.c" "${generated}/entry.c")
set_target_properties(a68c-tool PROPERTIES C_STANDARD 17 C_EXTENSIONS ON)
target_link_libraries(a68c-tool PRIVATE a68rt)
if(MSVC)
  target_compile_options(a68c-tool PRIVATE /w /clang:-ffp-contract=off /clang:-fno-strict-aliasing)
else()
  target_compile_options(a68c-tool PRIVATE -w -ffp-contract=off -fno-strict-aliasing)
endif()

add_executable(a68c $<TARGET_OBJECTS:a68c-common> $<TARGET_OBJECTS:a68c-tool> genie/Rewrite.cc)
a68c_program(a68c)
target_link_libraries(a68c PRIVATE a68rt)
a68c_modules()
