# The a68c compiler: it translates an Algol 68 program to C, and calls a C
# compiler that makes a program of it.
#
#   cmake -S compiler -B build-a68c -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-a68c
#
# GCC or Clang is needed; on Windows either MinGW-w64 or the Clang of Visual
# Studio (clang-cl).
#
# The option -fgenie of the compiler uses a tool that is written in Algol 68
# (tools/formats/rewrite.a68).  The build therefore has two steps: a first
# compiler without -fgenie (a68c-bootstrap) translates the tool, and the tool is
# linked into the compiler a68c with the runtime and the garbage collector.
# That needs the source of Whippet (WHIPPET_DIR, see runtime/CMakeLists.txt);
# -DA68C_GENIE=OFF builds a compiler without -fgenie and without Whippet, which
# only writes C code.
#
# The directory lib next to the compiler has all that a68c needs to make
# programs: the export data of the bundled modules, the headers, and for each
# variant of the collector (A68C_COLLECTORS) a directory with the runtime, the
# collector and the modules as libraries.

cmake_minimum_required(VERSION 3.21)
project(a68c LANGUAGES C CXX)

option(A68C_GENIE "Build the option -fgenie into the compiler" ON)

set(A68C_COLLECTORS generational parallel-generational parallel
    CACHE STRING "The variants of the collector for --gc; the first one is the default")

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

# The runtime and the garbage collector of compiled programs: the default, which
# the compiler uses itself, and the other variants.  The names of the targets
# for these end with the name of the variant.
list(GET A68C_COLLECTORS 0 default_collector)
set(A68_COLLECTOR stack-conservative-${default_collector}-mmc)
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../runtime" runtime)
foreach(collector ${A68C_COLLECTORS})
  if(NOT collector STREQUAL default_collector)
    a68_add_runtime(-${collector} stack-conservative-${collector}-mmc
      "${CMAKE_CURRENT_BINARY_DIR}/runtime-${collector}")
  endif()
endforeach()

# The tool and the standard prelude that it uses, translated to C.  The
# files are named as in the other builds, relative to the directory backend.
set(root "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(generated "${CMAKE_CURRENT_BINARY_DIR}/genie")
file(MAKE_DIRECTORY "${generated}" "${generated}/modules")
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
function(a68c_generated target runtime)
  set_target_properties(${target} PROPERTIES C_STANDARD 17 C_EXTENSIONS ON)
  target_link_libraries(${target} PUBLIC ${runtime})
  if(MSVC)
    target_compile_options(${target} PRIVATE /w /clang:-ffp-contract=off /clang:-fno-strict-aliasing)
  else()
    target_compile_options(${target} PRIVATE -w -ffp-contract=off -fno-strict-aliasing $<$<CONFIG:Release>:-O2>)
  endif()
endfunction()

# The bundled modules, and the standard prelude, for all programs.  The linker
# takes those that a program needs.
set(modules lists hashmaps genietransput genieformats texts regex files times math)
set(module_sources ${modules})
list(TRANSFORM module_sources REPLACE "(.+)" "${generated}/modules/\\1.c")
file(GLOB module_inputs CONFIGURE_DEPENDS "${root}/backend/lib/*.a68")
add_custom_command(OUTPUT ${module_sources}
  COMMAND ${CMAKE_COMMAND} "-DA68C=$<TARGET_FILE:a68c-bootstrap>" "-DSOURCE=${root}/backend"
          "-DOUT=${generated}/modules" "-DCODE=${generated}/modules" -P "${CMAKE_CURRENT_SOURCE_DIR}/lib.cmake"
  DEPENDS a68c-bootstrap ${module_inputs} "${root}/backend/lib/ga68.m68" "${CMAKE_CURRENT_SOURCE_DIR}/lib.cmake"
  VERBATIM)
add_custom_target(a68c-module-sources DEPENDS "${generated}/standard.c" ${module_sources})
foreach(collector ${A68C_COLLECTORS})
  set(suffix -${collector})
  set(dir "${CMAKE_CURRENT_BINARY_DIR}/runtime-${collector}")
  if(collector STREQUAL default_collector)
    set(suffix "")
    set(dir "${CMAKE_CURRENT_BINARY_DIR}/runtime")
  endif()
  add_library(a68modules${suffix} STATIC "${generated}/standard.c" ${module_sources})
  set_target_properties(a68modules${suffix} PROPERTIES
    OUTPUT_NAME a68modules ARCHIVE_OUTPUT_DIRECTORY "${dir}")
  add_dependencies(a68modules${suffix} a68c-module-sources)
  a68c_generated(a68modules${suffix} a68rt${suffix})
endforeach()

add_library(a68c-tool OBJECT "${generated}/genierewrite.c" "${generated}/entry.c")
a68c_generated(a68c-tool a68rt)

add_executable(a68c $<TARGET_OBJECTS:a68c-common> $<TARGET_OBJECTS:a68c-tool> genie/Rewrite.cc)
a68c_program(a68c)
target_link_libraries(a68c PRIVATE a68modules a68rt)

# What the compiler needs to make programs (see Build.h).
set(compiler "${CMAKE_C_COMPILER}")
set(config "option -std=gnu17\noption -w\noption -ffp-contract=off\noption -fno-strict-aliasing\n")
if(MSVC)
  # The driver with the options of GCC rather than those of cl.
  string(REPLACE "clang-cl" "clang" compiler "${compiler}")
  string(APPEND config "option -fms-runtime-lib=$<IF:$<CONFIG:Debug>,dll_dbg,dll>\n")
  # The linker does not look for the main function in a library unless it
  # knows the subsystem.
  string(APPEND config "link -Wl,/nodefaultlib:libcmt\nlink -Wl,/subsystem:console\n")
else()
  string(APPEND config "link -lpthread\nlink -lm\n")
  if(MINGW)
    string(APPEND config "link -static\n")
  endif()
endif()
# The runtime must come before the collector that it uses.
foreach(library a68modules a68rt a68gc)
  string(APPEND config "library $<TARGET_FILE_NAME:${library}>\n")
endforeach()
foreach(collector ${A68C_COLLECTORS})
  string(APPEND config "collector ${collector}\n")
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/config-$<CONFIG>.txt"
  CONTENT "compiler ${compiler}\n${config}without BIGINTS\nwithout BIGDECIMALS\n")
file(GLOB headers CONFIGURE_DEPENDS "${root}/runtime/*.h" "${WHIPPET_DIR}/api/*.h")
set(lib "$<TARGET_FILE_DIR:a68c>/lib")
set(interfaces ga68 ${modules} bigints bigdecimals)
list(TRANSFORM interfaces REPLACE "(.+)" "${generated}/modules/\\1.m68")
set(copy_collectors)
foreach(collector ${A68C_COLLECTORS})
  set(suffix -${collector})
  set(dir "${CMAKE_CURRENT_BINARY_DIR}/runtime-${collector}")
  if(collector STREQUAL default_collector)
    set(suffix "")
    set(dir "${CMAKE_CURRENT_BINARY_DIR}/runtime")
  endif()
  list(APPEND copy_collectors
    COMMAND ${CMAKE_COMMAND} -E make_directory "${lib}/${collector}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${dir}/include/a68_config.h"
            $<TARGET_FILE:a68modules${suffix}> $<TARGET_FILE:a68rt${suffix}>
            $<TARGET_FILE:a68gc${suffix}> "${lib}/${collector}")
endforeach()
add_custom_target(a68c-lib ALL
  COMMAND ${CMAKE_COMMAND} -E make_directory "${lib}/include"
  # An earlier version of this file put the files of the only variant here.
  COMMAND ${CMAKE_COMMAND} -E rm -f "${lib}/include/a68_config.h" "${lib}/$<TARGET_FILE_NAME:a68modules>"
          "${lib}/$<TARGET_FILE_NAME:a68rt>" "${lib}/$<TARGET_FILE_NAME:a68gc>"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${interfaces} "${lib}"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${headers} "${lib}/include"
  ${copy_collectors}
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_BINARY_DIR}/config-$<CONFIG>.txt" "${lib}/config.txt"
  DEPENDS a68c
  VERBATIM)
