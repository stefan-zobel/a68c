# Writes the export data of the standard prelude and of the modules that come
# with the compiler into the directory OUT, where the compiler A68C looks for
# it: next to itself, in the directory lib.  SOURCE is the directory backend.
# With CODE, the C code of the modules is written into that directory too.
#
# The order matters: a module may use the ones before it.  Bigints and
# Bigdecimals are in the list although the runtime has no functions for them
# yet, so that a program that uses them gets the same messages as before.
file(MAKE_DIRECTORY "${OUT}")
file(COPY_FILE "${SOURCE}/lib/ga68.m68" "${OUT}/ga68.m68" ONLY_IF_DIFFERENT)
foreach(module lists hashmaps genietransput genieformats texts regex bigints bigdecimals files times math)
  if(DEFINED CODE AND NOT module MATCHES "^(bigints|bigdecimals)$")
    set(output -o "${CODE}/${module}.c")
  else()
    set(output -fexports-only)
  endif()
  execute_process(
    COMMAND ${CMAKE_COMMAND} -E env "A68C_LIB=${OUT}" "${A68C}" -fstropping=supper ${output}
            "lib/${module}.a68" -d "${OUT}"
    WORKING_DIRECTORY "${SOURCE}"
    RESULT_VARIABLE status)
  if(NOT status EQUAL 0)
    message(FATAL_ERROR "cannot compile the module ${module}")
  endif()
endforeach()
