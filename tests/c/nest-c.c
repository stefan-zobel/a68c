/* The C functions and variables for nest-c.a68. */

#include <stddef.h>
#include <stdint.h>

int nc_add(int a, int b) { return (int)((unsigned)a + (unsigned)b); }
short nc_next_short(short a) { return (short)(a + 1); }
signed char nc_next_byte(signed char a) { return (signed char)(a + 1); }
int64_t nc_twice(int64_t a) { return 2 * a; }
unsigned nc_invert(unsigned a) { return ~a; }
uint64_t nc_long_invert(uint64_t a) { return ~a; }
float nc_half(float a) { return a / 2; }
double nc_long_half(double a) { return a / 2; }
_Bool nc_negate(_Bool a) { return !a; }
uint32_t nc_next_char(uint32_t a) { return a + 1; }

static uint32_t at(const uint32_t *s, size_t stride, size_t i) {
  return *(const uint32_t *)((const char *)s + i * stride);
}

int nc_sum(uint32_t *s, size_t length, size_t stride) {
  uint32_t sum = 0;
  for (size_t i = 0; i < length; i++)
    sum += at(s, stride, i);
  return (int)sum;
}

void nc_join(uint32_t *a, size_t a_length, size_t a_stride, uint32_t *b,
             size_t b_length, size_t b_stride, uint32_t **result,
             size_t *length) {
  static uint32_t text[100];
  size_t n = 0;
  for (size_t i = 0; i < a_length && n < 100; i++)
    text[n++] = at(a, a_stride, i);
  for (size_t i = 0; i < b_length && n < 100; i++)
    text[n++] = at(b, b_stride, i);
  *result = text;
  *length = n;
}

void nc_greeting(uint32_t **result, size_t *length) {
  static uint32_t text[] = {'G', 'r', 0xfc, 0xdf, 'e'};
  *result = text;
  *length = 5;
}

void nc_nothing(uint32_t **result, size_t *length) {
  *result = NULL;
  *length = 0;
}

void nc_swap(int *a, int *b) {
  int c = *a;
  *a = *b;
  *b = c;
}

_Bool nc_scale(double *x, int factor) {
  if (!x)
    return 0;
  *x *= factor;
  return 1;
}

int nc_constant = 12, nc_counter = 40, nc_other = 13;
double nc_ratio = 1.25;
int *nc_pointer = &nc_other, *nc_null = NULL;
void nc_count(void) { nc_counter++; }
int *nc_counter_name(void) { return &nc_counter; }
int *nc_no_name(void) { return NULL; }
