/* The C functions for nest-c-rows.a68. */

#include <stddef.h>
#include <stdint.h>

#define AT(type, s, stride, i) (*(type *)((char *)(s) + (i) * (stride)))

/* The sum of the elements, and 1000000 times the stride. */
#define SUM(name, type)                                    \
  double name(type *s, size_t length, size_t stride) {     \
    double sum = 1000000.0 * (double)stride;               \
    for (size_t i = 0; i < length; i++)                    \
      sum += (double)AT(type, s, stride, i);               \
    return sum;                                            \
  }

SUM(nr_ints, int)
SUM(nr_shorts, short)
SUM(nr_bytes, signed char)
SUM(nr_longs, int64_t)
SUM(nr_bits, unsigned)
SUM(nr_short_bits, unsigned short)
SUM(nr_byte_bits, unsigned char)
SUM(nr_long_bits, uint64_t)
SUM(nr_reals, float)
SUM(nr_long_reals, double)
SUM(nr_bools, _Bool)
SUM(nr_chars, uint32_t)

size_t nr_length(int *s, size_t length, size_t stride) {
  (void)s;
  (void)stride;
  return length;
}

int nr_dot(int *a, size_t a_length, size_t a_stride, int factor, double *b,
           size_t b_length, size_t b_stride) {
  double sum = 0;
  for (size_t i = 0; i < a_length && i < b_length; i++)
    sum += AT(int, a, a_stride, i) * AT(double, b, b_stride, i);
  return factor * (int)sum;
}

struct point {
  int x, y;
};

struct item {
  signed char tag;
  struct point p;
  double weight;
};

int nr_points(struct point *s, size_t length, size_t stride) {
  int sum = 0;
  for (size_t i = 0; i < length; i++) {
    struct point *p = &AT(struct point, s, stride, i);
    sum += (int)(i + 1) * (p->x + 10 * p->y);
    p->x = p->y = -1;
  }
  return sum + 100000 * (int)stride;
}

double nr_items(struct item *s, size_t length, size_t stride) {
  double sum = 0;
  for (size_t i = 0; i < length; i++) {
    struct item *t = &AT(struct item, s, stride, i);
    sum += t->tag * (t->p.x + t->p.y) * t->weight;
  }
  return sum;
}

/* Results. */

#define MAX 5000

#define COUNT(name, type, value)                       \
  void name(int n, type **result, size_t *length) {    \
    static type elements[MAX];                         \
    for (int i = 0; i < n && i < MAX; i++)             \
      elements[i] = (type)(value);                     \
    *result = elements;                                \
    *length = (size_t)n;                               \
  }

COUNT(nr_count, int, i + 1)
COUNT(nr_count_shorts, short, -i - 1)
COUNT(nr_count_bytes, signed char, i - 3)
COUNT(nr_count_longs, int64_t, (int64_t)(i + 1) << 33)
COUNT(nr_count_bits, unsigned, ~(unsigned)i)
COUNT(nr_count_byte_bits, unsigned char, 250 + i)
COUNT(nr_count_reals, float, i + 0.5f)
COUNT(nr_count_long_reals, double, i + 0.25)
COUNT(nr_count_bools, _Bool, i % 2 == 0)
COUNT(nr_count_chars, uint32_t, 'a' + i)

void nr_none(int **result, size_t *length) {
  *result = NULL;
  *length = 0;
}

void nr_reverse(int *s, size_t length, size_t stride, int **result,
                size_t *n) {
  static int elements[MAX];
  for (size_t i = 0; i < length && i < MAX; i++)
    elements[length - 1 - i] = AT(int, s, stride, i);
  *result = elements;
  *n = length;
}

void nr_diagonal(int n, struct point **result, size_t *length) {
  static struct point elements[MAX];
  for (int i = 0; i < n && i < MAX; i++) {
    elements[i].x = i + 1;
    elements[i].y = -(i + 1);
  }
  *result = elements;
  *length = (size_t)n;
}

void nr_tagged(struct point *s, size_t n, size_t stride, struct item **result,
               size_t *length) {
  static struct item elements[MAX];
  for (size_t i = 0; i < n && i < MAX; i++) {
    elements[i].tag = (signed char)i;
    elements[i].p = AT(struct point, s, stride, n - 1 - i);
    elements[i].weight = 0.5 * (double)i;
  }
  *result = elements;
  *length = n;
}
