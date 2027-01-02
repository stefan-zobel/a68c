/* The C functions for nest-c-row-names.a68. */

#include <stddef.h>
#include <stdint.h>

/* A function that yields the first N elements of an array, and the array. */
#define BUFFER(name, type)                                    \
  type name##_data[2000];                                     \
  void name(int n, type **result, size_t *length) {           \
    for (int i = 0; i < n; i++)                               \
      name##_data[i] = (type)(i + 1);                         \
    *result = name##_data;                                    \
    *length = (size_t)n;                                      \
  }

BUFFER(nn_ints, int)
BUFFER(nn_longs, int64_t)
BUFFER(nn_bits, unsigned)
BUFFER(nn_long_bits, uint64_t)
BUFFER(nn_reals, float)
BUFFER(nn_long_reals, double)

static uint32_t text[] = {'h', 'e', 'l', 'l', 'o'};

void nn_chars(uint32_t **result, size_t *length) {
  *result = text;
  *length = 5;
}

/* Element I, counted from 0, as the C code sees it. */
int nn_int_at(int i) { return nn_ints_data[i]; }
int64_t nn_long_at(int i) { return nn_longs_data[i]; }
unsigned nn_bits_at(int i) { return nn_bits_data[i]; }
uint64_t nn_long_bits_at(int i) { return nn_long_bits_data[i]; }
float nn_real_at(int i) { return nn_reals_data[i]; }
double nn_long_real_at(int i) { return nn_long_reals_data[i]; }
uint32_t nn_char_at(int i) { return text[i]; }

void nn_set_int(int i, int value) { nn_ints_data[i] = value; }

/* The array again, without changing it. */
void nn_same_ints(int n, int **result, size_t *length) {
  *result = nn_ints_data;
  *length = (size_t)n;
}

/* No row at all; the length does not matter. */
void nn_nothing(_Bool length_too, int **result, size_t *length) {
  (void)result;
  if (length_too)
    *length = 7;
}

int nn_sum(int *s, size_t length, size_t stride) {
  int sum = 0;
  for (size_t i = 0; i < length; i++)
    sum += *(int *)((char *)s + i * stride);
  return sum;
}

/* Doubles the elements; yields their sum. */
int nn_double(int *s, size_t length, size_t stride) {
  for (size_t i = 0; i < length; i++)
    *(int *)((char *)s + i * stride) *= 2;
  return nn_sum(s, length, stride);
}

/* Changes the structure and yields a row. */
struct range {
  int from, to;
};

void nn_range(struct range *r, int by, int **result, size_t *length) {
  *result = nn_ints_data + r->from - 1;
  *length = (size_t)(r->to - r->from + 1);
  r->from += by;
  r->to += by;
}
