/* src/js/math.c -- the functions of Math whose answers V8 works out in a way of its own, to the last digit: round (V8's
   ceiling and a half), cbrt (FreeBSD's msun, which V8 carries: C's library has another), max and min (every argument
   converted, -0 below 0) and hypot (the numbers over the greatest of them, summed as Kahan does) */
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "js.h"

double js_math_round(double x) {
    if (x != x || x == INFINITY || x == -INFINITY) return x;
    double c = ceil(x);
    return c - 0.5 > x ? c - 1 : c;
}

/* a double's bits, and a double of them */
static uint64_t bits_of(double x) {
    uint64_t b = 0;
    memcpy(&b, &x, sizeof b);
    return b;
}
static double of_bits(uint64_t b) {
    double x = 0;
    memcpy(&x, &b, sizeof x);
    return x;
}

static int minus(double x) { return (bits_of(x) >> 63) != 0; }

/* the cube root: an estimate good to five bits from the exponent's third, a polynomial's 23 bits, its value cut short so
   that its square is exact, and one step of Newton's */
double js_math_cbrt(double x) {
    uint64_t b = bits_of(x);
    uint32_t hi = (uint32_t)(b >> 32), sign = hi & 0x80000000u;
    hi ^= sign;
    if (hi >= 0x7FF00000u) return x + x;
    double t = 0;
    if (hi < 0x00100000u) {
        if (!(hi | (uint32_t)b)) return x;
        t = of_bits(0x4350000000000000ull) * x;                 /* (a denormal: 2 to the 54th times it) */
        t = of_bits((uint64_t)(sign | (((uint32_t)(bits_of(t) >> 32) & 0x7FFFFFFFu) / 3 + 696219795u)) << 32);
    } else t = of_bits((uint64_t)(sign | (hi / 3 + 715094163u)) << 32);
    double r = (t * t) * (t / x);
    t = t * ((1.87595182427177009643 + r * (-1.88497979543377169875 + r * 1.621429720105354466140)) +
             ((r * r) * r) * (-0.758397934778766047437 + r * 0.145996192886612446982));
    t = of_bits((bits_of(t) + 0x80000000ull) & 0xFFFFFFFFC0000000ull);
    double s = t * t, w = t + t;
    r = x / s;
    r = (r - t) / (w + r);
    return t + t * r;
}

jv js_math_many(js_vm *vm, int which, uint32_t args, uint32_t argc) {
    double best = which == JMM_MIN ? INFINITY : which == JMM_MAX ? -INFINITY : 0;
    int none = 0;
    vector<double> all;
    for (uint32_t i = 0; i < argc; i++) {
        double d = js_to_number(vm, js_arg(vm, args, argc, i));
        if (vm->throwing) return JV_HOLE;
        if (which == JMM_HYPOT) { d = fabs(d); push(all, d); }
        if (d != d) none = 1;
        else if (which == JMM_MIN ? d < best || (d == 0 && best == 0 && minus(d)) : d > best || (d == 0 && best == 0 && !minus(d))) best = d;
    }
    if (which == JMM_HYPOT && best == INFINITY) return jv_num(INFINITY);
    if (none) return jv_num(NAN);
    if (which != JMM_HYPOT || best == 0) return jv_num(best);
    double sum = 0, lost = 0;
    for (uint32_t i = 0; i < argc; i++) {
        double n = all[i] / best, add = n * n - lost, next = sum + add;
        lost = (next - sum) - add;
        sum = next;
    }
    return jv_num(sqrt(sum) * best);
}
