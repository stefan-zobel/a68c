/* The functions and the variable for nest-c-module.a68. */

#include <stdint.h>

int32_t module_counter = 41;

int32_t module_inc(int32_t i) {
  module_counter += 10;
  return i + 1;
}

int32_t module_inc_100(int32_t i) { return i + 100; }
