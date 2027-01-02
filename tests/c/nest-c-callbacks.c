/* The C functions of nest-c-callbacks.a68. */

#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

/* Values of all plain modes. */
bool cb_plain(bool (*f)(bool, int8_t, int16_t, int32_t, int64_t, uint32_t,
                        float, double)) {
  return f(true, -8, -1600, 32000000, -6400000000, 0x20ac, 1.5f, -2.25);
}

uint64_t cb_bits(uint64_t (*f)(uint8_t, uint16_t, uint32_t, uint64_t)) {
  return f(0xf8, 0xf016, 0xf0000032, 0xf000000000000064);
}

int cb_results(int8_t (*a)(void), int16_t (*b)(void), uint8_t (*c)(void),
               uint16_t (*d)(void), uint32_t (*e)(void), float (*f)(void),
               bool (*g)(void)) {
  return a() == -5 && b() == -500 && c() == 250 && d() == 65000 &&
         e() == 0x20ac && f() == 0.5f && g();
}

void cb_times(int n, void (*f)(int)) {
  for (int i = 1; i <= n; i++)
    f(i);
}

void cb_call(void (*f)(void)) { f(); }

double cb_integral(double (*f)(double), double a, double b, int n) {
  double sum = 0, h = (b - a) / n;
  for (int i = 0; i < n; i++)
    sum += f(a + (i + 0.5) * h);
  return sum * h;
}

int cb_compose(int (*f)(int), int (*g)(int), int x) { return f(g(x)); }

/* Structures, and names. */
struct point {
  int x, y;
};
struct item {
  int8_t key;
  double weight;
  struct point place;
};

struct point cb_map(struct point (*f)(struct point, int), struct point p) {
  return f(f(p, 1), 2);
}

double cb_items(void (*f)(struct item *), bool (*null)(struct item *)) {
  struct item items[3] = {{1, 1.5, {1, 2}}, {2, 2.5, {3, 4}}, {3, 3.5, {5, 6}}};
  double sum = null(NULL) ? 0 : 1000;
  for (int i = 0; i < 3; i++) {
    f(&items[i]);
    sum += items[i].key * 100 + items[i].weight + items[i].place.y;
  }
  return sum;
}

int cb_names(void (*f)(int *, double *, uint32_t *, int *)) {
  static int n = 1;
  static double x = 0.5;
  static uint32_t c = 'a';
  f(&n, &x, &c, NULL);
  return n * 1000 + (int)(x * 100) + (int)c;
}

static int cells[3] = {10, 20, 30};
int *cb_cell(int i) { return &cells[i]; }
int cb_pick(int *(*f)(int)) {
  *f(1) += 5;
  return f(7) == NULL ? cells[1] : -1;
}

/* Sorting memory of C. */
int cb_sorted(int n, int (*compare)(const double *, const double *)) {
  double *v = malloc((size_t)n * sizeof *v);
  uint32_t seed = 1;
  for (int i = 0; i < n; i++)
    v[i] = (seed = seed * 1103515245 + 12345) >> 16;
  qsort(v, (size_t)n, sizeof *v, (int (*)(const void *, const void *))compare);
  int ok = 1;
  for (int i = 1; i < n; i++)
    ok &= v[i - 1] <= v[i];
  free(v);
  return ok;
}

/* The rows that C got stay in place while the procedure allocates. */
int64_t cb_sum(int *s, size_t length, size_t stride, int *first,
               void (*f)(void)) {
  int64_t sum = 0;
  for (size_t i = 0; i < length; i++) {
    f();
    sum += *(int *)((char *)s + i * stride);
    ++*first;
  }
  return sum;
}

/* The function of the outermost call is kept until that call ends. */
static int (*kept)(int);
int cb_keep(int (*f)(int), void (*then)(void)) {
  int outermost = !kept;
  if (outermost)
    kept = f;
  then();
  int result = f(0);
  if (outermost)
    kept = NULL;
  return result;
}
int cb_kept(int x) { return kept(x); }

/* C code that leaves a procedure with longjmp. */
static jmp_buf back;
void cb_leave(int x) {
  if (x == 3)
    longjmp(back, x);
}
/* Overwrites what the functions that were left had on the stack. */
__attribute__((noinline)) static void overwrite(void) {
  volatile unsigned char stack[10000];
  for (size_t i = 0; i < sizeof stack; i++)
    stack[i] = 0xa5;
}

int cb_caught(void (*volatile f)(int)) {
  int x = setjmp(back);
  if (x) {
    overwrite();
    f(0);
    return x;
  }
  for (int i = 0; i < 10; i++)
    f(i);
  return -1;
}
