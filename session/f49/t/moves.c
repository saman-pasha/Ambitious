#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef struct big { char s[300]; int n; double d[40]; struct { short a, b; } p[9]; } big;
typedef struct own_s { own char *p; int pad[80]; } own_s;
struct __attribute__((packed)) pk { char c; int v[70]; };
struct holds { char c; struct pk q; big b; };
static unsigned sum(const void *p, size_t n) { const unsigned char *b = p; unsigned h = 2166136261u; for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u; return h; }
static void fill(big *b, int k) { memset(b, 0, sizeof *b); for (int i = 0; i < 300; i++) b->s[i] = (char)(i * k); b->n = k; for (int i = 0; i < 40; i++) b->d[i] = i * 0.5 + k; for (int i = 0; i < 9; i++) { b->p[i].a = (short)(i + k); b->p[i].b = (short)(i - k); } }
static big twice(big b) { b.n *= 2; return b; }
static int first(big b, int i) { return b.s[i] + b.n; }
static big pick(big *t, int i) { return t[i]; }
int idx;
static int next(void) { return idx++; }
int main(void) {
    big a, b, c, t[4] = {0};
    fill(&a, 3); fill(&b, 5);
    big z = {0};
    printf("zero %u %u\n", sum(&z, sizeof z), sum(t, sizeof t));
    c = b = a;                                   /* chained: the value goes on after the store */
    printf("chain %u %u %u\n", sum(&a, sizeof a), sum(&b, sizeof b), sum(&c, sizeof c));
    fill(&b, 7); t[next()] = b; t[next()] = a; t[next() + 1] = t[0];
    printf("array %u idx %d\n", sum(t, sizeof t), idx);
    a = a; printf("self %u\n", sum(&a, sizeof a));
    int m = (c = t[1]).n; printf("member of an assignment %d %u\n", m, sum(&c, sizeof c));
    big sw = a; a = b; b = sw; printf("swap %u %u\n", sum(&a, sizeof a), sum(&b, sizeof b));
    big u = twice(a); printf("by value %d %d %d %d\n", u.n, a.n, first(b, 9), pick(t, 3).n);
    big *h = malloc(3 * sizeof *h); if (!h) return 1;
    h[0] = twice(twice(b)); h[1] = h[0]; h[2] = idx > 2 ? h[1] : a; printf("heap %d %d %u\n", h[1].n, h[2].n, sum(&h[2], sizeof h[2]));
    struct holds w = {0}; w.q.v[3] = 9; w.b = h[2]; struct holds w2 = w; struct pk q = w2.q; w2.q = q; w.q = w2.q; printf("packed %d %d %u\n", q.v[3], w.q.v[3], sum(&w2.b, sizeof w2.b));
    big init = { .n = 4, .s = "abc", .d = { 1.5 } }; char text[400] = "hello"; printf("init %u %u\n", sum(&init, sizeof init), sum(text, sizeof text));
    volatile big vo; vo = a; big back = vo; printf("volatile %u\n", sum(&back, sizeof back));
    big *pa = &a, *pb = &b; *pa = *pb; pb->n = 77; printf("through pointers %d %d\n", pa->n, pb->n);
    big lit = (big){ .n = 12 }; lit = (big){ .n = lit.n + 1, .p = { [2] = { 1, 2 } } }; printf("literal %d %d %d\n", lit.n, lit.p[2].b, lit.s[0]);
    free(h);
    return 0;
}
