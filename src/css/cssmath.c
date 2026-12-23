/* src/css/cssmath.c -- CSS's units, and its math functions (CSS Values 4, 10; src/css/cssmath.h) as Chromium
   reads, simplifies, writes and reckons them, each measured in Chromium first.

   READING. calc() (and -webkit-calc()), min(), max(), clamp() (none for either end), round() with its
   strategies, mod(), rem(), the trigonometric and exponential functions, abs(), sign() and progress(), of
   numbers, percentages, dimensions, e, pi, infinity, -infinity and NaN, parentheses and one another, a
   hundred deep. + and - have white space on both sides. Each expression has a type, the powers of a length, a
   percentage, an angle, a time, a frequency and a resolution in it: a sum's terms are of one type (a
   percentage a length's beside a length), and what is left at the end one of those kinds, or a number.

   SIMPLIFYING, while it is read. A unit of a fixed size is its kind's own (1in is 96px, 100ms 0.1s, 1turn
   360deg). A sum is flat: one term a unit, a number first, then a percentage, then the units by their names,
   then what is no single number, in its order. A product is flat too: its number (or its one dimension) first,
   then its other factors; a number times a sum of nothing but numbers is that sum's terms each multiplied.
   A function whose arguments are all numbers of one fixed unit is its value. What multiplies two dimensions,
   or divides by one, is kept as it is written, and so is a sum or a product with it.

   WRITING. Six significant digits, infinity * 1px and NaN * 1px, an operation within another in parentheses.
   Its value: percentages of a given whole, relative lengths of given sizes. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <float.h>
#include <vector.pl>
#include "cssom.h"
#include "cssom_int.h"
#include "cssmath.h"

/* ---- units ---- */

typedef struct mm_udef { const char *name; int kind; double scale; } mm_udef;
static const mm_udef mm_units[CSS_U_N] = {
    { "", CSS_K_NUM, 1 }, { "%", CSS_K_PCT, 0 }, { "cap", CSS_K_LEN, 0 }, { "ch", CSS_K_LEN, 0 }, { "cm", CSS_K_LEN, 96 / 2.54 },
    { "cqb", CSS_K_LEN, 0 }, { "cqh", CSS_K_LEN, 0 }, { "cqi", CSS_K_LEN, 0 }, { "cqmax", CSS_K_LEN, 0 }, { "cqmin", CSS_K_LEN, 0 },
    { "cqw", CSS_K_LEN, 0 }, { "deg", CSS_K_ANGLE, 1 }, { "dpcm", CSS_K_RES, 2.54 / 96 }, { "dpi", CSS_K_RES, 1.0 / 96 },
    { "dppx", CSS_K_RES, 1 }, { "dvb", CSS_K_LEN, 0 }, { "dvh", CSS_K_LEN, 0 }, { "dvi", CSS_K_LEN, 0 }, { "dvmax", CSS_K_LEN, 0 },
    { "dvmin", CSS_K_LEN, 0 }, { "dvw", CSS_K_LEN, 0 }, { "em", CSS_K_LEN, 0 }, { "ex", CSS_K_LEN, 0 }, { "fr", CSS_K_FLEX, 0 },
    { "grad", CSS_K_ANGLE, 0.9 }, { "hz", CSS_K_FREQ, 1 }, { "ic", CSS_K_LEN, 0 }, { "in", CSS_K_LEN, 96 }, { "khz", CSS_K_FREQ, 1000 },
    { "lh", CSS_K_LEN, 0 }, { "lvb", CSS_K_LEN, 0 }, { "lvh", CSS_K_LEN, 0 }, { "lvi", CSS_K_LEN, 0 }, { "lvmax", CSS_K_LEN, 0 },
    { "lvmin", CSS_K_LEN, 0 }, { "lvw", CSS_K_LEN, 0 }, { "mm", CSS_K_LEN, 96 / 25.4 }, { "ms", CSS_K_TIME, 0.001 }, { "pc", CSS_K_LEN, 16 },
    { "pt", CSS_K_LEN, 96.0 / 72 }, { "px", CSS_K_LEN, 1 }, { "q", CSS_K_LEN, 96 / 101.6 }, { "rad", CSS_K_ANGLE, 57.29577951308232 },
    { "rcap", CSS_K_LEN, 0 }, { "rch", CSS_K_LEN, 0 }, { "rem", CSS_K_LEN, 0 }, { "rex", CSS_K_LEN, 0 }, { "ric", CSS_K_LEN, 0 },
    { "rlh", CSS_K_LEN, 0 }, { "s", CSS_K_TIME, 1 }, { "svb", CSS_K_LEN, 0 }, { "svh", CSS_K_LEN, 0 }, { "svi", CSS_K_LEN, 0 },
    { "svmax", CSS_K_LEN, 0 }, { "svmin", CSS_K_LEN, 0 }, { "svw", CSS_K_LEN, 0 }, { "turn", CSS_K_ANGLE, 360 }, { "vb", CSS_K_LEN, 0 },
    { "vh", CSS_K_LEN, 0 }, { "vi", CSS_K_LEN, 0 }, { "vmax", CSS_K_LEN, 0 }, { "vmin", CSS_K_LEN, 0 }, { "vw", CSS_K_LEN, 0 },
    { "x", CSS_K_RES, 1 }
};

static char mm_low(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static int mm_isdim(int u) { return u > CSS_U_PCT; }

int css_mu_of(const char *s, size_t n) {
    char b[8];
    if (n == 0) return CSS_U_NUM;
    if (n >= sizeof b) return -1;
    for (size_t i = 0; i < n; i++) b[i] = mm_low(s[i]);
    b[n] = 0;
    /* by their names' order, past the first two */
    int lo = 2, hi = CSS_U_N - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2, c = strcmp(mm_units[mid].name, b);
        if (c == 0) return mid;
        if (c < 0) lo = mid + 1;
        else hi = mid - 1;
    }
    return n == 1 && b[0] == '%' ? CSS_U_PCT : -1;
}
const char *css_mu_name(int u) { return u >= 0 && u < CSS_U_N ? mm_units[u].name : ""; }
int css_mu_kind(int u) { return u >= 0 && u < CSS_U_N ? mm_units[u].kind : 0; }
double css_mu_scale(int u) { return u >= 0 && u < CSS_U_N ? mm_units[u].scale : 0; }
double css_mu_view(int u, double w, double h, int vertical) {
    double least = w < h ? w : h, most = w < h ? h : w, line = vertical ? h : w, across = vertical ? w : h;
    switch (u) {
    case CSS_U_VW: case CSS_U_SVW: case CSS_U_LVW: case CSS_U_DVW: case CSS_U_CQW: return w / 100;
    case CSS_U_VH: case CSS_U_SVH: case CSS_U_LVH: case CSS_U_DVH: case CSS_U_CQH: return h / 100;
    case CSS_U_VI: case CSS_U_SVI: case CSS_U_LVI: case CSS_U_DVI: case CSS_U_CQI: return line / 100;
    case CSS_U_VB: case CSS_U_SVB: case CSS_U_LVB: case CSS_U_DVB: case CSS_U_CQB: return across / 100;
    case CSS_U_VMIN: case CSS_U_SVMIN: case CSS_U_LVMIN: case CSS_U_DVMIN: case CSS_U_CQMIN: return least / 100;
    case CSS_U_VMAX: case CSS_U_SVMAX: case CSS_U_LVMAX: case CSS_U_DVMAX: case CSS_U_CQMAX: return most / 100;
    default: return 0;
    }
}

/* ---- nodes ---- */

/* a node: a number; a sum (its terms; a complex one that is subtracted marked); a product (its number first, when it has
   one, then its factors, one that divides marked); two operands and their operator as written; a function */
enum { MO_NONE, MO_LIT, MO_SUM, MO_PROD, MO_RAW, MO_MIN, MO_MAX, MO_CLAMP, MO_ROUND, MO_MOD, MO_REM, MO_ABS, MO_SIGN, MO_HYPOT, MO_PROGRESS,
       MO_SIN, MO_COS, MO_TAN, MO_ASIN, MO_ACOS, MO_ATAN, MO_ATAN2, MO_POW, MO_SQRT, MO_LOG, MO_EXP, MO_INDEX, MO_COUNT, MO_N };
static const char *const mm_names[MO_N] = { "", "", "", "", "", "min", "max", "clamp", "round", "mod", "rem", "abs", "sign", "hypot", "progress",
                                            "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "pow", "sqrt", "log", "exp", "sibling-index",
                                            "sibling-count" };
/* round()'s strategies */
enum { MR_NEAREST, MR_UP, MR_DOWN, MR_ZERO, MR_N };
static const char *const mm_strategies[MR_N] = { "nearest", "up", "down", "to-zero" };
/* a term subtracted, a factor that divides: its operand's place marked */
enum { MM_MARK = 0x40000000, MM_DEPTH = 100, MM_ARGS = 100 };

/* a type: the powers of a length, a percentage, an angle, a time, a frequency and a resolution, five bits each about 16;
   bit 30, a percentage taken for a length. 0 is none */
enum { MT_NUM = 554189328, MT_MASK = 0x3FFFFFFF, MT_MIX = 0x40000000 };
static uint32_t mt_of_kind(int kind) {
    int slot = kind == CSS_K_LEN ? 0 : kind == CSS_K_PCT ? 1 : kind == CSS_K_ANGLE ? 2 : kind == CSS_K_TIME ? 3 : kind == CSS_K_FREQ ? 4 : 5;
    if (kind == CSS_K_NUM) return MT_NUM;
    return MT_NUM + (1u << (5 * slot));
}
static uint32_t mt_mul(uint32_t a, uint32_t b, int divide) {
    uint32_t r = 0;
    for (int k = 0; k < 6; k++) {
        int x = (int)((a >> (5 * k)) & 31) - 16, y = (int)((b >> (5 * k)) & 31) - 16;
        int z = divide ? x - y : x + y;
        if (z < -15 || z > 15) return 0;
        r |= (uint32_t)(z + 16) << (5 * k);
    }
    return r | ((a | b) & MT_MIX);
}
/* a sum's type: its terms', the same, a percentage's power a length's where one is beside the other */
static uint32_t mt_add(uint32_t a, uint32_t b) {
    if (a == b) return a;
    uint32_t x = a & MT_MASK, y = b & MT_MASK;
    uint32_t xl = x - (x & 1023) + ((x & 31) + ((x >> 5) & 31) - 16), yl = y - (y & 1023) + ((y & 31) + ((y >> 5) & 31) - 16);
    return xl == yl ? (xl + (16u << 5)) | MT_MIX : 0;
}
static int mt_is_num(uint32_t t) { return (t & MT_MASK) == MT_NUM; }

static uint32_t mm_node(css_math *m, uint32_t op, uint32_t unit, double v, uint32_t type) {
    css_mnode k;
    memset(&k, 0, sizeof k);
    if (!len(m->nd)) push(m->nd, k);
    k.op = op;
    k.unit = unit;
    k.v = v;
    k.type = type;
    k.kid = (uint32_t)len(m->kid);
    push(m->nd, k);
    return (uint32_t)len(m->nd) - 1;
}
static void mm_kid(css_math *m, uint32_t x, uint32_t kid) { push(m->kid, kid); m->nd[x].n++; }
static uint32_t mm_own_unit(int kind) {
    return kind == CSS_K_LEN ? CSS_U_PX : kind == CSS_K_ANGLE ? CSS_U_DEG : kind == CSS_K_TIME ? CSS_U_S : kind == CSS_K_FREQ ? CSS_U_HZ :
           kind == CSS_K_RES ? CSS_U_DPPX : CSS_U_NUM;
}
/* a number of a unit, a fixed one's its kind's own */
static uint32_t mm_lit(css_math *m, double v, uint32_t u) {
    int kind = css_mu_kind((int)u);
    double scale = css_mu_scale((int)u);
    if (scale != 0 && kind != CSS_K_NUM) { v *= scale; u = mm_own_unit(kind); }
    return mm_node(m, MO_LIT, u, v, mt_of_kind(kind));
}
static int mm_is_fixed(uint32_t u) { return css_mu_scale((int)u) != 0; }

/* ---- a sum ---- */

/* a sum as it is read: a value a unit, the terms that are no numbers, its type; raw, what it is once it is kept as written */
typedef struct mm_sum { double v[CSS_U_N]; uint8_t has[CSS_U_N]; vector<uint32_t> cx; uint32_t type, raw; int n; } mm_sum;
static void mm_sum_lit(mm_sum *s, uint32_t u, double v) {
    s->v[u] = s->has[u] ? s->v[u] + v : v;
    s->has[u] = 1;
}
static uint32_t mm_sum_end(css_math *m, const mm_sum *s) {
    if (s->raw) return s->raw;
    int lits = 0;
    uint32_t last = 0;
    for (uint32_t u = 0; u < CSS_U_N; u++) if (s->has[u]) { lits++; last = u; }
    if (lits == 1 && !len(s->cx)) return mm_lit(m, s->v[last], last);
    if (!lits && len(s->cx) == 1 && !(s->cx[0] & MM_MARK)) return s->cx[0];
    vector<uint32_t> ks;
    for (uint32_t u = 0; u < CSS_U_N; u++) if (s->has[u]) push(ks, mm_lit(m, s->v[u], u));
    uint32_t x = mm_node(m, MO_SUM, 0, 0, s->type);
    for (size_t k = 0; k < len(ks); k++) mm_kid(m, x, ks[k]);
    for (size_t k = 0; k < len(s->cx); k++) mm_kid(m, x, s->cx[k]);
    return x;
}
/* two operands and their operator, as written */
static uint32_t mm_raw(css_math *m, char op, uint32_t a, uint32_t b, uint32_t type) {
    if (!type) return 0;
    uint32_t x = mm_node(m, MO_RAW, (uint32_t)op, 0, type);
    mm_kid(m, x, a);
    mm_kid(m, x, b);
    return x;
}
/* a term added (or subtracted) to the sum: 0 when it is of another type */
static int mm_sum_add(css_math *m, mm_sum *s, uint32_t x, int minus) {
    uint32_t op = m->nd[x].op, xt = m->nd[x].type;
    if (s->n && !(s->type = mt_add(s->type, xt))) return 0;
    if (!s->n) s->type = xt;
    if (s->n && (s->raw || op == MO_RAW)) {
        uint32_t left = mm_sum_end(m, s);
        s->raw = mm_raw(m, minus ? '-' : '+', left, x, s->type);
        return s->raw != 0;
    }
    s->n++;
    if (op == MO_RAW) { s->raw = x; return 1; }
    if (op == MO_LIT) { mm_sum_lit(s, m->nd[x].unit, minus ? -m->nd[x].v : m->nd[x].v); return 1; }
    if (op != MO_SUM) { push(s->cx, x | (minus ? MM_MARK : 0)); return 1; }
    for (uint32_t k = 0; k < m->nd[x].n; k++) {
        uint32_t t = m->kid[m->nd[x].kid + k], c = t & ~(uint32_t)MM_MARK;
        if (m->nd[c].op == MO_LIT) mm_sum_lit(s, m->nd[c].unit, minus ? -m->nd[c].v : m->nd[c].v);
        else push(s->cx, minus ? t ^ MM_MARK : t);
    }
    return 1;
}

/* ---- a product ---- */

/* a product as it is read: its number (has: there is one), its other factors, its type; raw as a sum's */
typedef struct mm_prod { double v; uint32_t unit; int has; vector<uint32_t> cx; uint32_t type, raw; int n; } mm_prod;
/* a sum of nothing but numbers */
static int mm_all_lits(const css_math *m, uint32_t x) {
    if (m->nd[x].op != MO_SUM) return 0;
    for (uint32_t k = 0; k < m->nd[x].n; k++) if (m->nd[m->kid[m->nd[x].kid + k] & ~(uint32_t)MM_MARK].op != MO_LIT) return 0;
    return 1;
}
/* such a sum, each term times by, or divided by it */
static uint32_t mm_spread(css_math *m, uint32_t x, double by, int divide) {
    vector<uint32_t> ks;
    uint32_t n = m->nd[x].n, kid = m->nd[x].kid, type = m->nd[x].type;
    for (uint32_t k = 0; k < n; k++) {
        uint32_t t = m->kid[kid + k];
        double v = m->nd[t].v;
        push(ks, mm_lit(m, divide ? v / by : v * by, m->nd[t].unit));
    }
    uint32_t s = mm_node(m, MO_SUM, 0, 0, type);
    for (size_t k = 0; k < len(ks); k++) mm_kid(m, s, ks[k]);
    return s;
}
static uint32_t mm_prod_end(css_math *m, const mm_prod *s) {
    if (s->raw) return s->raw;
    size_t n = len(s->cx);
    if (!n) return mm_lit(m, s->v, s->unit);
    int one = !s->has || (s->v == 1 && s->unit == CSS_U_NUM), first_divides = (s->cx[0] & MM_MARK) != 0;
    if (one && n == 1 && !first_divides) return s->cx[0];
    uint32_t c = !one || first_divides ? mm_lit(m, s->has ? s->v : 1, s->unit) : 0;
    uint32_t x = mm_node(m, MO_PROD, 0, 0, s->type);
    if (c) mm_kid(m, x, c);
    for (size_t k = 0; k < n; k++) mm_kid(m, x, s->cx[k]);
    return x;
}
static void mm_prod_lit(mm_prod *s, double v, uint32_t unit) {
    s->v = s->has ? s->v * v : v;
    if (!s->has || unit != CSS_U_NUM) s->unit = unit;
    s->has = 1;
}
/* a factor multiplied into the product, or dividing it: 0 when it has no type then */
static int mm_prod_mul(css_math *m, mm_prod *s, uint32_t x, int divide) {
    uint32_t op = m->nd[x].op, xt = m->nd[x].type;
    double xv = m->nd[x].v;
    int num = op == MO_LIT && m->nd[x].unit == CSS_U_NUM;
    if (!s->n) {
        s->n = 1;
        s->type = xt;
        if (op == MO_RAW) s->raw = x;
        else if (op == MO_LIT) mm_prod_lit(s, xv, m->nd[x].unit);
        else if (op == MO_PROD) {
            for (uint32_t k = 0; k < m->nd[x].n; k++) {
                uint32_t t = m->kid[m->nd[x].kid + k];
                if (k == 0 && m->nd[t & ~(uint32_t)MM_MARK].op == MO_LIT && !(t & MM_MARK)) mm_prod_lit(s, m->nd[t].v, m->nd[t].unit);
                else push(s->cx, t);
            }
        } else push(s->cx, x);
        return 1;
    }
    uint32_t type = mt_mul(s->type, xt, divide);
    if (!type) return 0;
    /* two dimensions, a dimension beneath, or what is so already: as written, a number that divides one that multiplies */
    if (s->raw || op == MO_RAW || (!mt_is_num(xt) && (divide || !mt_is_num(s->type)))) {
        uint32_t left = mm_prod_end(m, s);
        s->type = type;
        if (divide && num && xv != 0) s->raw = mm_raw(m, '*', left, mm_lit(m, 1 / xv, CSS_U_NUM), type);
        else s->raw = mm_raw(m, divide ? '/' : '*', left, x, type);
        return s->raw != 0;
    }
    s->type = type;
    int alone = !s->has && len(s->cx) == 1 && !(s->cx[0] & MM_MARK) && mm_all_lits(m, s->cx[0]);
    if (num && alone) { s->cx[0] = mm_spread(m, s->cx[0], xv, divide); return 1; }
    if (!divide && s->has && s->unit == CSS_U_NUM && !len(s->cx) && mm_all_lits(m, x)) {
        push(s->cx, mm_spread(m, x, s->v, 0));
        s->has = 0;
        return 1;
    }
    if (num && divide) {
        if (!len(s->cx)) { s->v /= xv; return 1; }
        if (xv == 0) { push(s->cx, x | MM_MARK); return 1; }
        if (s->has) s->v /= xv;
        else mm_prod_lit(s, 1 / xv, CSS_U_NUM);
        return 1;
    }
    if (divide) { push(s->cx, x | MM_MARK); return 1; }
    if (op == MO_LIT) { mm_prod_lit(s, xv, m->nd[x].unit); return 1; }
    if (op != MO_PROD) { push(s->cx, x); return 1; }
    for (uint32_t k = 0; k < m->nd[x].n; k++) {
        uint32_t t = m->kid[m->nd[x].kid + k];
        if (k == 0 && !(t & MM_MARK) && m->nd[t].op == MO_LIT) mm_prod_lit(s, m->nd[t].v, m->nd[t].unit);
        else push(s->cx, t);
    }
    return 1;
}

/* ---- the functions' values ---- */

static double mm_nan(void) { return (double)NAN; }
static double mm_least(double a, double b) { return isnan(a) || isnan(b) ? mm_nan() : a < b || (a == b && signbit(a)) ? a : b; }
static double mm_most(double a, double b) { return isnan(a) || isnan(b) ? mm_nan() : a > b || (a == b && !signbit(a)) ? a : b; }
/* round(), mod() and rem() of a to b (CSS Values 4, 10.3, infinities and all) */
static double mm_step(uint32_t op, uint32_t how, double a, double b) {
    if (isnan(a) || isnan(b) || b == 0) return mm_nan();
    int neg = signbit(a) != 0;
    if (isinf(a)) return op != MO_ROUND || isinf(b) ? mm_nan() : a;
    if (isinf(b)) {
        if (op == MO_REM) return a;
        if (op == MO_MOD) return neg == (signbit(b) != 0) ? a : mm_nan();
        if (how == MR_UP && a > 0) return (double)INFINITY;
        if (how == MR_DOWN && a < 0) return -(double)INFINITY;
        return neg ? -0.0 : 0.0;
    }
    if (op == MO_MOD) return a - floor(a / b) * b;
    if (op == MO_REM) return a - trunc(a / b) * b;
    b = fabs(b);
    double q = a / b;
    q = how == MR_UP ? ceil(q) : how == MR_DOWN ? floor(q) : how == MR_ZERO ? trunc(q) : floor(q + 0.5);
    return q * b;
}
/* an angle in degrees, exact at each eighth of a turn as Blink's */
static double mm_trig(uint32_t op, double d) {
    double q = d / 90;
    if (d > -90000000.0 && d < 90000000.0 && op != MO_TAN && q == floor(q)) {
        int n = (int)q & 3;
        double s = n == 1 ? 1 : n == 3 ? -1 : 0, c = n == 0 ? 1 : n == 2 ? -1 : 0;
        return op == MO_SIN ? s : c;
    }
    q = d / 45;
    if (d > -90000000.0 && d < 90000000.0 && op == MO_TAN && q == floor(q)) {
        int n = (int)q & 7;
        double inf = (double)INFINITY;
        return n == 1 || n == 5 ? 1 : n == 3 || n == 7 ? -1 : n == 2 ? inf : n == 6 ? -inf : 0;
    }
    double r = d * 3.14159265358979323846 / 180;
    return op == MO_SIN ? sin(r) : op == MO_COS ? cos(r) : tan(r);
}
/* a function of n values, its arguments', each in its kind's own unit; num: the first is a number (a trigonometric
   function's in radians) */
static double mm_apply(uint32_t op, uint32_t how, const double *a, uint32_t n, int num) {
    double r = a[0], deg = 57.29577951308232;
    switch (op) {
    case MO_MIN: for (uint32_t k = 1; k < n; k++) r = mm_least(r, a[k]); return r;
    case MO_MAX: for (uint32_t k = 1; k < n; k++) r = mm_most(r, a[k]); return r;
    case MO_CLAMP: return n == 3 ? mm_most(a[0], mm_least(a[1], a[2])) : r;
    case MO_ROUND: return mm_step(op, how, a[0], n > 1 ? a[1] : 1);
    case MO_MOD: case MO_REM: return n > 1 ? mm_step(op, 0, a[0], a[1]) : mm_nan();
    case MO_ABS: return fabs(r);
    case MO_SIGN: return isnan(r) || r == 0 ? r : r > 0 ? 1 : -1;
    case MO_HYPOT: {
        double s = 0;
        for (uint32_t k = 0; k < n; k++) s = isnan(a[k]) || isnan(s) ? mm_nan() : hypot(s, a[k]);
        return s;
    }
    case MO_PROGRESS: {
        if (n < 3) return mm_nan();
        double p = (a[0] - a[1]) / (a[2] - a[1]);
        return isnan(p) ? p : p < 0 ? 0 : p > 1 ? 1 : p;
    }
    case MO_SIN: case MO_COS: case MO_TAN: return isinf(r) || isnan(r) ? mm_nan() : num ? (op == MO_SIN ? sin(r) : op == MO_COS ? cos(r) : tan(r)) : mm_trig(op, r);
    case MO_ASIN: return asin(r) * deg;
    case MO_ACOS: return acos(r) * deg;
    case MO_ATAN: return atan(r) * deg;
    case MO_ATAN2: return n > 1 ? atan2(a[0], a[1]) * deg : mm_nan();
    case MO_POW: return n > 1 ? pow(a[0], a[1]) : mm_nan();
    case MO_SQRT: return sqrt(r);
    case MO_LOG: return n > 1 ? (a[1] == 1 ? mm_nan() : log(r) / log(a[1])) : log(r);
    case MO_EXP: return exp(r);
    default: return mm_nan();
    }
}

/* ---- the functions ---- */

/* the least and the most arguments, and what they are: 1 all of one type, which the value is; 2 all of one type, the value a
   number; 3 numbers, the value a number; 4 a number or an angle, the value a number; 5 numbers, the value an angle; 6 all of
   one type, the value an angle; 7 one of any type, the value a number */
typedef struct mm_fdef { uint8_t least, most, how; } mm_fdef;
static const mm_fdef mm_fns[MO_N] = {
    { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 }, { 1, 255, 1 }, { 1, 255, 1 }, { 3, 3, 1 }, { 1, 2, 1 }, { 2, 2, 1 }, { 2, 2, 1 },
    { 1, 1, 1 }, { 1, 1, 7 }, { 1, MM_ARGS, 1 }, { 3, 3, 2 }, { 1, 1, 4 }, { 1, 1, 4 }, { 1, 1, 4 }, { 1, 1, 5 }, { 1, 1, 5 }, { 1, 1, 5 }, { 2, 2, 6 },
    { 2, 2, 3 }, { 1, 1, 3 }, { 1, 2, 3 }, { 1, 1, 7 }, { 0, 0, 0 }, { 0, 0, 0 }
};
static uint32_t mm_fn_type(const css_math *m, uint32_t op, const vector<uint32_t> *arg) {
    int how = mm_fns[op].how;
    uint32_t t = m->nd[(*arg)[0]].type;
    if (how == 7) return MT_NUM;
    if (how == 4) return mt_is_num(t) || t == mt_of_kind(CSS_K_ANGLE) ? MT_NUM : 0;
    for (size_t k = 0; k < len(*arg); k++) {
        uint32_t u = m->nd[(*arg)[k]].type;
        if (how == 3 || how == 5) { if (!mt_is_num(u)) return 0; }
        else if (k && !(t = mt_add(t, u))) return 0;
    }
    return how == 1 ? t : how == 5 || how == 6 ? mt_of_kind(CSS_K_ANGLE) : MT_NUM;
}
/* a function of its arguments, its value where they are all numbers of one fixed unit (progress()'s of any one) */
static uint32_t mm_fn(css_math *m, uint32_t op, uint32_t how, const vector<uint32_t> *arg) {
    uint32_t n = (uint32_t)len(*arg);
    if (!n || n < mm_fns[op].least || (mm_fns[op].most < 255 && n > mm_fns[op].most)) return 0;
    uint32_t type = mm_fn_type(m, op, arg);
    if (!type) return 0;
    if ((op == MO_MIN || op == MO_MAX) && n == 1) return (*arg)[0];
    int fold = 1;
    uint32_t u = m->nd[(*arg)[0]].unit;
    for (uint32_t k = 0; k < n && fold; k++) {
        css_mnode a = m->nd[(*arg)[k]];
        if (a.op != MO_LIT || a.unit != u || (!mm_is_fixed(u) && op != MO_PROGRESS)) fold = 0;
    }
    if (fold) {
        vector<double> v;
        for (uint32_t k = 0; k < n; k++) push(v, m->nd[(*arg)[k]].v);
        double r = mm_apply(op, how, data(v), n, u == CSS_U_NUM);
        int kind = mt_is_num(type) ? CSS_K_NUM : type == mt_of_kind(CSS_K_ANGLE) && mm_fns[op].how >= 5 ? CSS_K_ANGLE : css_mu_kind((int)u);
        return mm_lit(m, r, mm_own_unit(kind));
    }
    uint32_t x = mm_node(m, op, how, 0, type);
    for (uint32_t k = 0; k < n; k++) mm_kid(m, x, (*arg)[k]);
    return x;
}

/* ---- reading ---- */

/* what is read: its text, tokens and how; how deep it is in parentheses and functions */
typedef struct mm_rd { const char *p; const vector<css_omt> *tk; const css_mctx *c; int how, depth; } mm_rd;
static uint32_t mm_read_sum(css_math *m, mm_rd *r, uint32_t *i, uint32_t b);

static int mm_fn_of(const mm_rd *r, const css_omt *t) {
    for (int k = MO_MIN; k < MO_N; k++) {
        if (!css_omt_is(r->p, t, mm_names[k])) continue;
        return r->how & CSS_MATH_SIZES ? (k <= MO_CLAMP ? k : 0) : k >= MO_INDEX && !(r->how & CSS_MATH_ELEMENT) ? 0 : k;
    }
    return 0;
}
/* round()'s strategy at *i, a comma after it: *i past both, 1; no such word 0; one with no comma after it -1 */
static int mm_strategy(const mm_rd *r, uint32_t *i, uint32_t e, uint32_t *how) {
    uint32_t k = css_omt_skip(r->tk, *i, e);
    if (k >= e || (*r->tk)[k].t != OT_IDENT) return 0;
    for (uint32_t s = 0; s < MR_N; s++) {
        if (!css_omt_is(r->p, &(*r->tk)[k], mm_strategies[s])) continue;
        *how = s;
        k = css_omt_skip(r->tk, k + 1, e);
        if (k >= e || (*r->tk)[k].t != OT_COMMA) return -1;
        *i = k + 1;
        return 1;
    }
    return 0;
}
/* a function's arguments [i, e), a comma apart */
static uint32_t mm_read_fn(css_math *m, mm_rd *r, uint32_t op, uint32_t i, uint32_t e) {
    vector<uint32_t> arg;
    uint32_t how = 0, none = 0, n = 0;
    if (op == MO_ROUND && mm_strategy(r, &i, e, &how) < 0) return 0;
    for (;;) {
        uint32_t k = css_omt_skip(r->tk, i, e), x = 0;
        if (op == MO_CLAMP && k < e && n < 3 && n != 1 && css_omt_is(r->p, &(*r->tk)[k], "none") && !(r->how & CSS_MATH_SIZES)) {
            none |= n ? 2 : 1;
            i = k + 1;
        } else {
            x = mm_read_sum(m, r, &i, e);
            if (!x) return 0;
            push(arg, x);
        }
        n++;
        i = css_omt_skip(r->tk, i, e);
        if (i >= e) break;
        if ((*r->tk)[i].t != OT_COMMA) return 0;
        i++;
    }
    if (op == MO_CLAMP && none) {
        /* clamp() with an end none: the other's min() or max(), or its value */
        if (n != 3) return 0;
        return mm_fn(m, none == 1 ? MO_MIN : MO_MAX, 0, &arg);
    }
    /* a step left out is 1, a number's */
    if (op == MO_ROUND && len(arg) == 1) {
        if (!mt_is_num(m->nd[arg[0]].type)) return 0;
        push(arg, mm_lit(m, 1, CSS_U_NUM));
    }
    return mm_fn(m, op, how, &arg);
}
/* a number, a percentage, a dimension, a constant, a parenthesis or a function at *i */
static uint32_t mm_read_value(css_math *m, mm_rd *r, uint32_t *i, uint32_t b) {
    *i = css_omt_skip(r->tk, *i, b);
    if (*i >= b) return 0;
    css_omt t = (*r->tk)[*i];
    double v = t.v > FLT_MAX ? FLT_MAX : t.v < -FLT_MAX ? -FLT_MAX : t.v;
    if (t.t == OT_NUM) { (*i)++; return mm_lit(m, v, CSS_U_NUM); }
    if (t.t == OT_PCT) {
        (*i)++;
        if (r->c && r->c->pct >= 0) return mm_lit(m, v * r->c->pct / 100, CSS_U_PX);
        return r->how & CSS_MATH_SIZES ? 0 : mm_lit(m, v, CSS_U_PCT);
    }
    if (t.t == OT_DIM) {
        vector<char> u;
        css_omt_unit(r->p, &t, &u);
        int k = css_mu_of(data(u), len(u));
        if (k <= 0 || k == CSS_U_FR || (r->how & CSS_MATH_SIZES && css_mu_kind(k) != CSS_K_LEN)) return 0;
        (*i)++;
        if (r->c && r->c->px && css_mu_kind(k) == CSS_K_LEN && css_mu_scale(k) == 0) {
            double one = r->c->px(k, r->c->em, r->c->rem);
            if (one >= 0) return mm_lit(m, v * one, CSS_U_PX);
        }
        return mm_lit(m, v, (uint32_t)k);
    }
    if (t.t == OT_IDENT) {
        if (r->how & CSS_MATH_SIZES) return 0;
        (*i)++;
        double inf = (double)INFINITY;
        if (css_omt_is(r->p, &t, "e")) return mm_lit(m, 2.71828182845904523536, CSS_U_NUM);
        if (css_omt_is(r->p, &t, "pi")) return mm_lit(m, 3.14159265358979323846, CSS_U_NUM);
        if (css_omt_is(r->p, &t, "infinity")) return mm_lit(m, inf, CSS_U_NUM);
        if (css_omt_is(r->p, &t, "-infinity")) return mm_lit(m, -inf, CSS_U_NUM);
        if (css_omt_is(r->p, &t, "nan")) return mm_lit(m, mm_nan(), CSS_U_NUM);
        return 0;
    }
    if ((t.t != OT_LPAREN && t.t != OT_FUNC) || r->depth >= MM_DEPTH) return 0;
    uint32_t e = t.m < b ? t.m : b, k = *i + 1, x;
    int op = 0;
    if (t.t == OT_FUNC && !css_omt_is(r->p, &t, "calc") && ((r->how & CSS_MATH_SIZES) || !css_omt_is(r->p, &t, "-webkit-calc")) && !(op = mm_fn_of(r, &t))) return 0;
    if (op >= MO_INDEX) {
        *i = e < b ? e + 1 : b;
        if (css_omt_skip(r->tk, k, e) != e) return 0;
        return mm_node(m, (uint32_t)op, 0, 0, MT_NUM);
    }
    r->depth++;
    if (op) x = mm_read_fn(m, r, (uint32_t)op, k, e);
    else {
        x = mm_read_sum(m, r, &k, e);
        if (css_omt_skip(r->tk, k, e) != e) x = 0;
    }
    r->depth--;
    *i = e < b ? e + 1 : b;
    return x;
}
static uint32_t mm_read_product(css_math *m, mm_rd *r, uint32_t *i, uint32_t b) {
    mm_prod s;
    memset(&s, 0, sizeof s);
    for (;;) {
        uint32_t k = css_omt_skip(r->tk, *i, b);
        int divide = 0;
        if (s.n) {
            if (k >= b || (*r->tk)[k].t != OT_DELIM) break;
            char c = r->p[(*r->tk)[k].s];
            if (c != '*' && c != '/') break;
            divide = c == '/';
            k++;
        }
        uint32_t x = mm_read_value(m, r, &k, b);
        if (!x || !mm_prod_mul(m, &s, x, divide)) return 0;
        if ((r->how & CSS_MATH_SIZES) && s.raw) return 0;
        *i = k;
    }
    return mm_prod_end(m, &s);
}
static uint32_t mm_read_sum(css_math *m, mm_rd *r, uint32_t *i, uint32_t b) {
    mm_sum s;
    memset(&s, 0, sizeof s);
    for (;;) {
        uint32_t k = css_omt_skip(r->tk, *i, b);
        int minus = 0;
        if (s.n) {
            if (k >= b || (*r->tk)[k].t != OT_DELIM) break;
            char c = r->p[(*r->tk)[k].s];
            if (c != '+' && c != '-') break;
            /* white space on both sides */
            if (k == *i || k + 1 >= b || (*r->tk)[k + 1].t != OT_WS) return 0;
            minus = c == '-';
            k++;
        }
        uint32_t x = mm_read_product(m, r, &k, b);
        if (!x || !mm_sum_add(m, &s, x, minus)) return 0;
        *i = k;
    }
    return mm_sum_end(m, &s);
}

uint32_t css_math_read(css_math *m, const char *p, const vector<css_omt> *tk, uint32_t a, uint32_t b, int how) {
    return css_math_read_at(m, p, tk, a, b, how, 0);
}
uint32_t css_math_read_at(css_math *m, const char *p, const vector<css_omt> *tk, uint32_t a, uint32_t b, int how, const css_mctx *at_) {
    clear(m->nd);
    clear(m->kid);
    mm_rd r;
    r.p = p;
    r.tk = tk;
    r.how = how;
    r.c = at_;
    r.depth = 0;
    a = css_omt_skip(tk, a, b);
    while (b > a && (*tk)[b - 1].t == OT_WS) b--;
    if (a >= b || (*tk)[a].t != OT_FUNC) return 0;
    uint32_t i = a, x = mm_read_value(m, &r, &i, b);
    if (!x || i != b || !css_math_kind(m, x)) return 0;
    return x;
}
int css_math_kind(const css_math *m, uint32_t root) {
    uint32_t t = m->nd[root].type;
    if (mt_is_num(t)) return CSS_K_NUM;
    for (int k = CSS_K_LEN; k <= CSS_K_RES; k *= 2) if ((t & MT_MASK) == mt_of_kind(k)) return k == CSS_K_LEN && (t & MT_MIX) ? CSS_K_LEN | CSS_K_PCT : k;
    return 0;
}
int css_math_sum(const css_math *m, uint32_t root, double *px, double *pct) {
    css_mnode k = m->nd[root];
    *px = 0;
    *pct = 0;
    if (k.op != MO_LIT && k.op != MO_SUM) return 0;
    for (uint32_t i = 0; i < (k.op == MO_SUM ? k.n : 1); i++) {
        uint32_t t = k.op == MO_SUM ? m->kid[k.kid + i] : root;
        if ((t & MM_MARK) || m->nd[t].op != MO_LIT) return 0;
        css_mnode q = m->nd[t];
        if (q.unit == CSS_U_PX) *px += q.v;
        else if (q.unit == CSS_U_PCT) *pct += q.v;
        else return 0;
    }
    return 1;
}
int css_math_plain(const css_math *m, uint32_t root, double *v, int *u) {
    if (m->nd[root].op != MO_LIT) return 0;
    *v = m->nd[root].v;
    *u = (int)m->nd[root].unit;
    return 1;
}

/* ---- writing ---- */

static void mm_cat(vector<char> *out, const char *s) { append_range(*out, s, strlen(s)); }
static int mm_exact;        /* css_math_text_exact is at work */
void css_math_num_exact(double v, vector<char> *out) {
    char b[48];
    int n = snprintf(b, sizeof b, "%g", v);
    if ((float)strtod(b, 0) != (float)v) n = snprintf(b, sizeof b, "%.9g", v);
    if (n > 0) append_range(*out, b, (size_t)n);
}
static void mm_num_text(double v, uint32_t unit, vector<char> *out) {
    if (isnan(v) || isinf(v)) {
        mm_cat(out, isnan(v) ? "NaN" : v > 0 ? "infinity" : "-infinity");
        if (unit == CSS_U_NUM) return;
        mm_cat(out, " * 1");
    } else if (mm_exact) css_math_num_exact(v == 0 ? 0 : v, out);
    else css_omx_num(v == 0 ? 0 : v, out);
    mm_cat(out, css_mu_name((int)unit));
}
static void mm_text(const css_math *m, uint32_t x, vector<char> *out);
/* an operand: an operation in parentheses */
static void mm_operand(const css_math *m, uint32_t x, vector<char> *out) {
    int op = m->nd[x].op == MO_SUM || m->nd[x].op == MO_PROD || m->nd[x].op == MO_RAW;
    if (op) push(*out, '(');
    mm_text(m, x, out);
    if (op) push(*out, ')');
}
static void mm_text(const css_math *m, uint32_t x, vector<char> *out) {
    css_mnode k = m->nd[x];
    if (k.op == MO_LIT) { mm_num_text(k.v, k.unit, out); return; }
    if (k.op == MO_RAW) {
        mm_operand(m, m->kid[k.kid], out);
        push(*out, ' ');
        push(*out, (char)k.unit);
        push(*out, ' ');
        mm_operand(m, m->kid[k.kid + 1], out);
        return;
    }
    if (k.op == MO_SUM || k.op == MO_PROD) {
        for (uint32_t i = 0; i < k.n; i++) {
            uint32_t t = m->kid[k.kid + i], c = t & ~(uint32_t)MM_MARK;
            if (k.op == MO_PROD) {
                if (i) mm_cat(out, t & MM_MARK ? " / " : " * ");
                mm_operand(m, c, out);
                continue;
            }
            css_mnode q = m->nd[c];
            int minus = i && (q.op == MO_LIT ? signbit(q.v) != 0 : (t & MM_MARK) != 0);
            if (i) mm_cat(out, minus ? " - " : " + ");
            if (q.op == MO_LIT) mm_num_text(minus ? -q.v : q.v, q.unit, out);
            else mm_operand(m, c, out);
        }
        return;
    }
    mm_cat(out, mm_names[k.op]);
    push(*out, '(');
    if (k.op >= MO_INDEX) { push(*out, ')'); return; }
    if (k.op == MO_ROUND && k.unit) { mm_cat(out, mm_strategies[k.unit]); mm_cat(out, ", "); }
    for (uint32_t i = 0; i < k.n; i++) {
        uint32_t c = m->kid[k.kid + i];
        if (k.op == MO_ROUND && i == 1 && m->nd[c].op == MO_LIT && m->nd[c].unit == CSS_U_NUM && m->nd[c].v == 1) break;
        if (i) mm_cat(out, ", ");
        mm_text(m, c, out);
    }
    push(*out, ')');
}
void css_math_text(const css_math *m, uint32_t root, vector<char> *out) {
    int bare = (m->nd[root].op >= MO_MIN && m->nd[root].op <= MO_PROGRESS) || m->nd[root].op >= MO_INDEX;
    if (!bare) mm_cat(out, "calc(");
    mm_text(m, root, out);
    if (!bare) push(*out, ')');
}

/* ---- its value ---- */

void css_math_text_exact(const css_math *m, uint32_t root, vector<char> *out) {
    mm_exact = 1;
    css_math_text(m, root, out);
    mm_exact = 0;
}
int css_math_is(const char *name, size_t n) {
    if (n < 3 || n > 12) return 0;
    char b[16];
    for (size_t i = 0; i < n; i++) b[i] = mm_low(name[i]);
    b[n] = 0;
    if (strcmp(b, "calc") == 0 || strcmp(b, "-webkit-calc") == 0) return 1;
    for (int k = MO_MIN; k < MO_INDEX; k++) if (strcmp(b, mm_names[k]) == 0) return 1;
    return 0;
}
uint64_t css_math_units(const css_math *m) {
    uint64_t s = 0;
    for (size_t k = 1; k < len(m->nd); k++)
        if (m->nd[k].op == MO_LIT && css_mu_kind((int)m->nd[k].unit) == CSS_K_LEN && !mm_is_fixed(m->nd[k].unit)) s |= (uint64_t)1 << m->nd[k].unit;
    return s;
}
double css_math_value(const css_math *m, uint32_t root, const double *per, double pct, int has_pct, int *ok) {
    css_mnode k = m->nd[root];
    if (k.op == MO_LIT) {
        if (k.unit == CSS_U_PCT) { if (!has_pct) *ok = 0; return k.v * pct / 100; }
        if (mm_isdim((int)k.unit) && !mm_is_fixed(k.unit)) return k.v * per[k.unit];
        return k.v;
    }
    if (k.op == MO_RAW) {
        double a = css_math_value(m, m->kid[k.kid], per, pct, has_pct, ok), b = css_math_value(m, m->kid[k.kid + 1], per, pct, has_pct, ok);
        return k.unit == '+' ? a + b : k.unit == '-' ? a - b : k.unit == '*' ? a * b : a / b;
    }
    if (k.op == MO_SUM || k.op == MO_PROD) {
        double r = 0;
        for (uint32_t i = 0; i < k.n; i++) {
            uint32_t t = m->kid[k.kid + i];
            double v = css_math_value(m, t & ~(uint32_t)MM_MARK, per, pct, has_pct, ok);
            int mark = (t & MM_MARK) != 0;
            if (i == 0) r = k.op == MO_SUM && mark ? -v : v;
            else if (k.op == MO_SUM) r = mark ? r - v : r + v;
            else r = mark ? r / v : r * v;
        }
        return r;
    }
    if (k.op >= MO_INDEX) { *ok = 0; return 0; }
    vector<double> a;
    for (uint32_t i = 0; i < k.n; i++) push(a, css_math_value(m, m->kid[k.kid + i], per, pct, has_pct, ok));
    return mm_apply(k.op, k.unit, data(a), k.n, k.n && mt_is_num(m->nd[m->kid[k.kid]].type));
}
