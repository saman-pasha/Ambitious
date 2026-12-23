/* src/css/cssmath.h -- CSS's units and its math functions (CSS Values 4, 6 and 10) as Chromium has them
   (src/css/cssmath.c): a math function's tokens read into a tree, checked and simplified as Blink does
   while it reads it, written back as Blink writes it, and its value in an environment. Include it after
   <vector.pl>, src/css/cssom.h and src/css/cssom_int.h. */
#ifndef AMB_CSSMATH_H
#define AMB_CSSMATH_H
#include <stdint.h>
#include <stddef.h>

/* the units, a number's (none) and a percentage's first, then by their names, the order a written sum has */
enum {
    CSS_U_NUM, CSS_U_PCT, CSS_U_CAP, CSS_U_CH, CSS_U_CM, CSS_U_CQB, CSS_U_CQH, CSS_U_CQI, CSS_U_CQMAX, CSS_U_CQMIN, CSS_U_CQW,
    CSS_U_DEG, CSS_U_DPCM, CSS_U_DPI, CSS_U_DPPX, CSS_U_DVB, CSS_U_DVH, CSS_U_DVI, CSS_U_DVMAX, CSS_U_DVMIN, CSS_U_DVW,
    CSS_U_EM, CSS_U_EX, CSS_U_FR, CSS_U_GRAD, CSS_U_HZ, CSS_U_IC, CSS_U_IN, CSS_U_KHZ, CSS_U_LH, CSS_U_LVB, CSS_U_LVH, CSS_U_LVI,
    CSS_U_LVMAX, CSS_U_LVMIN, CSS_U_LVW, CSS_U_MM, CSS_U_MS, CSS_U_PC, CSS_U_PT, CSS_U_PX, CSS_U_Q, CSS_U_RAD, CSS_U_RCAP,
    CSS_U_RCH, CSS_U_REM, CSS_U_REX, CSS_U_RIC, CSS_U_RLH, CSS_U_S, CSS_U_SVB, CSS_U_SVH, CSS_U_SVI, CSS_U_SVMAX, CSS_U_SVMIN,
    CSS_U_SVW, CSS_U_TURN, CSS_U_VB, CSS_U_VH, CSS_U_VI, CSS_U_VMAX, CSS_U_VMIN, CSS_U_VW, CSS_U_X, CSS_U_N
};
/* what a value is: a unit's kind, and a math function's (a length with percentages in it has both) */
enum { CSS_K_NUM = 1, CSS_K_LEN = 2, CSS_K_PCT = 4, CSS_K_ANGLE = 8, CSS_K_TIME = 16, CSS_K_FREQ = 32, CSS_K_RES = 64, CSS_K_FLEX = 128 };

/* a unit by its name, in any case: -1 when Chromium has none of it */
int css_mu_of(const char *s, size_t n);
const char *css_mu_name(int u);
int css_mu_kind(int u);
/* how many of its kind's own unit (px, deg, s, Hz, dppx) one is; 0 for a length relative to a font, a viewport or a
   container, a percentage and fr */
double css_mu_scale(int u);
/* the px of one of the units relative to a viewport w by h (vertical: its inline axis is its height), a container's too, whose
   viewport is what they are of where there is no container: 0 for another unit */
double css_mu_view(int u, double w, double h, int vertical);

/* a tree of math: its nodes (the first is none), their operands' places one after another */
typedef struct css_mnode { uint32_t op, unit, kid, n, type; double v; } css_mnode;
typedef struct css_math { vector<css_mnode> nd; vector<uint32_t> kid; } css_math;
/* what is read: a math function's tokens anywhere, or as Chromium reads one in an img's sizes (calc(), min(), max() and
   clamp() of numbers and lengths alone); CSS_MATH_ELEMENT: of an element, whose sibling-index() and sibling-count() it may
   have */
enum { CSS_MATH_SIZES = 1, CSS_MATH_ELEMENT = 2 };
/* where it is read: px, the px of one of a unit relative to a font, a viewport or a container (em and rem the font sizes),
   under 0 one that stays open (no px: each does); pct, the px of 100%, under 0 a percentage stays open too */
typedef double (*css_munit_fn)(int u, double em, double rem);
typedef struct css_mctx { css_munit_fn px; double em, rem, pct; } css_mctx;
/* the math function whose tokens are [a, b): its tree's root in m, 0 when it is none, or is not of one kind */
uint32_t css_math_read(css_math *m, const char *p, const vector<css_omt> *tk, uint32_t a, uint32_t b, int how);
uint32_t css_math_read_at(css_math *m, const char *p, const vector<css_omt> *tk, uint32_t a, uint32_t b, int how, const css_mctx *at_);
/* the root is so many px and per cent and nothing else: 1, with both */
int css_math_sum(const css_math *m, uint32_t root, double *px, double *pct);
/* a math function's name, in any case (sibling-index() and sibling-count() are none: each is a number of an element) */
int css_math_is(const char *name, size_t n);
/* the root's kind (CSS_K_*); its one number, when it is one (the unit in *u), else 0 */
int css_math_kind(const css_math *m, uint32_t root);
int css_math_plain(const css_math *m, uint32_t root, double *v, int *u);
/* it as Chromium writes a specified value: a calc() round it where it is no function that stands alone */
void css_math_text(const css_math *m, uint32_t root, vector<char> *out);
/* it with its numbers' digits all (as many as a float has), for a text that is reckoned with again */
void css_math_text_exact(const css_math *m, uint32_t root, vector<char> *out);
/* a number so written, appended to out */
void css_math_num_exact(double v, vector<char> *out);
/* the units relative to a font, a viewport or a container it holds, a bit each (CSS_U_*) */
uint64_t css_math_units(const css_math *m);
/* its value, in its kind's own unit: per[u] the px one of each of those units is; pct a percentage's whole, has_pct
   whether there is one. *ok 0 when it needs one there is not */
double css_math_value(const css_math *m, uint32_t root, const double *per, double pct, int has_pct, int *ok);
#endif
