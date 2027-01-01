/* The C functions and variables for nest-c-structs.a68. */

#include <stddef.h>
#include <stdint.h>

struct point {
  int x, y;
};

/* Fields of all sizes, with gaps between them. */
struct mixed {
  short a;
  _Bool b;
  double c;
  int d;
  signed char e;
  float f;
  int64_t g;
  uint32_t h;
  unsigned char i;
  uint64_t j;
  unsigned short k;
  uint32_t l;
};

struct segment {
  struct point from;
  double weight;
  struct point to;
};

struct nested {
  signed char tag;
  struct segment s;
  _Bool last;
};

struct point ns_swap(struct point p) {
  struct point r = {p.y, p.x};
  return r;
}

int ns_area(struct point a, int factor, struct point b) {
  return factor * (b.x - a.x) * (b.y - a.y);
}

double ns_sum(struct mixed m) {
  return m.a + (m.b ? 1000 : 0) + m.c + m.d + m.e + m.f + (double)m.g + m.h +
         m.i + (double)m.j + m.k + m.l;
}

struct mixed ns_make(int n) {
  struct mixed m = {(short)-n,   n & 1, n + 0.5,      2 * n,
                    (signed char)(n - 100), n + 0.25f,
                    (int64_t)n << 40, 0xfffffff0u + (unsigned)n,
                    (unsigned char)(200 + n), ~(uint64_t)n,
                    (unsigned short)(65000 + n), (uint32_t)('a' + n)};
  return m;
}

double ns_length(struct segment s) {
  return s.weight * ((s.to.x - s.from.x) + (s.to.y - s.from.y));
}

struct nested ns_nest(struct segment s, int tag) {
  struct nested n = {(signed char)tag, {s.to, 2 * s.weight, s.from}, tag > 0};
  return n;
}

void ns_scale(struct point *p, int factor) {
  if (p) {
    p->x *= factor;
    p->y *= factor;
  }
}

_Bool ns_is_null(struct point *p) { return p == NULL; }

int ns_bump(struct mixed *m) {
  m->a++;
  m->b = !m->b;
  m->c *= 2;
  m->e = -5;
  m->g++;
  m->l++;
  return m->d;
}

int *ns_turn(struct segment *s, int *count) {
  struct point p = s->from;
  s->from = s->to;
  s->to = p;
  s->weight = -s->weight;
  ++*count;
  return count;
}

void ns_text(struct point *p, uint32_t **result, size_t *length) {
  static uint32_t text[2];
  text[0] = (uint32_t)('0' + p->x);
  text[1] = (uint32_t)('0' + p->y);
  p->x = p->y = 0;
  *result = text;
  *length = 2;
}

struct point ns_move(struct point *p, struct point by) {
  struct point old = *p;
  p->x += by.x;
  p->y += by.y;
  return old;
}

struct point ns_origin = {7, 9};
struct segment ns_unit = {{0, 0}, 1.5, {1, 1}};
